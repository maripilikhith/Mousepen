# Architecture and invariants

## Threads and ownership

The Raw Input receiver owns a message-only Win32 window on a dedicated thread, registers mouse usage 1/2 with INPUTSINK and DEVNOTIFY, parses WM_INPUT and timestamps receipt with QueryPerformanceCounter. It rejects null device handles (including typical synthetic mouse feedback), and forwards only mouse packets.

A 2,048-entry mutex-protected bounded queue separates capture from the engine consumer thread. Overflow clears queued samples and raises an explicit cancellation barrier. Pop refuses samples until that barrier is acknowledged. Device removal and input failures also disable the engine before notifying the UI. The UI must explicitly activate tablet mode again; no button transitions are silently discarded into a continuing stroke.

The consumer owns engine mutation under a short application mutex. Canvas rendering takes an immutable snapshot of committed strokes and a copy of the active stroke, then releases that mutex before Direct2D work. The UI owns windows, Direct2D/DirectWrite, pen API tests and all capture/restoration calls. Capture and engine processing remain separate from painting.

## Core modules

- `TabletMapper`: double-precision calibration and gain; output bounds; no accumulation outside bounds; DPI conversion helpers.
- `PenStateMachine`: disabled, hover, writing, erasing; right priority. Releasing right with left held does not restart writing. Cancellation blocks held buttons until a fresh press.
- `OneEuroFilter` uses a 1.5 Hz derivative cutoff and a position cutoff of clamp(625 / stabilization, 1, 120) + 0.035 × derivative magnitude. Elapsed time spans the packets combined into each accepted motion and is clamped to 0.1–50 ms. The guide compares signed and absolute turning rates with changes of acceleration measured on an 8 ms grid. It blends toward two stages of position smoothing during irregular reversals. The guide correction is bounded to 2.25 pixels at the default strength. The maximum additional gap between the smoothed tip and this guide is 0.25 + 0.022 × stabilization page pixels. Sharp turns bypass position smoothing, as does setting stabilization to zero.
- During pen contact the engine estimates heading from roughly the last 1.25 page pixels. At an established corner, it emits the preceding measured vertex if smoothing left a visible gap. Landing protection admits consistent early movement when net travel reaches half the configured tolerance across three samples, or the full tolerance across two. Back-and-forth click movement stays suppressed inside the landing window.
- `StrokeResampler`: uniform distance milestones with retained remainder and maximum 512 returned points. Large jumps retain their endpoint without an unbounded loop. The engine also emits the current fractional tail immediately; this intentionally adds nonuniform endpoints so tiny strokes remain visible without finalizing new geometry on release.
- `InkEngine`: validates sequence/time and device identity; drops motion from any packet carrying a button transition; resets filter, resampler and pending motion at transitions. Pen up emits End at the last emitted tip and adds no geometry. Down emits a dot.
- `IInkOutput`: Begin/Hover/Move/End/Cancel, with checked success and fail-safe cancellation.
- `CanvasOutput`: retained immutable strokes with shared history; whole-stroke geometric eraser using swept-segment intersections; undo/redo; 50,000 points/stroke, 250,000 live points, 4,096 live strokes, 64 undo states and a million retained history points. Capacity failure ends writing; erase and clear remain available.
- `SyntheticPenOutput`: native PT_PEN device; stable pointer ID; pressure 0–1024; explicit hover, down/contact, update, up and cancellation. Every injection is checked; last error is recorded; failure releases/destroys the device. Used by both external mode and the opt-in local test.
- `ExternalSession`: separate engine/output instance, screen-space client bounds, foreground target/PID/geometry/title validation, activation time fence, Raw Input sequence validation, and serialized injection. A 25 ms watchdog releases the pen independently of UI painting. A manually invoked Ctrl+Alt+T diagnostic feeds a short finite stroke into this engine; normal mouse strokes remain entirely event driven.
- `MouseSuppression`: dedicated thread with minimal low-level mouse/keyboard callbacks. Physical mouse events are suppressed only for the active matching target within a 500 ms UI heartbeat lease. Injected events and promoted tablet events pass through. Esc immediately disables suppression and posts a release notification. Tagged one-count probes are swallowed by the hook and verify that Windows has not silently removed it; zero-distance probes proved unreliable on this machine. Probing stops if hook health is lost. At most a few probe counts can escape during detection of a removed hook; no button probes are used outside the isolated native test.

## Rendering

Both views render the same document. Direct2D is explicitly configured for physical-pixel units at 96 render-target DPI; UI fonts and layout separately scale to the window's monitor DPI. Magnification is only a view transform; writing gain is applied exactly once in the mapper. The enlarged view uses a fixed anchor that can be repositioned while hovering.

Default constant-width strokes use cached path geometry, avoiding thousands of individual DrawLine calls per frame. Pressure-varying strokes retain per-segment width. Quadratic/cubic segments depend only on already-received points; control points are bounded to segment extents. Release does not adjust an existing curve or create a new endpoint.

The live document is session-only. PNG output uses WIC and the same drawing code, including the chosen paper. Saving settings uses temporary-file writing followed by atomic replacement. It does not serialize canvas history.

## Capture safety

Tablet mode is explicitly activated. The mouse is captured and clipped to the application's own canvas, and the cursor is hidden only locally. The app records whether it owns clipping; disabling an inactive app does not release another app's clipping. Esc, Ctrl+Alt+Esc, tray disable/exit, focus loss, capture loss, window changes, device removal, queue overflow, session lock, shutdown and output failure all terminate ink and restore local capture. Calibration also requires the emergency hotkey. Queued samples received before activation are fenced out.

External mode uses explicit F8 activation and does not clip the mouse. Its hook fails open outside the selected foreground target or after heartbeat expiry; the independent watchdog terminates pen contact. Queue overflow, device removal and Raw Input errors disable both engines. Window movement, resizing and title changes also stop external mode. Normal-integrity runtime needs no elevation, driver or NOLEGACY registration. The local synthetic test stops if its window loses foreground focus.

The target is a top-level foreground window, not a browser DOM element. The user must select a drawing tool and place the pointer on the drawing surface. Same-title tab changes or navigation within the same window are not a reliable target boundary; press Esc before navigating. Pen width, color and eraser interpretation belong to the target app. Keep's own eraser tool is the reliable erase workflow until native eraser flag behavior is qualified there.

## Requirements interpretation

- User feedback overrides the original initial axis gain: 2 instead of 1 at 3×, so the new default is twice as fast. The math profile retains the original mapping.
- Calibration uses a measured horizontal movement and assumes equal X/Y count density. Separate numeric calibration fields exist in JSON; a dedicated two-axis/device profile UI remains future work.
- Geometry erasing means whole-stroke erasing in this build; background grid remains intact.
- Profiles select movement magnification, gains and filter settings; the combo shows Custom when the effective gain differs.
- QPC is receipt time. A timestamp is not a hardware event time. The latency meter measures received ink samples through the render submission containing them, not photons.

## API references consulted

- [RAWMOUSE](https://learn.microsoft.com/windows/win32/api/winuser/ns-winuser-rawmouse)
- [RAWINPUTDEVICE flags](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-rawinputdevice)
- [Direct2D high DPI](https://learn.microsoft.com/en-us/windows/win32/direct2d/direct2d-and-high-dpi)
- [CreateSyntheticPointerDevice](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-createsyntheticpointerdevice)
- [InjectSyntheticPointerInput](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-injectsyntheticpointerinput)
- [POINTER_PEN_INFO pressure range](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-pointer_pen_info)
- [Pointer flags](https://learn.microsoft.com/en-us/windows/win32/inputmsg/pointer-flags-contants)
- [Low-level hook timeout/removal behavior](https://learn.microsoft.com/windows/win32/winmsg/lowlevelmouseproc)
- [Promoted tablet mouse events](https://learn.microsoft.com/en-us/windows/win32/tablet/system-events-and-mouse-messages)
- [Keep drawings](https://support.google.com/keep/answer/6395656?hl=en)
