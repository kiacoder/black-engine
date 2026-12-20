# CPU textures and reference demo

B-025 through B-030 add owned RGBA8 textures (nonzero caller-managed IDs), nearest/bilinear sampling with clamp-to-edge, affine UV interpolation, multiplicative RGBA tint and binary P6 PPM RGB export. The reference renderer accepts an optional texture store; all referenced IDs and filter modes are checked before drawing. Texture IDs can be replaced; callers manage lifetime and avoid concurrent mutation.

Filtering is in straight RGBA8 channel space, not linear-light or premultiplied; no mipmapping, anisotropy, texture decoding, GPU uploads or automatic atlas padding. Half-texel inset protects a single-pixel region in the test; larger atlas regions need appropriate padding/filter policy. PPM drops alpha rather than compositing it.

Build the standalone tests/2d CMake project and run black_2d_demo with an output path ending in .ppm. The example creates a scene with 28 textured floor tiles, a background and a rotated tinted sprite, collects visible sprites and renders a 320x180 CPU image. It is an offline reference, not a native-window game.
