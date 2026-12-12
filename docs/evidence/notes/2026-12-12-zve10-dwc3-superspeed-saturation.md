# 2026-12-12: ZV-E10 DWC3 Bare-Metal USB 3.0 & UVC SuperSpeed Saturation (`432 MB/s`)

**Target:** Sony `ZV-E10` (firmware `2.03`, kernel `3.0.27_nl-rt106+ SMP preempt mod_unload ARMv7`).
**Scope:** RAM-only (`/tmp/*.ko`) out-of-tree DWC3 gadget modules; no `/usr` or `/setting/DmmConfig.bin` modifications.

## Observed Bottlenecks in Stock USB Gadget Stack
1. **Per-URB cache maintenance (`v7_dma_clean_range` via `usb_gadget_map_request` @ `0x602b96c4`):** cleans full L1/L2 lines for every queued URB, costing `~176 MB/s` at SuperSpeed rates. Also `usb_gadget_map_request` triggers `BUG()` on `dma_alloc_coherent` buffers (`virt_addr_valid` assertion).
2. **Switch teardown/re-arming:** calling `dwc3_gadget_pullup(0)` disables EP0 (`eps[0]`/`eps[1]`), whereas toggling `dwc3_gadget_run_stop(dwc, 0/1)` (`0x602b2df4`) with a `900 ms` pause, clearing `DCFG.DEVADDR`, resetting `gadget->state`/`dwc->ep0state`, and re-arming `dwc3_ep0_out_start` (`0x602b6eb4`) re-enumerates cleanly at SuperSpeed.
3. **Lowmem fragmentation:** `__kmalloc` in live camera RAM reliably fulfills `order:4` (`<= 64 KiB`) allocations while `order:5+` often fails; queuing tiny `57,612 B` payloads directly caps Windows `usbvideo.sys` at `~144 MB/s` (`78.36 fps` @ 720p).
4. **DWC3 struct offsets (fw `2.03`):** `dep->dwc` sits at `dep + 0x48` (reading `dep + 0x20` hits `dep->comp_desc`), `dwc->lock` at `dwc + 0x70`, `dreq->dep` at `dreq + 0x3C`, and `sizeof(struct scatterlist) == 16`.

## Hardware Measurements (ZV-E10 -> Windows 11 xHCI + USB 3.0 Gen1 cable)

| Module / Path | Mode & Configuration | Sustained Measurement |
| --- | --- | --- |
| `zve10_dwc3_raw_usb3.c` (`fast_queue=0`) | WinUSB `1209:5A30`, `16 x 64 KB`, `BurstSize=15`, normal `map_request` | `718.0 MiB / 3.004 s` = **`239.05 MiB/s` (`250.66 MB/s`)** |
| `zve10_dwc3_raw_usb3.c` (`fast_queue=1`) | WinUSB `1209:5A30`, `fast_ep_queue`, `8 x 1 MiB` host URBs | `1223.0 MiB / 3.002 s` = **`407.45 MiB/s` (`427.24 MB/s`)** |
| `zve10_dwc3_raw_usb3.c` (`fast_queue=1`) | WinUSB `1209:5A30`, `fast_ep_queue`, `8 x 2 MiB` host URBs (`GTXTHRCFG` `0x2110..0x2810`) | `1224.0 MiB / 3.003 s` = **`407.54 MiB/s` (`427.34 MB/s`)** |
| `zve10_dwc3_raw_uvc.c` (no SG, 1-frame) | UVC 1.1 `1209:5A31`, `57,612 B` chunks, OpenCV `CAP_DSHOW` `1280x720` | `393 frames / 5.015 s` = **`78.36 fps` (`144.44 MB/s`)** |
| `zve10_dwc3_raw_uvc.c` (`req->sg`, `DSHOW`) | UVC 1.1 `1280x720`, `460,812 B` SG payloads, `3` URBs / `27` TRBs | `1171 frames / 5.003 s` = **`234.08 fps` (`431.46 MB/s` wire YUY2)** |
| `zve10_dwc3_raw_uvc.c` (`req->sg`, `DSHOW`) | UVC 1.1 `1920x1080`, `460,812 B` SG payloads | `521 frames / 5.002 s` = **`104.15 fps` (`431.92 MB/s` wire YUY2)** |
| `zve10_dwc3_raw_uvc.c` (`req->sg`, `MSMF`) | UVC 1.1 `1280x720`, `CONVERT_RGB=0` raw YUY2 (12-byte PU enabled) | `1173 frames / 5.003 s` = **`234.45 fps` (`432.14 MB/s` wire YUY2)** |
| `zve10_dwc3_raw_uvc.c` (`req->sg`, `MSMF`) | UVC 1.1 `1920x1080`, `CONVERT_RGB=0` raw YUY2 | `522 frames / 5.002 s` = **`104.36 fps` (`432.81 MB/s` wire YUY2)** |

## Files
- Native kernel modules: [`tools/native_camera/zve10_dwc3_raw_usb3.c`](../../../tools/native_camera/zve10_dwc3_raw_usb3.c), [`tools/native_camera/zve10_dwc3_raw_uvc.c`](../../../tools/native_camera/zve10_dwc3_raw_uvc.c)
- Contract, descriptor validator, TRB planner: [`src/a6400/execution/zve10_dwc3_fast_path.py`](../../../src/a6400/execution/zve10_dwc3_fast_path.py)
- Offline verification suite: [`tests/test_zve10_dwc3_fast_path.py`](../../../tests/test_zve10_dwc3_fast_path.py)
- Opt-in host CLI: [`tools/research/zve10_dwc3_bench.py`](../../../tools/research/zve10_dwc3_bench.py)

## Remaining Boundary
These experiments transmit static RAM patterns to establish the physical DWC3 / UVC ceiling; wiring live camera ISP/DMM YUV buffers into Sony's `usbg_video` or an owned streaming path remains separate work.
