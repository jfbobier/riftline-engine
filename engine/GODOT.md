# Lighting and character motion in Riftline

## Credits

Thanks to the **Godot Engine contributors**, Juan Linietsky and Ariel Manzur. Riftline adapts the roughness filtering and box projection maths from [Godot 4.6](https://github.com/godotengine/godot/tree/4.6-stable) and uses its XR and animation work as design references. The [Godot MIT notice](Godot-LICENSE.txt) accompanies this source. [Godot authors](https://github.com/godotengine/godot/blob/4.6-stable/AUTHORS.md)

| Godot reference | Riftline implementation |
|---|---|
| [Image roughness mipmaps](https://github.com/godotengine/godot/blob/4.6-stable/core/io/image.cpp#L2066) | [Material moments](include/rift/focus.hpp) filter the linear ARM green channel with the mean of the original tangent normals. The normal texture has twice the ARM resolution on each axis. |
| [Reflection projection](https://github.com/godotengine/godot/blob/4.6-stable/servers/rendering/renderer_rd/shaders/scene_forward_lights_inc.glsl#L839) | [ProbeBank](include/rift/focus_gpu.hpp) stores six static HDR cubemaps, one per equally spaced Z section. The [HLSL](include/rift/focus.hlsli) projects the reflection onto a local box and blends neighbours. Roughness selects the [GGX-filtered mip](RADIANCE.md) if the filter shader is supplied. A hardware mip chain remains available as a fallback. |
| [OpenXR mask](https://github.com/godotengine/godot/blob/4.6-stable/modules/openxr/extensions/openxr_visibility_mask_extension.cpp) | [HiddenArea](include/rift/visibility.hpp) validates each eye independently. The optional renderer member `hidden` receives a selection before the eye draw. Project the runtime mesh at near depth with the current asymmetric frustum before the main depth pass. Empty or invalid masks leave the full view enabled. |
| [Two-bone IK](https://github.com/godotengine/godot/blob/4.6-stable/scene/3d/two_bone_ik_3d.cpp) and [look-at limits](https://github.com/godotengine/godot/blob/4.6-stable/scene/3d/look_at_modifier_3d.cpp) | [Arm and gaze helpers](include/rift/focus.hpp) work directly on sampled skin frames. Pass three bind-space pivots, a world-space wrist goal and an elbow direction. The return value is reach error in metres. |

## Integration

The grid, projected impacts and diffuse return are Riftline implementations. Per section, pass linear diffuse reflectance by voxel to [Irradiance::integrate](include/rift/irradiance.hpp). It derives static lamps from emissive geometry and propagates reflected light from solid cells. The CPU bake can run on the existing streaming worker.

Once per simulation frame clear the light grid, add static and moving lights, then bind the grid and the current impact list. Cells cover 3 metres per axis within the volume from (-12, -3, -78) to (12, 12, 12). Each keeps the eight highest-ranked lights and four newest overlapping marks. Up to 256 lights and 64 marks are accepted. Marks fade over their last three seconds and expire after 18 seconds. Clear the list when changing levels.

Use shader model 5.0. The pixel shader expects the cube array, cells, lights, marks and probe boxes at t15 through t19. Include `radbase.hlsli` before `focus.hlsli` and bind the [Radiance constants and tables](RADIANCE.md). Supply the view frustum, clamp sampler, GGX function and irradiance grid accessors used by the shader. Both eyes share world data. Exclude moving geometry, HUD, flash, reflections and projected impacts from the static capture. Call `reset()` whenever a new section becomes resident. A capture budget of one face per frame fills all six probes in 36 rendered frames.

Run `build.cmd engine-check` for CPU regression checks. These include synthetic valid, missing and invalid OpenXR meshes. GPU and real runtime behaviour require a client.
