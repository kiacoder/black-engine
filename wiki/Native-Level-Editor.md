# Black Engine Native Level Editor

**Status, 29 December 2026:** a Windows development-preview feature available from the current source build. The December 25 downloadable Project Horizon package predates it.

Start the mountain base in editor mode with run-project-horizon-cumulus.cmd d3d12 --editor from a checkout with the authorized demo assets. In an already-running native application, F2 opens the editor. The original demo world is not modified by authoring.

## Editing the world

The compact workspace exposes a named hierarchical outliner, searchable content, real 3D translate/rotate/scale gizmos, selection outlines, multi-selection and chronological transform/lifecycle history. Hold the right mouse button and WASD/QE to navigate. Q/W/E/R select tools, X changes transform space, F focuses, Ctrl+Z/Y undoes or redoes; Ctrl+, opens editor preferences. Fine transform settings remain separate from world units. Object tags and custom icons are optional.

The authored Horizon level now has 3,420 entities (3,492 with the existing player rig); these counts describe the source editor, not the earlier release’s 151 authored entities.

Delayed editor commands now reject stale/foreign observations before mutation, including modal confirmations, recovery actions and portable asset imports. [Command provenance contract and tests](../docs/BLACK_ENGINE_EDITOR_COMMAND_PROVENANCE_2026-12-30.md).

## Project storage

| Format | Purpose |
| --- | --- |
| .bescene | Reference document requiring compatible original source catalog |
| .beproject V5 | Default portable single-scene file with named embedded assets and semantic directory |
| V6 | Earlier independent managed multi-scene format, still readable |
| V7 | Default managed projects, deduplicating verified exact aligned chunks across up to 32 scenes |
| V8 | Explicit semantic project Save As; reuses independently checked exact material/texture/mesh fragments despite metadata offsets |

Tools > Manage Project Scenes enables multi-scene projects and startup-level selection. Tools > Browse Portable Project Assets or Browse Current Project Assets inspects materials, textures and meshes independently; imported portable assets are embedded. This is not arbitrary foreign-format asset cooking or global UUIDs. V1–V4 are earlier readable versions.

Regular Save, Save As, idle recovery, level switch and Open run isolated CPU work in the background. Live changes after a save capture remain dirty; stale load results are refused before publication. Atomic full-file replacement and exact prior-byte guards protect the original file. Recovery copies are independent, and recovery opens as unsaved. GPU upload and final UI/renderer publication are still synchronous.

## Measured evidence and limits

A full Horizon CPU fixture has 3,492 entities and 3,415 source records. With two shifted-metadata scene variants, V8 used 197,392,013 bytes instead of 412,250,040 V7 bytes (52.12% smaller), with exact reconstruction. One metadata-only edit in that fixture encoded in 3.22 s versus a 22.69 s full rebuild (7.05x latest merged CPU run with the editor open concurrently, in memory, byte-identical output). An earlier run measured 1.76 s versus 11.54 s (6.54x). Startup-only lazy activation deferred inactive archives. Actual local native and D3D12 WARP checks passed; the merged-source Windows verification executable passed 11/11 scoped CTests, native editor/WARP/Horizon asset preflight and exact 3,720,804-byte framebuffer restoration. Hosted CI qualification is separate. WARP is software graphics; the RTX first-frame launch does not constitute a complete hardware regression.

The project is not production-qualified. Some selection-outline artifacts on complex geometry remain reported, arbitrary import/cook and asynchronous GPU streaming remain open, and full-tool accessibility and physical-adapter testing are separate gates.

- [Native editor guide and dated engineering evidence](../docs/BLACK_ENGINE_EDITOR.md)
- [Build instructions](../docs/PLATFORM_BUILD.md)
- [Public benchmark register](../docs/PUBLIC_BENCHMARKS.md)
- [Public issue register](../docs/PUBLIC_ISSUES.md)
- [Live public website and CI](https://kiacoder.github.io/black-engine/)
