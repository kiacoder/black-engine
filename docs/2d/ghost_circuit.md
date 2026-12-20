# Ghost Circuit

Launch the optional Win32 sample. The course menu opens first. Press **1** for
Underpass (the original course), **2** for Switchback, or **3** for Skyline
Sprint. **C** opens the menu without advancing the current race. Select a
course to start it from the beginning, or press C again to return.

- **Underpass:** route below the central divider; existing Round 4 record
  remains compatible.
- **Switchback:** weave below the first wall, above the second, and down
  to the goal.
- **Skyline Sprint:** race along the top and dive at the right edge. Cross
  the marked split on the new courses before going for the finish portal.

Use the arrows to drive. The HUD shows elapsed time, best time, split and
ghost split difference once both have crossed the split. The finish panel
shows the winning time, comparison and **R** to retry. **T** plays the
current recording, **D** plays the selected course's demonstration, and
**Space**, **N** and **Home** pause, step and rewind replays.

Windows saves one verified record per course under
`%LOCALAPPDATA%\BlackEngine\GhostTrial`. No online account or service is used.
The CPU reference renderer still emits the original classic replay bytes when
called without the optional presentation overlays.

## 2D physics follow-up (2026-12-17)

Ghost Circuit continues to use its original kinematic solver and replay format. The [rotating contact experiments](rigid_contacts2d.md) are separate.
