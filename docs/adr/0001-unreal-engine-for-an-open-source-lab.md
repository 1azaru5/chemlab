# Unreal Engine 5 for an open-source lab

Status: superseded by [ADR-0004](0004-godot-4-on-a-minimum-spec-laptop.md) on 2026-12-24.

ChemLab is a 3D desktop app built on Unreal Engine 5, chosen over Godot 4 and Unity for visual fidelity, since realism is the product's core promise. This is surprising for an MIT-licensed project: Unreal itself stays under Epic's EULA, so anyone building the game needs an Epic account and must accept that EULA.

## Consequences

- Our code (MIT) and assets (CC-BY) are open, but the engine is not. Copyleft licences (GPL) were rejected partly because they conflict with linking against proprietary Unreal.
- Third-party Fab/Megascans assets can't live in the public repo, so all 3D assets are made by us in Blender.
- The chemistry simulation is kept free of Unreal (see ADR-0002), so the most reusable part of the project carries no Epic restrictions.
