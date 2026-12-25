# Black Engine Accessibility Statement

Black Engine is an experimental engine and renderer. We want its documentation, downloads, and demos to be usable by people with different access needs. This preview has not been through a formal accessibility audit, so we do not claim conformance to an accessibility standard.

## What to expect

- The [README gallery](README.md) includes text descriptions for the logo and screenshots.
- The [public preview guide](docs/PUBLIC_PREVIEW.md) describes the Windows download and its scope in text, without requiring the images.
- Desktop gameplay now supports keyboard-only look with the arrow keys, configurable movement/look bindings, focus/IME-safe key state and an optional XInput path. The message-owned input and remap/gamepad mapping contracts have bounded CPU/native message tests; an attached physical gamepad is not yet qualified.
- Press V or set BLACK_ENGINE_REDUCED_MOTION=1 to reduce idle/weather animation; movement and necessary feedback remain available. This is not a universal reduced-motion guarantee.
- Screen reader behavior, high-contrast user interfaces and complete keyboard navigation across future editor and tools have not been independently audited. We do not claim formal conformance. See [desktop controls and configuration](docs/PLATFORM_BUILD.md#portable-preview-profiles-input-and-configuration-2026-12-25).

## Reporting an accessibility barrier

Open a [GitHub issue](https://github.com/kiacoder/black-engine/issues/new/choose) if the report can be public. Include the affected page, demo, or command; what you were trying to do; and what would make it usable. If comfortable, include the app version, browser or OS, and relevant assistive technology or setting. Please leave out personal or medical details.
