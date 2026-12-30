# CORE character-editor key removal — 30 December 2026

Starting source: 26da731c35ded4de981b39470dc5691fd20cb0c7. Audit record A4-F-08.

The public character editor session API used exact double equality for deletion. A key authored at 0.3 seconds could not be removed using the computed time 0.1 + 0.2. The newly added test reproduced the failure on Windows Release before any implementation change.

Removal now favors an exact authored time; otherwise it accepts only a unique key in the requested node/clip track within a tightly bounded numerical roundoff tolerance (eight scaled double epsilons, at most one nanosecond). It is not frame snapping. Ambiguous, missing and invalid requests leave state and undo/redo history unchanged. Key creation, serialization, exact timestamps, interpolation and track isolation are preserved. No new file format or GPU path is involved.

[Session implementation](../engine/character_editor_session.cpp) · [API contract](../engine/character_editor_session.h) · [Regression tests](../tests/character_editor_session_tests.cpp).

Windows Release before repair: 1/1 targeted test failed at arithmetic-roundoff removal. After repair: strict named gate 2/2 passed (character editor session and animation runtime, no skips or omissions). Tests include project save/reopen, undo/redo, exact matching when close distinct keys coexist, approximate ambiguity refusal, and invalid or unrelated track rejection. Existing shortest-path animation and imported/cooked rig fixtures remain enabled. Clean Ubuntu WSL GCC 15.2 Release built and passed both full executables. The first WSL attempt referenced an expired temporary build directory and was not counted; the clean configure/build passed. The independently reproduced repair is local-verified pending hosted CI.

The separate quaternion consolidation candidate A7-CPU-04 is not closed by this change. The existing editor interpolation receives validated Euler endpoints; a reachable zero-norm failure has not been demonstrated in this batch.

## Hosted qualification

All eight push workflows passed on exact 797906c2449f873fd810500f0bc8e2838bc83b7d: Windows, Linux, scene interchange, repository integrity, CPU parser sanitizers, browser WASM, standalone physics and Pages. A4-F-08 has qualifying hosted evidence.
