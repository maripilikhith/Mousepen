# MousePen 5.0 — Virtual Graphics Tablet

## Mission
Build an offline native Windows 11 x64 application that turns an ordinary mouse into a virtual pen for precise handwriting, mathematics, diagrams and notes. This is an input engine, not primarily a note-taking application. Preserve prior MousePen features: small handwriting, clean landing, instant lift, smoothing, profiles, erasing, undo/redo and calibration. Do not claim hardware pressure or guaranteed compatibility.

## Controls
Free movement = hover; hold left = write; release left = immediate pen up; hold right = erase; release right = hover. Right takes priority when both buttons are held; end the current stroke before changing tools. Esc exits tablet mode and restores normal mouse operation. Ctrl+Z/Y undo/redo in internal canvas. Optional wheel zoom only when tablet mode is active.

## Architecture
Physical mouse -> Windows Raw Input (WM_INPUT) -> ordered input samples -> pen state machine -> virtual tablet mapping -> handwriting filter -> output abstraction -> Direct2D test canvas or Windows synthetic pen injection. Keep UI separate from engine. C++20, CMake, Win32, Direct2D/DirectWrite, QueryPerformanceCounter, JSON configuration, Catch2 or GoogleTest. No cloud, Python runtime, web server or kernel driver for MVP.

## Virtual tablet and magnification
Maintain floating-point virtual input and output coordinates. Input area and target screen region are configurable. Relative mouse counts are calibrated to logical units; do not assume a raw count equals a pixel. For writing: output delta = calibrated delta * axis gain / magnification. Default axis gains 1, magnification 3 (effective gain 0.333); avoid multiplying by the old 0.35 default again. Hover gain defaults to 1.2 and is independent of zoom. Eraser gain defaults to 1.0. Provide linked/unlinked X/Y gains, 1–10x magnification, fine gain adjustments, optional half-speed precision. Preserve fractional movement until final output conversion. Clamp to target bounds; avoid accumulating off-screen motion. Map physical screen pixels with per-monitor DPI awareness and support negative desktop coordinates. Changing zoom or target while writing must finish the stroke first. Magnified viewport shows the actual output region enlarged around a stable anchor; it is not a second independent drawing. MVP uses internal canvas; external magnifier is optional and must not steal focus or intercept pen events. Recenter explicitly while hovering, never mid-stroke.

## Input capture and safety
Register mouse Raw Input with RegisterRawInputDevices, parse WM_INPUT using GetRawInputData or buffered reads. Handle relative packets and button flags in arrival order, distinguish devices, reject unsupported absolute packets or implement explicit conversion. QPC records receipt time, not hardware event time. Use a bounded queue, never silently drop button transitions; overflow forces pen up and resets state. Process button transitions conservatively: ambiguous motion in a packet containing down/up is not ink. No polling-only button detection. No synthetic input feedback loops. Raw Input alone does not suppress ordinary mouse clicks or cursor movement. For internal canvas use capture and local event handling; external mode requires a separately tested suppression strategy (e.g. WH_MOUSE_LL, with minimal callback, fail-open behavior, and injected-event handling). RIDEV_NOLEGACY is not global suppression. Do not enable global suppression until emergency exit and restoration tests pass. Esc/global hotkey, tray exit, focus loss, device removal, session lock, shutdown, injection failure all release pen and restore input. Avoid blocking ordinary mouse outside explicitly activated mode. No elevation by default; respect integrity boundaries and secure desktop.

## Pen state machine
Disabled -> Hover -> Writing / Erasing -> Hover. On down: discard ambiguous transition delta, anchor at visible tip, reset filter, resampler, velocity and pending deltas, allocate stroke ID, emit pen down. On up: immediately stop accepting ink, commit only already-visible geometry, emit pen up at last emitted position, discard pending movement and filter momentum, reset target to tip. Never extrapolate on release. Stale samples cannot start strokes. A new down is required after cancellation. Preserve taps as dots. Landing protection default 25 ms / calibrated 1.5 units, discard small click jitter rather than replaying it; allow larger intentional motion immediately. Make optional; test short strokes. No timer-based ink after release.

## Handwriting engine
Use double coordinates, adaptive One Euro filter (alpha=1/(1+1/(2*pi*cutoff*dt))), filtered derivative, configurable min cutoff and beta; clamp dt and reset on transitions. Initial experimental min cutoff 25 Hz, beta 0.035 when derivative is in output units/sec, derivative cutoff 1.5 Hz. Stabilization UI 25% mapped explicitly to filter parameters; bypass at 0. Preserve sharp turns via direction cosine and reduced filtering; avoid rounding corners. Accumulate subpixel jitter, threshold 0.2 calibrated input units; clear at transitions. Uniform distance resampling default 0.4 output px; retain remainder; cap work and handle large jumps. Internal renderer supports bounded cubic Bezier, quadratic and linear modes; use neighboring samples, clamp tangents, preserve corners, no extrapolation. Live tail must freeze exactly on release; simplest MVP draws causal segments immediately. External pen output uses filtered points, not a promise that target apps reproduce internal Bezier curves. Avoid double smoothing by allowing filters off. Optional velocity-based simulated pressure, default off; constant midrange pressure while writing, zero on hover/up. No real tilt or pressure claim. Adaptive gain off by default. Pen width 2 px, eraser 24 px for internal canvas.

## Windows pen output
Implement IInkOutput with Begin/Hover/Move/End/Cancel and CanvasOutput, SyntheticPenOutput. Use CreateSyntheticPointerDevice(PT_PEN,1,POINTER_FEEDBACK_NONE), InjectSyntheticPointerInput, DestroySyntheticPointerDevice. Consult installed Windows SDK and official Microsoft docs for exact POINTER_TYPE_INFO/POINTER_PEN_INFO fields, valid flag sequences and pressure range. Use correct hover/in-range, down/in-contact, update and up transitions, physical desktop coordinates and stable pointer identity. Check every API result and log GetLastError; cancel safely on failure. Test hover and tap before full stroke injection. Right-click erasing may use supported pen eraser flags or an app-specific tool adapter; do not assume every app supports eraser flags. Internal canvas erases via geometry or destination-out. Respect UIPI and app-specific ink support; no bypass. External injection is experimental until tested in OneNote, Microsoft Journal or other installed ink apps. Some apps accept only particular input stacks. No driver required for synthetic pointer API, but it is not a universal hardware tablet replacement.

## UI
Native control panel with enable/disable, target selection, active area, magnification slider, X/Y gain, hover speed, stabilization, pen width, eraser size, jitter, curve tension (65%), resampling spacing, landing delay/tolerance, toggles for adaptive gain, precision, corner preservation, One Euro, resampling, simulated pressure. Instant lift always on in production; legacy endpoint correction only in isolated comparison mode. Internal canvas grid/ruled/dot/blank, color, undo/redo, clear, PNG export, fullscreen, profiles, calibration and diagnostic status. Profiles: math effective gain ~0.33, micro ~0.15, notes ~0.45, diagrams ~0.5, fast ~0.75; implement via gain OR magnification and display effective gain. Show actual target region and magnified view. Avoid focus theft in external mode. Save settings locally, validate ranges and version schema.

## Suggested repository
```
CMakeLists.txt
README.md
src/app/
src/input/RawMouseInput.cpp
src/input/MouseSuppression.cpp
src/core/PenStateMachine.cpp
src/core/TabletMapper.cpp
src/core/OneEuroFilter.cpp
src/core/StrokeResampler.cpp
src/core/InkEngine.cpp
src/output/IInkOutput.h
src/output/CanvasOutput.cpp
src/output/SyntheticPenOutput.cpp
src/ui/ControlPanel.cpp
src/ui/MagnifiedViewport.cpp
src/config/
tests/
docs/architecture.md
docs/compatibility.md
```
Use RAII for Win32 resources, clear thread ownership, bounded buffers and no allocations in hot path where practical. UI rendering must not block input. Use a high-resolution timestamp and diagnostics; avoid busy loops. Build instructions with Visual Studio 2022 or compatible MSVC and Windows SDK, CMake configure/build/ctest. Keep dependencies minimal.

## Implementation phases
1. Build native window and internal canvas, Raw Input diagnostics, calibration and safe mode toggle. No global injection.
2. Implement pure mapper and state machine, unit tests, magnified viewport and independent hover/write gain.
3. Add filters, resampling, interpolation, profiles, eraser, undo/redo and export. Compare against raw linear baseline.
4. Add synthetic pen output behind experimental toggle, test valid state transitions and target app compatibility. Implement suppression only after safety review and test emergency exit.
5. Benchmark, tune with actual mouse, document supported apps, package executable and settings. Do not invent benchmark results.

## Acceptance tests
- 300 calibrated input units at 3x, gain 1 produce 100 output units before clipping/filter lag.
- Fractional deltas accumulate correctly; X/Y gain and DPI mapping tested.
- Hover never changes canvas; 100 repeated down/up cycles without movement produce only dots.
- Large hover movement followed by down never creates a connecting line.
- Release during fast stroke produces no new geometry after up; compare canvas before/after release.
- Right erase never writes; both buttons and cancellation transitions safe.
- Test rapid strokes, tiny dots, sharp corners, circles, integrals, subscripts and superscripts.
- Test queue overflow, stale events, focus loss, unplug, lock, emergency exit, injection failure.
- Test multiple DPI settings, monitors and negative coordinates.
- Compare raw vs filtered path error, corner distortion, stroke length, event-to-render timing (p50/p95), CPU and memory. Target internal event-to-render p95 under 16 ms on a typical machine where achievable; measure rather than guarantee. Distinguish receipt-to-render from actual hardware-to-photon latency.
- External app compatibility matrix: hover, write, lift, erase, focus, duplicate mouse input. Mark untested/unsupported honestly.

## Codex execution instructions
Read this entire specification. Inspect repository first; do not overwrite unrelated work. Implement in phases, starting with a working native internal canvas and tests. Do not spend effort on a website. Use official Windows SDK declarations, verify API contracts and compile after each phase. If running outside Windows, write portable core tests and explicitly report native build/test limitations. Do not fabricate successful builds or compatibility. Provide source code, CMake configuration, README, tests, architecture and compatibility notes. Keep the application safe by default, with external injection disabled until explicitly enabled. Prioritize actual handwriting quality over decorative UI. Report decisions, blockers and remaining tests.
