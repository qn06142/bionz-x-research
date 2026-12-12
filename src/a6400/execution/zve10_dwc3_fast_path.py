"""ZV-E10 fw 2.03 DWC3 bare-metal USB 3.0 & UVC fast-path hardware contracts.

Pure standard-library contract, descriptor validator, scatter-gather TRB ring
planner, and C-source invariant checker for the ZV-E10 (`3.0.27_nl-rt106+`)
out-of-tree modules in ``tools/native_camera/zve10_dwc3_raw_usb3.c`` and
``tools/native_camera/zve10_dwc3_raw_uvc.c``.

No camera access, firmware reads, or side effects on import.
"""
from __future__ import annotations

import re
import struct
from dataclasses import dataclass
from typing import Any

# Project-authored synthetic test identities (never Sony stock PIDs).
RAW_USB3_VID = 0x1209
RAW_USB3_PID = 0x5A30
RAW_UVC_VID = 0x1209
RAW_UVC_PID = 0x5A31

# Verified ZV-E10 fw 2.03 (`vmlinux.bin`, base 0x60108000) addresses.
ZVE10_DWC3_SYMBOLS: dict[str, int] = {
    "dwc3_gadget_run_stop": 0x602B2DF4,
    "dwc3_gadget_kick_transfer": 0x602B4CC8,
    "dwc3_ep0_out_start": 0x602B6EB4,
    "usb_gadget_map_request": 0x602B96C4,
    "udc_list": 0x604ED244,
    "gadgetcore_drv": 0x60522FAC,
    "__migrate_disable": 0x6012C31C,
    "__migrate_enable": 0x6012C150,
    "rt_spin_lock": 0x603CF89C,
    "rt_spin_unlock": 0x603CF8C4,
    "__kmalloc": 0x601B15C0,
    "kfree": 0x601B21CC,
    "kthread_create_on_node": 0x6014F544,
    "wake_up_process": 0x6012FB34,
    "msleep": 0x601408A0,
}

# Verified ARM Linux 3.0.27 DWC3/gadget/request struct offsets (bytes).
ZVE10_DWC3_OFFSETS: dict[str, int] = {
    "dwc_lock": 0x70,
    "dwc_ep0out": 0xD0,
    "dwc_ep0in": 0xD4,
    "dwc_gadget": 0x150,
    "dwc_connected": 0x170,
    "dwc_gadget_state": 0x178,
    "dwc_flags": 0x2D8,
    "dwc_ep0state": 0x2E0,
    "dep_desc": 0x1C,
    "dep_comp_desc": 0x20,
    "dep_req_list": 0x24,
    "dep_req_queued": 0x2C,
    "dep_dwc": 0x48,
    "dep_flags": 0x4C,
    "dep_epnum": 0x54,
    "dep_dir": 0x70,
    "dreq_status": 0x2C,
    "dreq_actual": 0x30,
    "dreq_list": 0x34,
    "dreq_dep": 0x3C,
    "dreq_epnum": 0x44,
    "dreq_flags": 0x50,
    "scatterlist_size": 16,
    "sg_page_link": 0x00,
    "sg_offset": 0x04,
    "sg_length": 0x08,
    "sg_dma_address": 0x0C,
}

# Tuned DWC3 core register values relative to PA 0xf0200000.
ZVE10_DWC3_TUNING: dict[int, tuple[str, int]] = {
    0xC100: ("GSBUSCFG0", 0x0000000F),   # INCR4/8/16 bursts
    0xC104: ("GSBUSCFG1", 0x00000F00),   # PIPETRANSLIMIT = 15
    0xC108: ("GTXTHRCFG", 0x24100000),   # USBTXPktCnt = 4, TX thr enable
    0xC304: ("GTXFIFOSIZ1", 0x00420700), # 14,336 B TX FIFO on ep1in
    0xC308: ("GTXFIFOSIZ2", 0x07420042),
    0xC30C: ("GTXFIFOSIZ3", 0x07840042),
}

DWC3_TRB_NUM = 32
DWC3_USABLE_TRBS = DWC3_TRB_NUM - 1  # Link TRB occupies slot 31.
LOWMEM_MAX_CHUNK_BYTES = 65536       # order:4 safe ceiling under fragmentation.
UVC_HEADER_BYTES = 12
YUY2_720P_BYTES = 1280 * 720 * 2     # 1,843,200 B
YUY2_1080P_BYTES = 1920 * 1080 * 2   # 4,147,200 B


class FastPathContractError(ValueError):
    """Raised when a descriptor tree or scatter-gather plan breaks DWC3/UVC rules."""


@dataclass(frozen=True)
class Dwc3SgPlan:
    """Validates scatter-gather chunk sizing against DWC3 TRB and order:4 bounds."""

    seg_bytes: int = 57600
    num_segs: int = 8
    header_bytes: int = UVC_HEADER_BYTES
    n_inflight: int = 3
    usable_trbs: int = DWC3_USABLE_TRBS

    def __post_init__(self) -> None:
        if self.seg_bytes <= 0 or self.seg_bytes > LOWMEM_MAX_CHUNK_BYTES:
            raise FastPathContractError(
                f"seg_bytes={self.seg_bytes} exceeds order:4 bound {LOWMEM_MAX_CHUNK_BYTES}"
            )
        if self.num_segs <= 0 or self.header_bytes != UVC_HEADER_BYTES:
            raise FastPathContractError("invalid segment count or UVC header length")
        if self.trbs_per_request * self.n_inflight > self.usable_trbs:
            raise FastPathContractError(
                f"TRB budget exceeded: {self.trbs_per_request * self.n_inflight} > {self.usable_trbs}"
            )

    @property
    def chunk_data_bytes(self) -> int:
        return self.seg_bytes * self.num_segs

    @property
    def payload_bytes(self) -> int:
        return self.header_bytes + self.chunk_data_bytes

    @property
    def trbs_per_request(self) -> int:
        return 1 + self.num_segs  # 1 static header TRB + N segment TRBs

    @property
    def total_inflight_trbs(self) -> int:
        return self.n_inflight * self.trbs_per_request

    def chunks_for_frame(self, frame_bytes: int) -> int:
        if frame_bytes <= 0 or frame_bytes % self.chunk_data_bytes != 0:
            raise FastPathContractError(
                f"frame_bytes={frame_bytes} is not divisible by chunk_data={self.chunk_data_bytes}"
            )
        return frame_bytes // self.chunk_data_bytes

    def slot_for_sequence(self, seq: int, chunks_per_frame: int) -> dict[str, int]:
        """Compute static SG table slot (FID, EOF, bank) for UVC chunk sequence index."""
        if seq < 0 or chunks_per_frame <= 0:
            raise FastPathContractError("sequence and chunks_per_frame must be valid")
        fid = (seq // chunks_per_frame) & 1
        eof = 1 if (seq % chunks_per_frame) == (chunks_per_frame - 1) else 0
        bank = seq & 1
        slot = (fid << 2) | (eof << 1) | bank
        hdr_idx = (fid << 1) | eof
        return {"fid": fid, "eof": eof, "bank": bank, "slot": slot, "hdr_idx": hdr_idx}


def build_raw_uvc_ss_config(
    *,
    ep_addr: int = 0x81,
    max_burst: int = 15,
    include_ss_companion: bool = True,
) -> bytes:
    """Construct the UVC 1.1 Bulk VideoStreaming configuration descriptor."""
    if not (0x81 <= ep_addr <= 0x8F):
        raise FastPathContractError(f"invalid Bulk IN endpoint address {ep_addr:#x}")
    if not (0 <= max_burst <= 15):
        raise FastPathContractError(f"invalid USB 3 max_burst {max_burst}")

    yuy2_guid = (
        b"YUY2"
        + b"\x00\x00\x10\x00\x80\x00\x00\xAA\x00\x38\x9B\x71"
    )
    vc_header = bytes([
        13, 0x24, 0x01, 0x10, 0x01, 51, 0,
        0x00, 0x6C, 0xDC, 0x02,  # dwClockFrequency = 48,000,000
        1, 1,
    ])
    vc_it = bytes([17, 0x24, 0x02, 1, 0x01, 0x02, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0])
    # UVC 1.1 Table 3-8: 12-byte Processing Unit includes trailing bmVideoStandards.
    vc_pu = bytes([12, 0x24, 0x05, 3, 1, 0x00, 0x00, 2, 0x00, 0x00, 0, 0])
    vc_ot = bytes([9, 0x24, 0x03, 2, 0x01, 0x01, 0, 3, 0])
    vc_class = vc_header + vc_it + vc_pu + vc_ot
    assert len(vc_class) == 51

    vs_hdr = bytes([14, 0x24, 0x01, 1, 107, 0, ep_addr, 0, 2, 0, 0, 0, 1, 0])
    vs_fmt = (
        bytes([27, 0x24, 0x04, 1, 2])
        + yuy2_guid
        + bytes([16, 1, 0, 0, 0, 0])
    )
    vs_frm_720p = struct.pack(
        "<BBBBBHHIIIIBI",
        30, 0x24, 0x05, 1, 0x00,
        1280, 720,
        0x0E800000, 0xD2F00000,
        YUY2_720P_BYTES,
        41666, 1, 41666,
    )
    vs_frm_1080p = struct.pack(
        "<BBBBBHHIIIIBI",
        30, 0x24, 0x05, 2, 0x00,
        1920, 1080,
        0x0E800000, 0xC5C10000,
        YUY2_1080P_BYTES,
        100000, 1, 100000,
    )
    vs_color = bytes([6, 0x24, 0x0D, 1, 1, 4])
    vs_class = vs_hdr + vs_fmt + vs_frm_720p + vs_frm_1080p + vs_color
    assert len(vs_class) == 107

    iad = bytes([8, 0x0B, 0, 2, 0x0E, 0x03, 0x00, 2])
    if_vc = bytes([9, 0x04, 0, 0, 0, 0x0E, 0x01, 0x00, 2])
    if_vs = bytes([9, 0x04, 1, 0, 1, 0x0E, 0x02, 0x00, 0])

    max_pkt = 1024 if include_ss_companion else 512
    ep_desc = struct.pack("<BBBBHB", 7, 0x05, ep_addr, 0x02, max_pkt, 0)
    ss_comp = bytes([6, 0x30, max_burst, 0, 0, 0]) if include_ss_companion else b""

    body = iad + if_vc + vc_class + if_vs + vs_class + ep_desc + ss_comp
    total = 9 + len(body)
    cfg = struct.pack("<BBHBBBBB", 9, 0x02, total, 2, 1, 0, 0x80, 50)
    return cfg + body


def parse_uvc_configuration_tree(blob: bytes) -> dict[str, Any]:
    """Parse and strictly validate a UVC 1.1 configuration descriptor blob."""
    if len(blob) < 9 or blob[0] != 9 or blob[1] != 0x02:
        raise FastPathContractError("invalid configuration descriptor header")
    total_len = struct.unpack_from("<H", blob, 2)[0]
    if total_len != len(blob):
        raise FastPathContractError(f"wTotalLength={total_len} != actual len={len(blob)}")

    off = 0
    seen: list[tuple[int, int, bytes]] = []
    while off < len(blob):
        blen = blob[off]
        if blen < 2 or off + blen > len(blob):
            raise FastPathContractError(f"truncated descriptor at offset {off} (bLength={blen})")
        btype = blob[off + 1]
        seen.append((off, btype, blob[off : off + blen]))
        off += blen

    # Validate bcdUVC == 0x0110 requires 12-byte VC_PROCESSING_UNIT when present.
    vc_total = None
    vs_total = None
    pu_len = None
    frames: list[dict[str, int]] = []
    ss_burst = None
    bulk_ep = None
    cur_iface = None

    for _off, btype, raw in seen:
        if btype == 0x04 and len(raw) >= 6:
            cur_iface = raw[2]
        elif btype == 0x24 and len(raw) >= 4:
            sub = raw[2]
            if cur_iface == 0:
                if sub == 0x01:
                    if len(raw) < 12:
                        raise FastPathContractError("short VC header")
                    bcd_uvc, vc_total = struct.unpack_from("<HH", raw, 3)
                    if bcd_uvc != 0x0110:
                        raise FastPathContractError(f"expected UVC 1.1 (0x0110), got {bcd_uvc:#x}")
                elif sub == 0x05:
                    pu_len = len(raw)
                    b_ctrl = raw[7] if len(raw) > 7 else 0
                    expected_uvc11_pu = 10 + b_ctrl
                    if pu_len != expected_uvc11_pu:
                        raise FastPathContractError(
                            f"UVC 1.1 Processing Unit length={pu_len}, expected {expected_uvc11_pu} "
                            f"(missing bmVideoStandards?)"
                        )
            elif cur_iface == 1:
                if sub == 0x01:
                    vs_total = struct.unpack_from("<H", raw, 4)[0]
                elif sub == 0x05 and len(raw) >= 30:
                    w, h, _minr, _maxr, max_buf, iv = struct.unpack_from("<HHIIII", raw, 5)
                    frames.append(
                        {"idx": raw[3], "width": w, "height": h, "max_buf": max_buf, "interval": iv}
                    )
        elif btype == 0x05 and len(raw) == 7:
            bulk_ep = {"addr": raw[2], "maxpacket": struct.unpack_from("<H", raw, 4)[0]}
        elif btype == 0x30 and len(raw) == 6:
            ss_burst = raw[2]

    if vc_total != 51:
        raise FastPathContractError(f"expected VC wTotalLength=51, got {vc_total}")
    if vs_total != 107:
        raise FastPathContractError(f"expected VS wTotalLength=107, got {vs_total}")

    return {
        "total_length": total_len,
        "vc_total": vc_total,
        "vs_total": vs_total,
        "pu_len": pu_len,
        "frames": frames,
        "bulk_ep": bulk_ep,
        "ss_burst": ss_burst,
    }


def extract_c_byte_array(source: str, array_name: str) -> bytes:
    """Parse a C byte/hex array literal from module source for offline verification."""
    m = re.search(rf"{re.escape(array_name)}\[\d+\]\s*=\s*\{{(.*?)\}};", source, re.S)
    if not m:
        raise FastPathContractError(f"C array {array_name} not found")
    body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)
    out = bytearray()
    for token in body.split(","):
        tok = token.strip()
        if not tok:
            continue
        if tok.startswith("'") and tok.endswith("'") and len(tok) == 3:
            out.append(ord(tok[1]))
            continue
        out.append(int(tok, 0) & 0xFF)
    return bytes(out)


def verify_native_c_sources(raw_usb3_src: str, raw_uvc_src: str) -> dict[str, Any]:
    """Assert critical DWC3 safety invariants across both native kernel C files."""
    raw_usb3_src = raw_usb3_src.replace("\r\n", "\n")
    raw_uvc_src = raw_uvc_src.replace("\r\n", "\n")
    findings: list[str] = []
    for name, src in (("zve10_dwc3_raw_usb3.c", raw_usb3_src), ("zve10_dwc3_raw_uvc.c", raw_uvc_src)):
        if "*(u8 **)(dep + 0x20)" in src:
            findings.append(f"{name}: reads dep+0x20 (comp_desc) instead of dep+0x48 (dep->dwc)")
        if "*(u8 **)(dep + 0x48)" not in src:
            findings.append(f"{name}: missing dep+0x48 dep->dwc lookup in fast_ep_queue")
        if "0x602b2df4ul" not in src or "0x602b6eb4ul" not in src:
            findings.append(f"{name}: missing verified dwc3_run_stop / ep0_out_start address")
        if "msleep(900);" not in src:
            findings.append(f"{name}: expected 900 ms xHCI teardown pause after run_stop(0)")
        if "dma_alloc_coherent" in src:
            findings.append(f"{name}: dma_alloc_coherent triggers virt_addr_valid BUG() in gadget map")

    # Ensure raw_uvc raw_setup avoids synchronous ep->disable inside EP0 setup.
    setup_match = re.search(r"static int raw_setup\((.*?)\n\}\n", raw_uvc_src, re.S)
    if not setup_match:
        findings.append("zve10_dwc3_raw_uvc.c: raw_setup definition missing")
    elif "stop_streaming();" in setup_match.group(1):
        findings.append("zve10_dwc3_raw_uvc.c: raw_setup calls synchronous stop_streaming()")

    if findings:
        raise FastPathContractError("; ".join(findings))

    return {
        "raw_usb3_verified": True,
        "raw_uvc_verified": True,
        "uvc_ss_len": len(extract_c_byte_array(raw_uvc_src, "ss_cfg_desc")),
        "uvc_hs_len": len(extract_c_byte_array(raw_uvc_src, "hs_cfg_desc")),
    }
