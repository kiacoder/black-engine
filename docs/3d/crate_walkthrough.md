# Black Engine: Walkable Crate Lab (H-035)

A separate Windows first-person prototype in the standalone Crate Lab build.
The Jolt/Bullet comparison and Ghost Circuit still use their original entry
points and fixtures. This room uses Jolt only; it is not an engine-wide backend
selection. Physics and input run in fixed 60 Hz ticks; the rigid body world
uses two collision steps. The camera reads a renderer-neutral snapshot.

## Play

- **WASD** walk and strafe, **arrow keys** look around.
- **E** shove when the crosshair highlights a crate. The ray is cut off at
  2.65 m and stops at the first collider, including walls.
- **Space** jump, **R** reset, **P** pause, **N** single step while paused.
- Try the crate straight ahead, then turn left toward the stack or right and
  forward toward the ramp and raised platform.

[Jolt's CharacterVirtual](https://jrouwe.github.io/JoltPhysicsDocs/5.3.0/class_character_virtual.html)
supplies capsule contacts, slope constraints, floor stick and stair steps.
A shove applies a horizontal impulse at the actual ray contact, including
the off-center torque. Input does not directly translate crates or player
through walls. The viewer is a small, CPU-only perspective rasterizer with
near clipping and a depth buffer; no main renderer or GPU parity claim.

## Build and verification

Follow [Crate Lab build instructions](crate_lab.md). The walkable executable
does not require the optional Bullet checkout. Run `black_crate_walk.exe`.
The headless check uses the same scene as the UI. On THINKCOCO it measured
0.773 m starter crate displacement, capsule wall stop at x=-7.490 m,
0.995 m jump height and ramp exit at y=1.570 m. It also checks a missed shove,
grounded landings and reset. The Windows smoke test drives the actual input
handlers and renders a frame from real live simulation state.
