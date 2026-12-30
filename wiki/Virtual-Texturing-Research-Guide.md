# Virtual textures: indirection, borders and binding

Reading guide to Antoine Richermoz and Fabrice Neyret, *The Sad State of Hardware Virtual Textures*, 2025 technical report. [HAL record](https://hal.science/hal-05138369v1) · [Reviewed PDF](../research/pdfs/hardware-vt-sad-state-2025.pdf) · [Authors’ benchmark code](https://gitlab.com/rcmz/sparsetexturestests). Findings are a snapshot of the tested Vulkan drivers, not present-day vendor guarantees.

## The indirection contract

Virtual addresses refer to positions in a large logical image. A physical cache stores only resident tiles. Software schemes usually resolve a virtual tile through a page table into an atlas slot, map the local tile coordinate, then sample. Define how to handle misses: for example, use the nearest resident coarser mip instead of sampling an uninitialized slot. Record generation or ownership when recycling physical slots so stale feedback cannot refer to a different tile accidentally. For hardware sparse schemes, consult the specific API/device for supported formats, granularity, visibility and behavior on nonresident samples.

## A filter crosses virtual neighbors

Adjacent virtual tiles may be arbitrarily far apart in the atlas. Hardware interpolation within one physical tile is straightforward; interpolation across tile boundaries needs support. The report compares explicit taps, stochastic taps with temporal accumulation, and copied borders (PDF p. 5). Borders make common samples affordable but consume memory and make updates dependent on virtual neighbors. Trilinear filtering adds a second mip lookup; anisotropic footprints can extend past a one-texel guard band. The atlas layout is not a substitute for tracking the footprint.

**Example calculation:** A square 128×128 tile with a one-texel guard on each side has 130²/128² − 1 ≈ **3.15%** extra texels. An analogous cubic tile has 130³/128³ − 1 ≈ **4.76%** extra voxels. These are geometric overheads before allocation rounding, compression or metadata. Measure byte costs for your actual formats.

## Split residency from steady-state sampling

The report's sampling and mapping tests are intentionally different (PDF pp. 10–13). A fast hardware sample after all tiles are resident does not make frequent driver remapping cheap. The authors report nearly 300× disparity between fastest and slowest tested **hardware binding** cases, on their mix of operating systems and drivers. Treat that figure as a warning to benchmark mapping behavior, not as a multiplier for your own workload. Measure CPU submission, completion latency, cache misses and fallback visibility separately.

**Exercise:** Fill adjacent pages with a continuous gradient, deliberately put dissimilar tiles next to each other in the atlas, and move a sample over the logical edge at multiple LODs. Start with the [tile-seam lab](Lab-Virtual-Texture-Seam.md). Related: [Texture sampling](Textures-and-Sampling.md), [GigaVoxels DP](GigaVoxels-DP-Research-Guide.md).

**Allocation example.** For one uncompressed RGBA8 tile, the guard adds (130² − 128²) × 4 = 2,064 bytes. The [seam lab](Lab-Virtual-Texture-Seam.md) demonstrates why a guard must be refreshed when neighboring data changes.
