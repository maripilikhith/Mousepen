# Compatibility and verification

Version 5.2 adds a bottom-right graphics pad. Press F7 at two opposite corners inside a drawing window to select the page area. The pad fits that area proportionally. The mapping tests cover landscape, portrait, off-origin and clamped positions. The native receiver accepted pen strokes in the earlier desktop test. The physical Keep trial recorded a Windows injection error (87). End-to-end handwriting with the new floating pad in Keep still needs confirmation. The table below records the earlier 5.0 tests.

| Target | Hover | Write/tap | Lift | Erase | Focus / duplicate mouse input |
|---|---|---|---|---|---|
| MousePen internal canvas | Implemented; core tests | Implemented; physical user trial | Core tests; no release geometry | Whole-stroke geometry; undo tests | Local capture; emergency restoration smoke test |
| MousePen synthetic pen test receiver | Received | Received 2 downs and 4 moves | Received 2 ups | Flags implemented; eraser receiver test pending | Own visible window only; no global suppression |
| OneNote | Untested | Untested | Untested | Untested | External mode not enabled |
| Microsoft Journal | Untested | Untested | Untested | Untested | External mode not enabled |
| PDF and other ink applications | Untested | Untested | Untested | Untested | External mode not enabled |

## Automated coverage

29 Catch2 cases, 183 assertions cover 300→100 movement at gain 1 and 3×; fractional accumulation; independent hover; 100 dot taps; transition-packet motion; no extra geometry on release; short strokes smaller than sample spacing; right-button priority; cancellation rearming; stale samples; device separation; absolute-packet rejection; output failures; bounds; negative-coordinate and DPI arithmetic; landing protection; filter bypass and corners; resampling bounds/remainder; queue overflow; geometry erase/undo/redo; clear/hover invariants; settings schema, finite ranges and atomic replacement.

The native smoke test exports a PNG, activates tablet mode, delivers the emergency hotkey message and checks that capture/clipping and engine state were restored, then runs a real Windows synthetic hover/tap/stroke/up sequence into its own window. Source code also handles physical focus loss, mouse unplug, session lock and shutdown, but forced unplug/lock/shutdown have not been physically exercised.

## Physical trial and performance

The user tried the first native build and reported "Writing feels too slow or too small." The final default doubles writing gain and adds a prominent size/speed slider. A saved first-trial PNG is in the workspace. This is feedback from one mouse, not a quality benchmark against a graphics tablet.

The first build's physical session recorded 14,512 mouse samples, 56 strokes and 8,330 canvas points, with no stale samples or output failures. Its rolling receipt-to-EndDraw p50 was 34.86 ms and p95 was 50.90 ms; these exceed the aspirational 16 ms target. That prompted cached-path rendering. `first-trial-diagnostics.txt` preserves the observation. A separate final render benchmark records warm-frame costs for a deterministic 12,000-point scene; it must not be compared as if it were the same physical latency measurement. Final physical receipt-to-render performance remains to be measured during normal use.

## Remaining qualification

- Measure the faster build with the actual mouse after calibration: small letters, integrals, subscripts, sharp corners and long sessions.
- Physically test unplug, session lock, keyboard emergency exit under heavy load and sustained high polling rates.
- Test real mixed-DPI monitor changes and negative-coordinate displays; arithmetic tests alone do not establish display compatibility.
- Before external mode: implement target selection, an independently validated suppression strategy and failure recovery, then test actual ink applications at normal integrity. Do not assume eraser flags are honored.
- Benchmark simulated pressure and complex curve modes independently; they use a different rendering path.
- Native document persistence and reopening are not yet implemented; save PNG before exiting.

No guarantee of real hardware pressure, hardware-to-photon latency, universal app compatibility or stylus ergonomics is made.
