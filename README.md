# Riftline Engine

A C++20 engine for Windows x64 games with native OpenXR, a desktop renderer and automated headset simulation. [Black Tide](https://github.com/jfbobier/riftline-black-tide) is the first game built on Riftline.

**[Watch Black Tide gameplay on YouTube](https://youtu.be/u6DBoWiZygs)** · [Engine architecture](engine/README.md) · [OpenXR test harness](engine/harness/README.md) · [MIT license](LICENSE) · [Dependencies](THIRD-PARTY.md)

## New in SDK 1.3.0

[Background activity](engine/SDK.md#background-activity) adds deterministic paths and work cycles, visibility checks and civilian reactions. The weather pass uses shared wind and rain intensity for both eyes. Try `rift sdk describe ambient --json`. [Watch the 20-second Black Tide demo](https://github.com/jfbobier/riftline-black-tide/releases/download/v0.9.0/Black-Tide-v0.9.0-City-Life.mp4) to see the same routines drive traffic, robot maintenance and a market evacuation.

## From SDK 1.2.0

[Lighting, physics and offline reference guide](engine/TRANSPORT.md) covers the ten updates, hardware budgets and test commands. The laptop preset keeps a raster path. Native D3D12 can opt into DXR for static shadows, secondary reflections and bounce with `--rtx-ultra`. [The material converter](engine/tools/bake_material.py) writes textured levels of detail. The SDK adds [hit reactions and fabric](engine/include/rift/sdk/dynamics.hpp) and [rigid prop controls](engine/include/rift/sdk/physics.hpp).

Agents can run `rift.cmd reference --stop=26 --backend=falcor` in a built Black Tide checkout. [Check-References.ps1](engine/tools/Check-References.ps1) compares a manifest of views, records per-region errors and checks a saved baseline. A missing GPU backend fails strict mode. Use `--backend=cpu` on a machine without the Falcor dependencies.

The graphics and physics changes are original Riftline implementations. [The Forge](https://github.com/ConfettiFX/The-Forge) informed the GPU visibility and reflection passes. [Wicked Engine](https://github.com/turanszkij/WickedEngine) informed probe lighting, layered materials and volumetric scattering. [NVIDIA Falcor](https://github.com/NVIDIAGameWorks/Falcor) informed light selection and supplies the optional offline path tracer. The tool supports [falcorcomp](https://falcorcomp.readthedocs.io/en/stable/src/getting_started/installation.html) as a Falcor distribution and [Mitsuba 3](https://github.com/mitsuba-renderer/mitsuba3) for CPU reference rendering. [Jolt Physics](https://github.com/jrouwe/JoltPhysics) powers rigid bodies, joints and impulses. The material baker uses [meshoptimizer](https://github.com/zeux/meshoptimizer) and [trimesh](https://github.com/mikedh/trimesh). Each external tool retains its own license.

### Squad coordination and zero gravity

[Squad coordination and zero gravity](engine/SDK.md#squad-coordination-and-zero-gravity) are included in SDK 1.2.0. The [tactics module](engine/include/rift/sdk/tactics.hpp) takes a stable squad snapshot, tracks sensory evidence and assigns cover and flank duties. The [flight module](engine/include/rift/sdk/flight.hpp) takes two tracked hands and collision callbacks. It has no game-specific controller bindings. Run `build.cmd engine-check` to check both modules.

[Furkan Baytak's Unreal AI system](https://github.com/FurkanBaytak/Unreal-Engine-5.4-EnemyAI-System) informed the patrol and interruption rules. [Blaž Čerpnjak's Unity opponent](https://github.com/blaz-cerpnjak/intelligent-opponent-shooter-game-unity) informed the investigation and lost-contact states. The implementation is original C++ with no imported assets or code from those projects. The five activity priorities and interruptible weapon windup fit a small state machine. [Boost.SML](https://github.com/boost-ext/sml) and [HFSM2](https://github.com/andrew-gresyk/HFSM2) were considered for nested behaviours. Neither is required to build the SDK. [Recast and Detour](https://github.com/recastnavigation/recastnavigation) remain the navigation backend.

## Download SDK 1.3.0

**[Download the SDK and OpenXR harness for Windows x64](https://github.com/jfbobier/riftline-black-tide/releases/download/v0.9.0/Riftline-Engine-SDK-1.3.0.zip)** · [Black Tide v0.9.0](https://github.com/jfbobier/riftline-black-tide/releases/tag/v0.9.0) · [SHA-256 checksums](https://github.com/jfbobier/riftline-black-tide/releases/download/v0.9.0/Black-Tide-v0.9.0-SHA256.txt)

[SDK guide](engine/SDK.md) · [API manifest](engine/Agent/API.json) · [Settings](engine/Agent/CVars.md) · [Test recipes](engine/Agent/Recipes/checks.md)

Run `build.cmd engine-check` and `rift sdk describe physics --json` from the repository root. Link against `Riftline::SDK` for C++20 math, input, world services, physics, navigation, animation, jobs, tick dependencies, settings and diagnostics. The engine's OpenXR probe runs with `rift test openxr`. [Black Tide](https://github.com/jfbobier/riftline-black-tide) supplies the game bindings and rendering adapter.

## Optional DLSS Quality

The native DX12 client now supports [DLSS Super Resolution](engine/DLSS.md) through NVIDIA Streamline. The MIT source includes the integration and headers. The proprietary runtime is an optional separate download. Black Tide v0.9.0 includes a launcher that offers to install that runtime on first use.

## Frame scheduling and native Direct3D 12

**[Previous engine package with the OpenXR harness](https://github.com/jfbobier/riftline-black-tide/releases/download/v0.6.0/Riftline-Engine-Performance.zip)** · [Black Tide Performance v0.6.0](https://github.com/jfbobier/riftline-black-tide/releases/tag/v0.6.0) · [GPU timings](https://github.com/jfbobier/riftline-black-tide/releases/download/v0.6.0/Black-Tide-Performance.csv)

The source tree now includes a native D3D12 renderer with three frame slots, indirect draws, asynchronous weather simulation and optional Tier 2 variable-rate shading. The D3D11 path shares the job scheduler, meshlet culling, shadow cache, GPU timing, adaptive resolution and late OpenXR pose updates. Black Tide builds both paths by default.

The [performance guide](engine/PERFORMANCE.md) describes the queue dependencies, graphics integration, fallback paths and repeatable OpenXR timings.

## Radiance rendering

[Download the standalone Radiance engine archive](https://github.com/jfbobier/riftline-black-tide/releases/download/v0.5.0/Riftline-Engine-Radiance.zip) · [Black Tide v0.5.0](https://github.com/jfbobier/riftline-black-tide/releases/tag/v0.5.0)

Compiled shaders are cached per GPU driver and rechecked on startup. The [Radiance guide](engine/RADIANCE.md) covers the Shader Model 5 passes, resource bindings, laptop budgets and coefficient packer. A native OpenXR client can supply `stereoViews` to process two views together. Devices without vertex-stage render-target array indexing keep the separate eye path.

Riftline uses the fitted coefficients from [selfshadow/ltc_code](https://github.com/selfshadow/ltc_code) for rectangular lights. Credit goes to Eric Heitz, Jonathan Dupuy, Stephen Hill and David Neubelt for [Real-Time Polygonal-Light Shading with Linearly Transformed Cosines](https://eheitzresearch.wordpress.com/415-2/), ACM Transactions on Graphics (Proceedings of ACM SIGGRAPH 2016) 35(4), 2016.

The other six implementations are original Riftline code informed by [Filament](https://github.com/google/filament) for GGX filtering, [MJP’s Shadows](https://github.com/TheRealMJP/Shadows) for stable cascades, [UnrealEngineSkyAtmosphere](https://github.com/sebh/UnrealEngineSkyAtmosphere) for sky scattering, [Wicked Engine](https://github.com/turanszkij/WickedEngine) for rain and particles, [Intel XeGTAO](https://github.com/GameTechDev/XeGTAO) for horizon integration and [StereoKit](https://github.com/StereoKit/StereoKit) for instanced stereo. See the [implementation notes](engine/RADIANCE.md) and [upstream notices](engine/vendor/radiance).

## Convert photogrammetry for VR

[The standalone scenery pipeline](engine/SCANS.md) takes static GLB scans and a JSON catalog. It bakes reprojected materials, three levels of geometry and optional skyline silhouettes. The C++ helper selects one representation per object for both eyes. No game checkout or headset is required to author scenery.

## Test without a headset

Extract the full repository, open PowerShell in the root and run

```powershell
.\engine\harness\Verify.ps1
```

The prebuilt Windows x64 probe renders to both eyes, moves the simulated head and checks the tracked controller and trigger. The runner exercises Direct3D 11 and the experimental Direct3D 12 path with Khronos validation. Each run writes stereo captures, logs and a JSON report to `xr-capture`. It leaves the system OpenXR runtime unchanged.

The [harness directory](engine/harness/) includes the simulator source, binaries and controller scenarios. It runs offline on a Direct3D-capable Windows PC. The game, a headset and Python are optional.

## Build from source

Use Visual Studio C++ Build Tools, a Windows SDK, CMake and Ninja. The build uses vendored source dependencies.

```powershell
.\build.cmd engine-check
.\build.cmd xr-harness
```

The first command builds the standalone engine and runs its simulation checks. The second rebuilds the probe and simulator. The [engine guide](engine/README.md) covers integration, frame ownership and the worker pool used for physics, character decisions and animation.

## Engine features

- Native OpenXR swapchains, predicted poses, controller input, haptics and optional per-eye visibility masks
- Direct3D 11, native Direct3D 12 and a D3D11On12 compatibility path
- Jolt rigid bodies and constraints, Recast and Detour navigation, and RVO2 crowd avoidance
- ozz-animation sampling and blending, leg placement, arm IK, gaze limits and directional audio filters
- [Clustered lighting, reflection probes, roughness filtering, colored bounce light and impact decals](engine/GODOT.md)

For a working example of level generation, inspection and scripted playtesting, see [Black Tide’s command-line authoring tools](https://github.com/jfbobier/riftline-black-tide/tree/main/games/black-tide).

## Godot credits

Thanks to the [Godot Engine](https://godotengine.org/) contributors, Juan Linietsky and Ariel Manzur for the MIT-licensed rendering, OpenXR and animation references. See [implementation notes and upstream source links](engine/GODOT.md) and the [Godot MIT license](engine/Godot-LICENSE.txt).
