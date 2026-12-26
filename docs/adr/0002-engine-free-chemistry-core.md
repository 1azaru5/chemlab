# Chemistry simulation is an engine-free C++ library

Status: in force. [ADR-0004](0004-godot-4-on-a-minimum-spec-laptop.md) later replaced Unreal with Godot, and the same rule applies: read "Unreal" as "Godot" below.

All chemistry (Substances, Phases, Reactions, equilibrium, heat, Hazard detection) lives in a standalone C++ library with no Unreal dependency. Unreal wraps it as a plugin and owns only 3D presentation, input and visuals. This lets chemical correctness be unit-tested headless against textbook values, without Unreal's build cycle, and keeps the core reusable under MIT without Epic's EULA. Do not move chemistry logic into Unreal actors or Blueprints, even when that would be faster.
