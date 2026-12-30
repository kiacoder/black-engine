# Rendering glossary

| Term | Working definition |
|---|---|
| BRDF | Reflected radiance per unit incident irradiance for a pair of directions at a surface, measured in inverse steradians |
| BSP / BVH | Space partitioning via planes / bounding hierarchy used to prune spatial queries; neither guarantees the same layout or traversal |
| Coverage | Fraction or mask of a sample footprint a primitive occupies; distinct from transparency |
| Clip space | Homogeneous coordinates before division by w |
| Clipmap | Nested spatial scales centered on a region of interest; used for resources such as terrain or shadow coverage |
| Culling | Rejecting candidates that provably need not contribute under an explicit test |
| Disocclusion | A surface becomes visible and has no meaningful samples in the previous view |
| Fence | Completion marker for submitted work. Resources can be reused only after all relevant uses finish and required synchronization is satisfied |
| G-buffer | Per-sample geometry/material attributes used by later shading |
| GI | Global illumination, with interreflection central to the term in real-time lighting practice |
| HZB | Hierarchical depth representation with a convention-dependent conservative reduction |
| IBL | Lighting derived from an environment representation |
| Irradiance | Incident radiant power per area, integrated over directions |
| Radiance | Directional light transport quantity, per projected area and solid angle |
| LOD | Level of detail, with a policy for representation choice and transitions |
| PDF | Probability density function in sampling contexts; not a file format in this usage |
| PCF | Percentage-closer filtering, combining shadow depth-compare results |
| Penumbra | Partial shadow from an extended light source |
| Premultiplied alpha | Representation where stored color is already multiplied by opacity |
| Readback | Transferring a GPU result to CPU-visible memory; may change workload timing |
| Residency | Whether the data needed by a GPU operation is available and valid for use |
| RHI | Render hardware interface, a contract separating renderer use from backend implementation |
| Tone mapping | Mapping scene signal to a display-oriented luminance range |
| Transmittance | Fraction of the original beam remaining after extinction along a path. Added emission and in-scattering are separate |

**Read next:** [Image formation](Image-Formation.md), [materials](Materials-and-Lighting.md), [GPU architecture](GPU-Architecture.md), [atmosphere](Atmosphere-and-Volumes.md).
