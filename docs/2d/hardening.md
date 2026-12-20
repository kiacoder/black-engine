# Numerical and lifetime invariants

B-067–072 reject unrepresentable affine inverse coefficients before narrowing and inverse matrices that narrow to singular. This is not a condition-number guarantee. Texture2D and ReferenceImage2D moves leave zero-dimensional empty sources; access and sampling/export reject invalid resources. Copy assignment stages a copy before replacement. Animation2D moves leave a safe empty timeline; invalid playback modes are rejected. AnimationPlayer2D moved-from state is inactive and rejects timeline operations until reassigned.

Entity2D now includes a process-local monotonic scene identity. Foreign and destroyed-scene handles cannot alias live entities merely by sharing an index and generation. Scene2D cannot be copied or moved, preserving bound-store lifetime and identity. Identity is not a stable serialized or cross-process identifier. SceneSprites2D still requires its scene to outlive it. Existing two-field aggregate handles are invalid unless issued by a scene.

The hardening suite covers range overflow, moves, reuse, invalid animation modes, and cross-scene rejection. TileMap2D lifetime and other value types require separate review.
