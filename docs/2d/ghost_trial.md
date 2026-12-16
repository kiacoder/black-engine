# Ghost trial

Open the optional Win32 replay sample and steer with the arrow keys. Reach the
green goal to set a session best. Press R to retry alongside your translucent
violet ghost; the clock starts with your first directional input. At the end,
a negative delta means you beat the pace, a positive delta means you were
slower, and TIED means both runs finished on the same simulation tick.

The ghost is drawn from your recorded inputs in a separate simulation. It
does not participate in live movement, collisions, or victory. It steps only
through live ticks up to the finish, so a long display frame cannot move it
ahead of the live race. On Windows a new best is saved locally, then restored automatically when the app
starts. Ties preserve the first recording. T and D still open normal replay
and the built-in demo. T leaves replay and restores the preserved race.

The file is `%LOCALAPPDATA%\BlackEngine\GhostTrial\course-v1.trace` and contains
only this course's movement commands. Nothing is uploaded. Startup verifies
that the saved trace actually wins on its last tick before loading it. If the
file is damaged or inaccessible, the game still plays normally. The title
shows `PB loaded`, `SAVED`, or `NOT SAVED` as applicable. A slower or tied run
does not overwrite a valid faster record. New files are flushed then replaced
in the same directory; an exclusive lock guards competing writers.
