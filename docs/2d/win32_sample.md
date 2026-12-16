# Optional Win32 software reference sample

B-055 through B-060 add an isolated, opt-in Windows sample in tests/2d. It uses a Win32 message pump and GDI StretchDIBits with a top-down BGRA buffer, not the engine RHI. Arrow keys move the player; Escape or the window close button exits. The 160x96 frame is letterboxed with nearest-like COLORONCOLOR scaling. Focus loss clears all held input. The monotonic frame clock drives bounded fixed-step simulation.

Configure the standalone tests/2d project on Windows with -DBLACK_2D_WIN32_SAMPLE=ON, then build black_2d_win32_sample in Release. Run it explicitly for interactive use. The --smoke mode creates a hidden native window, sends a right-key message and focus-loss message, checks movement stops, then performs an offscreen GDI blit into a 320x240 DIB, checking RGB samples and a black letterbox pixel, and closes and checks WM_QUIT. It does not claim visible display pixel readback or human keyboard interaction.

The portable frontend suite checks viewport dimensions, BGRA conversion, focus release, and winning replay parity. No GPU backend or shared platform integration is included. The sample is not built by default.
