# Verification record — 30 November 2026

## 5.2 floating pad

The Release build and portable tests pass. Coordinate tests exercise two page shapes, bounds and the pad crosshair. The earlier desktop receiver test verified delivery and emergency release. A later trial recorded Windows error 87, and the expanded receiver run had foreground-activation failures. Automated approval review reached its usage limit before the final interactive rerun. The Google Keep floating-pad workflow still requires a physical end-to-end trial.

## Earlier 5.0 native package

- Windows x64 Release executable built with Clang 23.1.6, LLVM-MinGW 20261117, CMake 4.5.1 and Ninja 1.13.2.
- 29 Catch2 test cases, 183 assertions: pass.
- Packaged executable `--smoke-test`: exit 0.
- Raw Input registration: success.
- PNG export: success, image inspected.
- Tablet activation and emergency restoration: pass; engine disabled, capture released, clipping restored to the virtual desktop.
- Actual synthetic pointer receiver: 2 hover updates, 2 downs, 4 contact moves, 2 ups; no API error.
- UI inspected at the machine's DPI scaling; writing gain 2/3 and the new speed slider are present.
- Imported DLL inspection: Windows system DLLs only; no compiler runtime DLL needs distribution.

## Final renderer benchmark

The packaged executable's `--render-benchmark` test used a deterministic 12,000-point constant-width scene rendered in both the normal and enlarged view. After 5 warmup frames, 60 measured frames yielded:

| Measurement | Result |
|---|---:|
| Paint/EndDraw p50 | 9.7188 ms |
| Paint/EndDraw p95 | 10.6210 ms |

These are renderer timings, not physical event-to-render or hardware-to-photon measurements. The first physical trial's larger receipt-to-EndDraw numbers remain in `first-trial-diagnostics.txt`. The input-to-render target is not claimed as achieved for the final build until a new physical trial is measured.

## Engine replay benchmark

Each configuration processes 100,400 deterministic samples across 200 strokes. The final recorded run:

| Mode | Engine p50 | Engine p95 | Output moves | Path length |
|---|---:|---:|---:|---:|
| Raw baseline | 0.4 microseconds | 0.4 microseconds | 100,000 | 100,000 units |
| Filter + distance milestones + causal tail | 0.7 microseconds | 0.7 microseconds | 342,200 | 96,953.7 units |

This benchmark excludes canvas storage, UI, rendering and device latency. Filtered path length differs because the filter has lag and release never extrapolates. It is not a score for human handwriting quality. Runs vary with CPU state and timer resolution.

## Qualification still outstanding

The working deliverable is the internal tablet application. OneNote/Journal/PDF integration, global suppression, physical unplug/lock fault trials, mixed-monitor qualification, and full handwriting-quality/latency tuning remain explicitly unverified or unimplemented as detailed in `compatibility.md`.
