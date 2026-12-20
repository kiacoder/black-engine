# Ghost Circuit | Windows playtest

Open `black_2d_win32_sample.exe`. Select a course by clicking its card, using
**1–3**, or using **Tab / Shift+Tab / Enter**. Use **arrows** to steer, **R** to
retry, **D** for a demo, **T** for recorded replay, and **C** for the menu.
Replay supports **Space** (pause), **N** (step) and **Home** (rewind).
The inline results panel offers mouse and keyboard retry/course controls.

## Architecture and assets

- `circuit_assets/sprites.h`: original indexed pixel art drawn for this sample;
  each character is a palette entry. No third-party assets, runtime download
  or package dependency.
- `circuit_art.h`: platform-neutral themed atlas/scene presentation. Decks are
  cached per course and animated entities are composited at 480 × 288. The
  original 160 × 96 reference renderer, trace, physics and saved runs are
  intentionally unchanged.
- `circuit_ui.h`: shared drawing/hit rectangles and press/drag/focus logic,
  independently tested. `win32_circuit_paint.h` binds it to native GDI.
- `win32_sample.cpp`: platform input, application lifecycle and save bridge.
  Paint/input/simulation are independently exercisable. The app does not
  keep re-rendering a paused replay or an idle menu.

Build the Windows target with `-DBLACK_2D_WIN32_SAMPLE=ON`, then use
`cmake --install <build> --config Release --prefix <package>` for a standalone
package. The MSVC sample links its C/C++ runtime statically. Use `--smoke`
for hidden controls/presentation tests without changing a real player profile.

## Release boundary

This is a release-build playtest, not a signed public installer. Visible
human play, DPI/input on fresh machines, accessibility tooling, and a
public release review remain separate qualification gates. Saves remain in
`%LOCALAPPDATA%\BlackEngine\GhostTrial` and are never uploaded.
