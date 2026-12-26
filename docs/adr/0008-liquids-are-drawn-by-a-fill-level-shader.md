# Liquids are drawn by a fill-level shader, not simulated as fluids

A liquid is a mesh of the Container's inner profile, and a shader cuts it off at the fill height that the chemistry library reports. The same shader draws stacked liquid Phases, settled solids, cloudiness, colour and the meniscus. A pour is a simple stream mesh whose volume comes from the library. Particle or grid fluid simulation would use the whole frame budget of the minimum-spec laptop on one beaker, and it could not guarantee that the volume on screen matches the volume in the simulation.

## Consequences

- What the student reads at the meniscus is exactly the simulated volume, so burette readings are trustworthy.
- `data/apparatus.json` holds one inner profile per Container. The 3D model, the liquid mesh and the volume-to-height calculation are all generated from it and must never be edited separately.
- Liquids do not slosh or splash physically. Splashes are Hazard events with their own effect.
