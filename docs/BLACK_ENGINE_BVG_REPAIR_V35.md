# BVG-driven renderer repair V35 — 2026-12-04

Status: attribution complete for the existing seven LFX masks; localized repair experiment verified, rejected for promotion.

Matched V34 native main1080 GI-zero control: same executable hash, eleven shared inputs and cluster identical; only camera policy [46,0] changed. Replayed strongest qualifying original witness for all 26,613 mask occurrences (overlapping, not unique pixels), with original thresholds. Direct / GI / mixed counts:
- LFX001: 1858 / 457 / 1078
- LFX002: 2793 / 2456 / 482
- LFX003: 9497 / 3852 / 1655
- LFX004: 52 chroma witnesses replayed, no additive attribution
- LFX006: 1384 / 556 / 325
- LFX007: 58 / 90 / 5
- LFX008: 0 / 15 / 0

No negative nonleaf GI above 1e-5. Contact replay: 870 near-page direct pairs, 1659 unambiguous unique pixels, maximum scaled analytic BRDF/PCF error 0.000171815. Attribution: 361 sun, 485 local visibility, 24 mixed. Spatial oracle: 243 classified taps (130 clear, 113 blocked), 12 unresolved, one atlas mismatch (wood.glb, pixel 1867,659, light7 face3 sample0 texel59,26; atlas 2.758m versus independent CPU nearest 2.863m). Targeted 48 taps: 3 false-lit legacy taps at floor.glb pixels (802,691), (801,691), (816,690). True blocker 3.68337m, receiver 3.71800m.

Optional --local-bias-cap experiment limits existing bias by 5mm metric bias only for valid, sufficiently non-grazing, unclipped receiver-plane gradients. Guarded cap has zero wrong classified taps in targeted and spatial samples. Three native witness reductions match predictions within 6.437e-9 absolute luminance. 39,302 pixels changed, 38,203 darkened >1e-5, zero brightened. Broader masks grew (001 3393→3502; 002 5731→5845; 003 15004→15823; 006 2265→2294; 007 153→158). Full gate 59/68; candidate rejected, default unchanged. This demonstrates sampled repair, not full-scene correctness.

All 15 underlit centers and 15 comparison positions map to shell.glb triangle421, path3. Regional numerical integration maximum absolute error versus native 0.000590853 (256 samples); 128 versus 256 difference <=0.001095198. Model consistency, not independent physical truth. No arbitrary brightening.

Evidence: artifacts/visual_guardian/v35_lfx_attribution_verified.json, v35_contact_attribution.json, v35_contact_replay.json, v35_contact_taps.json, v35_changed_contact_taps.json, v35_guarded_cap_target_taps.json, v35_guarded_cap_sample_taps.json, v35_underlit_reference.json, v35_bias_cap_audit.json, v35_bias_candidate_quality/report.json. Three successful 80-frame captures. New attribution, bias and underlit tools retained; 4 attribution unit tests and selected suite pass. Next: isolate atlas mismatch and local/direct lighting causes, improve physically grounded guard rather than suppress masks.
