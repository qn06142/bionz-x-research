"""Offline contract, descriptor, scatter-gather, and C-source checks for ZV-E10 DWC3 fast-path."""
from __future__ import annotations

import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from src.a6400.execution.zve10_dwc3_fast_path import (
    DWC3_USABLE_TRBS,
    RAW_USB3_PID,
    RAW_USB3_VID,
    RAW_UVC_PID,
    RAW_UVC_VID,
    YUY2_720P_BYTES,
    YUY2_1080P_BYTES,
    ZVE10_DWC3_OFFSETS,
    ZVE10_DWC3_SYMBOLS,
    ZVE10_DWC3_TUNING,
    Dwc3SgPlan,
    FastPathContractError,
    build_raw_uvc_ss_config,
    extract_c_byte_array,
    parse_uvc_configuration_tree,
    verify_native_c_sources,
)

ROOT = Path(__file__).resolve().parents[1]
RAW_USB3_C = ROOT / "tools" / "native_camera" / "zve10_dwc3_raw_usb3.c"
RAW_UVC_C = ROOT / "tools" / "native_camera" / "zve10_dwc3_raw_uvc.c"


class TestDwc3ContractsAndOffsets(unittest.TestCase):
    """Pin ZV-E10 fw 2.03 DWC3/gadget offsets, tuning registers, and C sources."""

    def test_synthetic_usb_identities_avoid_sony_vid(self):
        self.assertEqual((RAW_USB3_VID, RAW_USB3_PID), (0x1209, 0x5A30))
        self.assertEqual((RAW_UVC_VID, RAW_UVC_PID), (0x1209, 0x5A31))
        self.assertNotEqual(RAW_USB3_VID, 0x054C)
        self.assertNotEqual(RAW_UVC_VID, 0x054C)

    def test_dep_dwc_offset_is_distinct_from_comp_desc(self):
        self.assertEqual(ZVE10_DWC3_OFFSETS["dep_comp_desc"], 0x20)
        self.assertEqual(ZVE10_DWC3_OFFSETS["dep_dwc"], 0x48)
        self.assertEqual(ZVE10_DWC3_OFFSETS["scatterlist_size"], 16)
        self.assertEqual(ZVE10_DWC3_SYMBOLS["dwc3_gadget_run_stop"], 0x602B2DF4)
        self.assertEqual(ZVE10_DWC3_SYMBOLS["usb_gadget_map_request"], 0x602B96C4)

    def test_dwc3_tuning_register_table(self):
        self.assertEqual(ZVE10_DWC3_TUNING[0xC100], ("GSBUSCFG0", 0x0000000F))
        self.assertEqual(ZVE10_DWC3_TUNING[0xC104], ("GSBUSCFG1", 0x00000F00))
        self.assertEqual(ZVE10_DWC3_TUNING[0xC108], ("GTXTHRCFG", 0x24100000))
        self.assertEqual(ZVE10_DWC3_TUNING[0xC304], ("GTXFIFOSIZ1", 0x00420700))

    def test_native_c_sources_satisfy_dwc3_invariants(self):
        usb3_src = RAW_USB3_C.read_text(encoding="utf-8")
        uvc_src = RAW_UVC_C.read_text(encoding="utf-8")
        res = verify_native_c_sources(usb3_src, uvc_src)
        self.assertTrue(res["raw_usb3_verified"])
        self.assertTrue(res["raw_uvc_verified"])
        self.assertEqual(res["uvc_ss_len"], 206)
        self.assertEqual(res["uvc_hs_len"], 200)

    def test_rejects_broken_c_source_regressions(self):
        usb3_src = RAW_USB3_C.read_text(encoding="utf-8")
        uvc_src = RAW_UVC_C.read_text(encoding="utf-8")
        bad_uvc = uvc_src.replace("*(u8 **)(dep + 0x48)", "*(u8 **)(dep + 0x20)")
        with self.assertRaises(FastPathContractError):
            verify_native_c_sources(usb3_src, bad_uvc)
        bad_setup = uvc_src.replace("wValue == 0) {\n                g_streaming = 0;", "wValue == 0) {\n                stop_streaming();", 1)
        if bad_setup == uvc_src:
            bad_setup = uvc_src.replace("wValue == 0) {\r\n                g_streaming = 0;", "wValue == 0) {\r\n                stop_streaming();", 1)
        self.assertNotEqual(bad_setup, uvc_src)
        with self.assertRaises(FastPathContractError):
            verify_native_c_sources(usb3_src, bad_setup)


class TestUvcDescriptorContract(unittest.TestCase):
    """Validate SuperSpeed & High-Speed UVC 1.1 descriptor layout."""

    def test_c_uvc_descriptors_match_python_builder_byte_for_byte(self):
        uvc_src = RAW_UVC_C.read_text(encoding="utf-8")
        c_ss = extract_c_byte_array(uvc_src, "ss_cfg_desc")
        c_hs = extract_c_byte_array(uvc_src, "hs_cfg_desc")
        py_ss = build_raw_uvc_ss_config(ep_addr=0x81, max_burst=15, include_ss_companion=True)
        py_hs = build_raw_uvc_ss_config(ep_addr=0x81, max_burst=15, include_ss_companion=False)
        self.assertEqual(c_ss, py_ss)
        self.assertEqual(c_hs, py_hs)

    def test_parsed_uvc_tree_reports_valid_720p240_and_1080p100(self):
        ss = build_raw_uvc_ss_config(ep_addr=0x81, max_burst=15, include_ss_companion=True)
        parsed = parse_uvc_configuration_tree(ss)
        self.assertEqual(parsed["total_length"], 206)
        self.assertEqual(parsed["vc_total"], 51)
        self.assertEqual(parsed["vs_total"], 107)
        self.assertEqual(parsed["pu_len"], 12)
        self.assertEqual(parsed["ss_burst"], 15)
        self.assertEqual(parsed["bulk_ep"], {"addr": 0x81, "maxpacket": 1024})
        self.assertEqual(
            parsed["frames"],
            [
                {"idx": 1, "width": 1280, "height": 720, "max_buf": YUY2_720P_BYTES, "interval": 41666},
                {"idx": 2, "width": 1920, "height": 1080, "max_buf": YUY2_1080P_BYTES, "interval": 100000},
            ],
        )

    def test_rejects_uvc10_11byte_processing_unit_under_uvc11(self):
        broken = bytearray(build_raw_uvc_ss_config())
        # Corrupt PU length byte at offset 56 (9+8+9+13+17) from 12 to 11.
        pu_off = 9 + 8 + 9 + 13 + 17
        self.assertEqual(broken[pu_off], 12)
        broken[pu_off] = 11
        with self.assertRaises(FastPathContractError):
            parse_uvc_configuration_tree(bytes(broken))


class TestScatterGatherTrbPlanner(unittest.TestCase):
    """Verify TRB ring budget, chunk divisibility, and FID/EOF slot sequencing."""

    def test_default_plan_fits_lowmem_and_trb_budget(self):
        plan = Dwc3SgPlan()
        self.assertEqual(plan.chunk_data_bytes, 460800)
        self.assertEqual(plan.payload_bytes, 460812)
        self.assertEqual(plan.total_inflight_trbs, 27)
        self.assertLessEqual(plan.total_inflight_trbs, DWC3_USABLE_TRBS)
        self.assertEqual(plan.chunks_for_frame(YUY2_720P_BYTES), 4)
        self.assertEqual(plan.chunks_for_frame(YUY2_1080P_BYTES), 9)

    def test_fid_eof_and_bank_sequence_across_720p_and_1080p(self):
        plan = Dwc3SgPlan()
        # 720p = 4 chunks/frame: EOF on chunk 3 & 7, FID flips at chunk 4.
        seq_720 = [plan.slot_for_sequence(i, 4) for i in range(8)]
        self.assertEqual([s["eof"] for s in seq_720], [0, 0, 0, 1, 0, 0, 0, 1])
        self.assertEqual([s["fid"] for s in seq_720], [0, 0, 0, 0, 1, 1, 1, 1])
        self.assertEqual([s["bank"] for s in seq_720], [0, 1, 0, 1, 0, 1, 0, 1])

        # 1080p = 9 chunks/frame (odd chunk count alternating bank safely).
        seq_1080 = [plan.slot_for_sequence(i, 9) for i in range(11)]
        self.assertEqual([s["eof"] for s in seq_1080], [0] * 8 + [1, 0, 0])
        self.assertEqual([s["fid"] for s in seq_1080], [0] * 9 + [1, 1])

    def test_fail_closed_on_trb_overflow_or_order5_segment(self):
        with self.assertRaises(FastPathContractError):
            Dwc3SgPlan(n_inflight=4, num_segs=8)  # 4 * 9 = 36 > 31
        with self.assertRaises(FastPathContractError):
            Dwc3SgPlan(seg_bytes=115200)  # > 64 KiB order:4 budget
        plan = Dwc3SgPlan()
        with self.assertRaises(FastPathContractError):
            plan.chunks_for_frame(640 * 480 * 2)


class TestArmModuleBuildOptional(unittest.TestCase):
    """Cross-compile and verify relocations when arm-none-eabi-gcc is installed."""

    @unittest.skipUnless(
        shutil.which("arm-none-eabi-gcc") and shutil.which("arm-none-eabi-readelf"),
        "arm-none-eabi toolchain not available in PATH",
    )
    def test_arm_compile_and_relocs(self):
        allowed = {"R_ARM_ABS32", "R_ARM_CALL", "R_ARM_JUMP24", "R_ARM_V4BX"}
        with tempfile.TemporaryDirectory() as tmpdir:
            for src in (RAW_USB3_C, RAW_UVC_C):
                obj = Path(tmpdir) / f"{src.stem}.ko"
                subprocess.run(
                    [
                        "arm-none-eabi-gcc",
                        "-marm", "-march=armv5te", "-mfloat-abi=soft",
                        "-fno-common", "-fno-builtin", "-fno-stack-protector",
                        "-fno-unwind-tables", "-fno-asynchronous-unwind-tables",
                        "-O2", "-Wall", "-Wextra", "-Werror",
                        "-c", str(src), "-o", str(obj),
                    ],
                    check=True,
                )
                rel = subprocess.run(
                    ["arm-none-eabi-readelf", "-r", str(obj)],
                    check=True,
                    capture_output=True,
                    text=True,
                ).stdout
                seen_relocs = {
                    parts[2]
                    for line in rel.splitlines()
                    if "R_ARM_" in line
                    for parts in [line.split()]
                    if len(parts) >= 3
                }
                self.assertTrue(seen_relocs, f"no relocations found in {obj.name}")
                self.assertTrue(seen_relocs <= allowed, f"unexpected relocs in {obj.name}: {seen_relocs}")


if __name__ == "__main__":
    unittest.main()
