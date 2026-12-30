# BVG V41 - 2026-12-05

Actual V40 compact queue ID order paired with V27 archived per-receiver traversal counters and exact position bits. Seven pre-traversal key policies evaluated: current, cost16, cost64, unknown, spatial hash, weighted, edge. Same stable ordering within each candidate bucket. Weighted key min((full*256+bounded)/32,71)*32+(idx&31) predicted node-slot proxy reductions 5.26% main, 8.06% side, 6.80% close. Actual shader uses FP32 and narrow boundary certificates; model may differ, and approximate 32-lane work maxima are not GPU occupancy or timing. Evidence artifacts/visual_guardian/v41_order_audit.json. Selected weighted policy for independent V42 native qualification.

## Which baseline?

The main-view 5.26% uses the actual queue order (41,623,744 node slots). The simulated current policy gives 41,603,136 slots. Using that denominator yields **5.21%** for the same weighted candidate. Side and close agree across denominators. These are modeled work counts. Use the [queue-order audit](../tools/bvg_queue_order_audit.py) to inspect how groups are formed before interpreting the result as a scheduling change.
