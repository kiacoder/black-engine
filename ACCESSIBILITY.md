# Black Engine Accessibility Statement

Black Engine is an experimental engine and renderer. We want its documentation, downloads, and demos to be usable by people with different access needs. This preview has not been through a formal accessibility audit, so we do not claim conformance to an accessibility standard.

## What to expect

- The [README gallery](README.md) includes text descriptions for the logo and screenshots.
- The [public preview guide](docs/PUBLIC_PREVIEW.md) describes the Windows download and its scope in text, without requiring the images.
- Desktop gameplay now supports keyboard-only look with the arrow keys, configurable movement/look bindings, focus/IME-safe key state and an optional XInput path. The message-owned input and remap/gamepad mapping contracts have bounded CPU/native message tests; an attached physical gamepad is not yet qualified.
- Press V or set BLACK_ENGINE_REDUCED_MOTION=1 to reduce idle/weather animation; movement and necessary feedback remain available. This is not a universal reduced-motion guarantee.
- The visible Windows scene editor (F2 or command-line --editor) uses native system-color controls, explicit MSAA/UI Automation names and roles, and keyboard navigation. A real Windows audit traversed all 26 tab stops in both directions; an independent UI Automation client discovered all 26 named focusable controls and exercised edit, invoke and toggle patterns. Current window text contrast was 21:1. The official signed portable NVDA 2026.3.3 independently announced all 26 control labels during actual keyboard focus traversal. The same cross-process UI Automation regression passed in active Windows high-contrast mode (16.3:1 system window text contrast), including valid and invalid edit feedback. The original theme and screen reader state were restored. VoiceOver is not applicable to the Windows-only native editor; accessibility across every tool and formal standards conformance are not claimed. See [desktop controls and configuration](docs/PLATFORM_BUILD.md#portable-preview-profiles-input-and-configuration-2026-12-25).

## Expanded source editor (29 December 2026)

The newer native workspace uses compact menus, keyboard shortcuts, named controls and tooltips, a dedicated hierarchy and asset/recovery dialogs. It retains native control and UI automation paths. Local native regression exercised project transactions as well as editor controls, but the new workspace has not repeated the earlier complete NVDA/high-contrast audit. Do not generalize the 26-control December 25 evidence to every new menu, overlay or dialog. See [current editor guide](docs/BLACK_ENGINE_EDITOR.md) and [public issue inventory](docs/PUBLIC_ISSUES.md).

## Reporting an accessibility barrier

Open a [GitHub issue](https://github.com/kiacoder/black-engine/issues/new/choose) if the report can be public. Include the affected page, demo, or command; what you were trying to do; and what would make it usable. If comfortable, include the app version, browser or OS, and relevant assistive technology or setting. Please leave out personal or medical details.
