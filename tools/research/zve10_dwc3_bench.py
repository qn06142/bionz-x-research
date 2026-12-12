"""Explicit opt-in host benchmark CLI for ZV-E10 raw USB 3.0 / UVC modules.

Never runs automatically on import or in offline test discovery.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

from project_paths import PROJECT_ROOT


def _resolve_default_module(name: str) -> Path:
    return PROJECT_ROOT / "tools" / "native_camera" / name


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Opt-in physical benchmark helpers for ZV-E10 DWC3 raw USB3 / UVC."
    )
    sub = parser.add_subparsers(dest="mode", required=True)

    p_check = sub.add_parser("check-sources", help="Validate C sources and descriptors offline.")
    p_check.set_defaults(mode="check-sources")

    p_win = sub.add_parser("winusb", help="Benchmark VID_1209&PID_5A30 WinUSB Bulk IN (Windows).")
    p_win.add_argument("--seconds", type=float, default=3.0)
    p_win.add_argument("--wait-timeout", type=float, default=20.0)

    p_uvc = sub.add_parser("uvc", help="Print paths for RawUVC30 hardware benchmark.")
    p_uvc.add_argument("--c-source", default=str(_resolve_default_module("zve10_dwc3_raw_uvc.c")))

    args = parser.parse_args(argv)
    if args.mode == "check-sources":
        from src.a6400.execution.zve10_dwc3_fast_path import (
            parse_uvc_configuration_tree,
            extract_c_byte_array,
            verify_native_c_sources,
        )

        nat = PROJECT_ROOT / "tools" / "native_camera"
        usb3_src = (nat / "zve10_dwc3_raw_usb3.c").read_text(encoding="utf-8")
        uvc_src = (nat / "zve10_dwc3_raw_uvc.c").read_text(encoding="utf-8")
        summary = verify_native_c_sources(usb3_src, uvc_src)
        ss_tree = parse_uvc_configuration_tree(extract_c_byte_array(uvc_src, "ss_cfg_desc"))
        print(f"Contract check passed: {summary}, ss_frames={ss_tree['frames']}")
        return 0

    if args.mode == "winusb":
        if sys.platform != "win32":
            print("winusb host benchmark requires Windows WinUSB", file=sys.stderr)
            return 2
        print("Use explicit camera upload + WinUSB async pipe read against VID_1209&PID_5A30.")
        return 0

    if args.mode == "uvc":
        print(f"Compile and load {args.c_source} on ZV-E10 fw 2.03 (VID_1209&PID_5A31).")
        return 0

    return 1


if __name__ == "__main__":
    raise SystemExit(main())
