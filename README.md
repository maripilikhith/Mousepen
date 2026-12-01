# MousePen 5.4.0 — floating graphics pad

[Download MousePen 5.4.0 for Windows x64](https://github.com/maripilikhith/Mousepen/raw/refs/heads/main/dist/MousePen-5.4.0-Windows-x64.zip), extract the ZIP, and open `MousePen.exe`.

## Write with the bottom-right pad

A cyan ring on the drawing page tracks the pen tip while hovering, writing and between strokes. Its open center marks where the ink lands. Esc removes the ring.

In version 5.4.0 the floating pad writes using left-button drawing gestures. Choose the pen, marker or eraser in the destination app and use the left button in the pad. F8 direct mode continues to send Windows pen events.

1. Open `dist/MousePen-5.4.0/MousePen.exe`. Click **Show bottom-right pad**. MousePen minimizes and leaves a small pad visible.
2. In Google Keep, open **New note with drawing** and select the pen. Point at the **top-left corner** of the part of the page you want to write in and press **F7**.
3. Point at the **bottom-right corner** of that writing area and press **F7** again. Choose an area clear of the floating pad.
4. Move the mouse to aim on the Keep page. The page receives hover movement, and the bottom-right pad shows the same location with a crosshair. Hold the **left button** to write. Release it to leave the pointer at the end of the stroke, then move to your next starting point.
5. **Esc** or **F7** closes the active pad and restores ordinary mouse control. In Keep, use its back arrow to finish the drawing.

The pad fits the proportions of your chosen area. A wide page gives a wide pad surface. The crosshair tracks the output tip, including movement settings and smoothing. Use a drawing or annotation tool in the destination app.

A native Windows x64 mouse-to-pen input engine, with external pen output and a separate practice canvas. Built with C++20, Win32, Raw Input and Direct2D. MousePen itself runs offline; Google Keep remains a separate web service.

## Google Keep: start here

1. Open `dist/MousePen-5.4.0/MousePen.exe` (or extract `dist/MousePen-5.4.0-Windows-x64.zip`). The following steps use the alternative F8 direct mode.
2. In [Google Keep](https://keep.google.com), choose **New note with drawing**. For an existing drawing, open it for editing. Select Keep's pen or marker tool.
3. Place the mouse pointer inside the drawing page and press **F8**. MousePen anchors its pen at that position and writes into the foreground app.
4. Hold **left mouse** and move to write. Release to lift the pen. Moving without a button repositions the pen.
5. Press **Esc** or **F8** to return to normal mouse control before clicking toolbars. Use Keep's Back button to return to the note and save through Keep.

Keep's tools control color, thickness, erasing and undo. To erase reliably, press Esc, select Keep's eraser, point at the drawing, then press F8 and use the left button. Right-button pen eraser flags are sent, but each app decides whether to honor them. MousePen's internal pen width, paper, PNG export and undo buttons apply to its practice canvas only. Writing size/speed, calibration and filtering affect external input.

This writes handwriting in a drawing area; it does not turn strokes into typed text in Keep's text-note field. F8 works only while MousePen is running. If F8 is already registered by another program, the UI reports that external mode is unavailable. Use one MousePen instance.

Optional output check: while external mode is active over a blank drawing area, **Ctrl+Alt+T** draws a small test zigzag through the same pen engine. It changes the current drawing; undo it with the target app's Undo after pressing Esc. No test mark is emitted during normal activation.

External writing automatically stops when its target loses foreground focus, moves, resizes, changes window title, or when a fault occurs. Press F8 again on the intended drawing page to resume. The target must accept Windows pen input and run at normal desktop integrity. OneNote, Journal and PDF apps have not yet been qualified here.

## Practice canvas

The built-in canvas is useful for calibration and practice. No installer or administrator access is needed. Keep the extracted folder writable so settings can be saved.

1. Press **F2** or click **Practice canvas**.
2. Move freely to hover. Hold **left** to write. Release to stop ink immediately.
3. Hold **right** to erase entire intersected strokes. Undo restores erased strokes.
4. Press **Esc** to release the mouse before using settings. **Ctrl+Alt+Esc** is the emergency exit while tablet mode is active.
5. Use **Writing size / speed** to make writing larger/faster. This build starts at twice the first preview's writing speed in response to your mouse trial.
6. Use **Save PNG** before closing. The canvas is currently session-only; settings persist, handwriting is not automatically reopened.

The lower view enlarges the same ink. Its anchor stays fixed; press **C** while hovering to center it around the current tip. The rectangle on the main canvas shows the magnified region. **F11** toggles fullscreen. **Ctrl+Z/Y** undo/redo and release tablet mode. Scroll the settings panel for paper, colors, curve modes and advanced controls.

## Calibration and speed

Click **Calibrate mouse**, move the physical mouse a measured **10 cm horizontally to the right**, then press **Enter**. Esc cancels. Calibration estimates counts per distance; repeat it after changing the mouse's DPI setting. One logical calibration unit represents 1/96 inch of desk movement; output is in document pixels. The initial 0.25 units/count is an explicitly uncalibrated starting value, not a claim that counts are pixels.

Writing delta = calibrated delta × X/Y gain ÷ magnification. Precision halves this gain. Hover and eraser gains are independent of magnification.

- Initial build settings: 3× magnification, linked X/Y gain 2, effective writing gain **0.667×**. This intentionally differs from the spec's 0.333× after the user's "too slow or too small" feedback.
- Mathematics profile restores **0.333×**. Micro: 0.15×; notes: 0.45×; diagrams: 0.5×; fast: 0.75×.
- Stabilization 0 or One Euro off bypasses filtering. Adaptive gain and simulated pressure start off.
- Clean landing suppresses back-and-forth click wobble. Consistent movement can begin a fine stroke within the 25 ms landing window. While writing, stabilization increases when the mouse repeatedly changes direction irregularly. At the default 25%, the additional correction is limited to 2.25 page pixels and ordinary tracking to another 0.8 pixels. Release ends the stroke immediately.

Select writing region lets you drag a smaller output rectangle while tablet mode is off. The region resets on window resize. The first mouse that produces a packet after enabling is selected for that activation; other devices are ignored. Unsupported absolute mouse packets are rejected.

## Output and limits

External mode connects the Raw Input engine to a Windows synthetic pen device. A dedicated mouse hook suppresses physical mouse actions while that mode is active over the selected foreground window, and permits injected pen input. A separate watchdog releases the pen on target changes or loss of the UI heartbeat. The native integration test verifies suppression, actual pen delivery, Escape, stalled heartbeat, window movement, focus loss and title changes.

See `docs/compatibility.md` for observed app results and qualification limits. A successful synthetic API call alone is not proof that every notes app accepts the stroke. In the advanced panel, **Allow local pen API test** enables a separate test against MousePen's own canvas.

Other limits: erasing removes whole strokes; no genuine hardware pressure/tilt; no handwriting recognition; no native document reopening; no saved multi-device calibration profiles. Rendering modes are causal and bounded, with no look-ahead tail revision or release extrapolation.

## Build and test (portable toolchain used here)

The `.tools` directory contains project-local LLVM-MinGW, CMake and Ninja. Nothing was installed system-wide. For a fresh source checkout, run `scripts/bootstrap-tools.ps1` once with internet access; it downloads pinned upstream packages and verifies SHA-256. JSON and Catch2 are vendored, so subsequent builds are offline.

```powershell
.\build.ps1
.\build\mousepen_tests.exe --reporter compact
.\build\mousepen_benchmark.exe
.\build.ps1 -Package
```

Use `-BuildDirectory build-next` when the old executable is open. `-CoreOnly` builds only the portable engine/tests. The application needs no compiler DLLs: the portable build statically links its C++ runtime and imports only Windows system libraries.

## Build with Visual Studio / Windows SDK

Install Visual Studio 2022 or compatible Build Tools with the Desktop development with C++ workload and Windows SDK. From a developer shell:

```powershell
cmake -S . -B build-msvc -A x64
cmake --build build-msvc --config Release
ctest --test-dir build-msvc -C Release --output-on-failure
```

The actual build in this workspace was verified with LLVM-MinGW/Clang 23.1.6 and its Windows headers. MSVC is supported by the CMake configuration but was not installed or tested here. Portable core tests can also run on Linux/macOS with `-DMOUSEPEN_BUILD_APP=OFF`.

## Native checks and measurements

```powershell
.\build\MousePen.exe --smoke-test
.\build\MousePen.exe --render-benchmark
.\build\mousepen_external_tests.exe
```

The smoke test briefly opens its own window, checks PNG export, tablet activation/emergency restoration, and actual synthetic pointer events received by the window. The external integration test opens isolated receiver windows and uses tagged test events to exercise the same suppression callback and pen path. Both need an unlocked interactive desktop; leave the mouse idle during them. They exit 0 only when their checks pass. The external test is deliberately separate from default CTest because it changes foreground windows. The render benchmark draws a deterministic 12,000-point scene in both views and writes `render-benchmark.txt` beside the executable.

`mousepen-diagnostics.txt` is written on exit or fault. Receipt-to-EndDraw latency, when physical ink samples exist, is distinct from hardware-to-photon latency. Core replay timings exclude rendering. No claim of meeting a universal latency target is made.

Settings use versioned, validated `mousepen-settings.json` beside the executable and atomic replacement. See architecture and compatibility documents for implementation choices, remaining tests and source links.
