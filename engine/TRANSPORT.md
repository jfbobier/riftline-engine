# Lighting, physics and offline references

Riftline SDK 1.2.0 includes these features. [Settings](include/rift/sdk/settings.hpp) and [runtime reflection](Agent/API.json) describe the switches. The game submits a single lighting budget shared by the eyes. Each eye has its own camera, depth and lighting history.

| Feature | What runs in Black Tide | Where to look |
| --- | --- | --- |
| Dynamic diffuse light | A grid of surface samples evaluates nearby bright, moving lamps with occlusion and diffuse reflectance. A fraction of sites updates each frame after initial fill. | [Irradiance](include/rift/irradiance.hpp) |
| Layered surfaces | Authored base colour, normal and packed material maps, anisotropy, clear coat, fabric sheen and wrapped skin shading | [Shader functions](include/rift/transport.hlsli), [mesh reader](include/rift/coated.hpp) |
| Hybrid reflections | Roughness gates screen-space hits. Planar and box probes supply a base. Ultra can trace misses against static geometry. | [Compute pass](include/rift/transport.hlsl) |
| Light selection | Rank the candidate list by brightness, size, proximity, priority, visibility and recent selection before assigning lights to cells. | [Light grid](include/rift/focus.hpp) |
| Local fog | Integrate density, coloured scattering and partial visibility along each eye ray. Suppress haze in vacuum. | [Transport](include/rift/transport.hpp) |
| GPU visibility | Conservative 8 and 32 pixel depth tiles, parent bounds and per-eye meshlet and character visibility feed indirect draws. | [Compute kernels](include/rift/packets.hlsl) |
| Hit reactions | Local torso and knee springs for live actors. At defeat, strike the closest joint and damp the torso of a ten-body puppet. | [Dynamics](include/rift/sdk/dynamics.hpp), [Jolt integration](src/kinetics.cpp) |
| Breakable and moving scenery | Spawn, pose, drive, kick and retire rigid props. The game owns damage and fragment events. | [Physics API](include/rift/sdk/physics.hpp) |
| Zero gravity | Set world acceleration explicitly. Apply hand impulses and simulate drift for dropped weapons, bodies and debris. | [Physics API](include/rift/sdk/physics.hpp), [flight](include/rift/sdk/flight.hpp) |
| Cloth | Pinned particle grid with stretch, shear and bend constraints, wind, impact impulses and a projection callback for contacts. | [Fabric](include/rift/sdk/dynamics.hpp) |

Physics writes belong after the physics worker joins. Retire held objects when consumed and clear their keys on world replacement. The cloth solver is for small sheets. It has no volumetric deformation or self collision.

## Hardware tiers

| Option | Lighting resolution per axis | Features |
| --- | --- | --- |
| `--low` | 1/4 | Raster, 5 fog steps, reduced probe and cloth updates, no screen tracing |
| Default | 1/3 | Raster, 10 steps where fog is present, screen tracing and temporal reprojection |
| `--dx12 --rtx-ultra` | 1/2 | Native DX12, DXR 1.1, Shader Model 6.5. Inline queries for reflection misses, local shadowing and one approximate diffuse bounce |

Ultra is opt-in. Check the log for **RTX Ultra ready**, **DXR static triangles** and a positive **inline DXR** count. The capability check and acceleration build can fall back to compute raster lighting. The BLAS covers the static section triangle stream. Characters, moving machinery and separately instanced scans still use raster shading. Ray hits use approximate material colours. The renderer keeps its existing draw architecture and requires no Falcor runtime. Rebuild the checked-in DXIL with `engine/tools/Build-Rays.ps1 -Dxc path/to/dxc.exe` after editing the inline kernel.

Use `--no-dynamic-gi`, `--no-volumes`, `--no-ssr` and `--no-fabric` to isolate costs. `--no-ssr` also disables the traced refinement for reflection misses. The headset simulator accepts `-DX12 -Ultra` or `rift.cmd profile --rtx-ultra`. Verify frame times at your actual eye size. No frame generation is used.

## Agent reference workflow

Run from a built game checkout. With Arch WSL, prepare an isolated Python 3.11 environment in `~/.cache/rift-reference`. Install numpy and Pillow. For CPU comparisons install Mitsuba 3. For an NVIDIA GPU with a working compute driver and a supported graphics device install the [Falcor Python module](https://github.com/NVIDIAGameWorks/Falcor) or [falcorcomp](https://falcorcomp.readthedocs.io/en/stable/src/getting_started/installation.html) with PBRTImporter, GBuffer and PathTracer. The probe environment used falcorcomp 1.0.0 and Mitsuba 3.10.0. For a Windows Python environment with the Falcor bindings and their DLLs available, set `RIFT_REFERENCE_PYTHON` to the interpreter path instead. These packages are optional development tools and are absent from the game.

```powershell
.\rift.cmd reference --stop=26 --dx12 --rtx-ultra --backend=falcor --samples=64 --width=640
.\rift.cmd reference --contract=games/black-tide/contracts/ash-dividend.rift --stop=1 --low --backend=auto
$list = 'games/black-tide/Agent/reference-views.json'
$baseline = .\engine\tools\Check-References.ps1 -Manifest $list -Backend cpu -Tier laptop | ConvertFrom-Json
.\engine\tools\Check-References.ps1 -Manifest $list -Backend cpu -Tier laptop -Baseline $baseline.report
```

1. Capture a stable in-game camera and write the static triangles, fixture geometry, sun and sky. The runner creates an isolated folder under `agent-output`. Use `--backend=export` for a PBRT file without rendering.
2. The [adapter](tools/reference.py) runs the Falcor visibility buffer and path tracer in a child process. Strict `falcor` reports a failed run when unavailable. Only `auto` tries Mitsuba after a Falcor error. Explicit `cpu` skips the GPU tool. Check `comparison.json`, `falcor.log` and the recorded backend.
3. Inspect `comparison.png` from left to right for game, reference and amplified difference. The five highest-error cells are zero-based rows and columns on a 4 by 6 grid. Positive bias means the game's tile is brighter. Inspect these regions before tuning light placement, material reflectance or occlusion. Raw reference radiance is in `reference-linear.npy`.
4. Re-run the same view and backend. The batch tool accepts `-Only market`, `-Tier laptop|high|ultra`, `-Width`, `-Samples` and `-MaxIncrease`. A baseline requires matching scene and PBRT digests, backend, metric and tier. A changed scene needs a new baseline. Ultra checks require actual DXR execution. A positive error change above the threshold (default 0.02 on a 0–1 scale) fails the check.

The export is a diffuse approximation. It omits separate instances, character rigs, controller models, particles, animated skies, decals and the game's post stack. The comparison filters noise, clamps reference fireflies and matches exposure before scoring. Use it to find broad differences in occlusion and light distribution. A low error alone cannot establish photorealism, comfort or playability.

## Model conversion

From a glTF source directory, run `python path/to/engine/tools/bake_material.py path/to/materials.json output-folder 512` with numpy, Pillow, trimesh and meshoptimizer. Each input names a source, output name and triangle budget, with optional node-name include or exclude filters. The converter emits three LODs per RLM2 mesh, a shared RMT2 texture array and a JSON inventory. Supported map sizes are 256, 512 and 1024. External image files must be present alongside the glTF project.

The graphics and physics changes are original Riftline implementations. [The Forge](https://github.com/ConfettiFX/The-Forge) informed the GPU visibility and reflection passes. [Wicked Engine](https://github.com/turanszkij/WickedEngine) informed probe lighting, layered materials and volumetric scattering. [NVIDIA Falcor](https://github.com/NVIDIAGameWorks/Falcor) informed light selection and supplies the optional offline path tracer. The tool supports [falcorcomp](https://falcorcomp.readthedocs.io/en/stable/src/getting_started/installation.html) as a Falcor distribution and [Mitsuba 3](https://github.com/mitsuba-renderer/mitsuba3) for CPU reference rendering. [Jolt Physics](https://github.com/jrouwe/JoltPhysics) powers rigid bodies, joints and impulses. The material baker uses [meshoptimizer](https://github.com/zeux/meshoptimizer) and [trimesh](https://github.com/mikedh/trimesh). Each external tool retains its own license.
