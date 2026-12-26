# Godot 4 replaces Unreal, because the lab must run on a minimum-spec laptop

Supersedes [ADR-0001](0001-unreal-engine-for-an-open-source-lab.md).

ChemLab must run well on the laptop it is developed on: a Dell Latitude 7480 with a 2-core i5-6300U, 8 GB of RAM (7.3 GB usable), integrated Intel HD Graphics 520 and a 1366×768 screen. For Linux development, Epic recommends a quad-core CPU, 32 GB of RAM and a GeForce 2080, and its Vulkan support lists only AMD and NVIDIA drivers. Godot 4.8 names the Intel HD 510, one step below this laptop's GPU, as an example of its minimum. It is also MIT-licensed, so contributors no longer need an Epic account.

Godot's Compatibility renderer (OpenGL) with lighting baked in advance was chosen by measurement. The same test room of about 258,000 triangles, 40 pieces of glassware and 24 liquids was drawn at 1366×768 on this laptop:

| Renderer | Lighting | Frames per second | GPU time |
|---|---|---|---|
| Compatibility | baked | 237 | 2.5 ms |
| Compatibility | baked, glass bends light | 192 | 3.3 ms |
| Mobile | baked | 159 | 5.0 ms |
| Compatibility | live lights and shadows | 73 | 12.7 ms |
| Mobile | live lights and shadows | 54 | 17.4 ms |
| Forward+ | live lights and shadows | 42 | 22.9 ms |

The glassware was small on screen in this test, so close-up views of overlapping glass still have to be measured in the real lab.

## Consequences

- We give up Unreal's high-end rendering. Realism has to come from good models, baked light, and well-made glass and liquid shaders.
- Lighting is baked in Blender. Moving objects get cheap blob shadows, not live shadow maps.
- The chemistry library is unaffected (ADR-0002). It is wrapped as a Godot extension instead of an Unreal plugin.
