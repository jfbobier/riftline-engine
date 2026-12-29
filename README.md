# ![Riftline Engine](engine/brand/riftline-banner.jpg)

<p align="center"><strong>The open source VR-first agentic game engine SDK</strong></p>

<p align="center">
  <a href="engine/Agent/Start.md">Agent quickstart</a> ·
  <a href="engine/examples/first-client/README.md">First C++ client</a> ·
  <a href="engine/Agent/API.json">API manifest</a> ·
  <a href="engine/harness/README.md">OpenXR harness</a> ·
  <a href="engine/brand/README.md">Brand kit</a> ·
  <a href="LICENSE">MIT license</a>
</p>

Riftline is a C++20 engine for Windows x64, native OpenXR and desktop games. Agents can inspect the API, change gameplay, build a client, run a simulated headset and compare stereo captures from the command line. Each of those steps works without a visual editor.

[Black Tide](https://github.com/jfbobier/riftline-black-tide) is the first game built on Riftline. [Watch gameplay](https://youtu.be/u6DBoWiZygs) or [explore the game's level tools](https://github.com/jfbobier/riftline-black-tide/tree/main/games/black-tide).

## Choose a starting point

| Goal | Start here |
| --- | --- |
| Build a first client | [Run or copy the CMake example](engine/examples/first-client/README.md) |
| Work on an existing game | [Agent task map](engine/Agent/AGENTS.md) · [SDK guide](engine/SDK.md) |
| Map a controller or change a tick | [Input and simulation](engine/Agent/Recipes/FrameLoop.md) |
| Add a moving actor, rigid body or sound | [World systems](engine/Agent/Recipes/World.md) |
| Compare both eyes without a headset | [Stereo testing](engine/Agent/Recipes/OpenXR.md) |
| Extend the SDK | [Registry and snapshot workflow](engine/Agent/Recipes/ChangeSDK.md) |
| Diagnose a failing build | [Troubleshooting](engine/Agent/Troubleshooting.md) · [Test matrix](engine/Agent/Recipes/checks.md) |

## Build from source

From the repository root in PowerShell, use Visual Studio C++ Build Tools, a Windows SDK, CMake 3.22 or newer and Ninja. Native dependencies ship in the checkout.

```powershell
.\build.cmd engine-check
if ($LASTEXITCODE) { throw 'Engine checks failed' }
.\engine\tools\Verify-SDK.ps1
.\rift.cmd sdk describe input --json
.\rift.cmd sdk schedule --json
```

This builds `rift-sdk.exe`, runs the first client and checks the SDK and platform. The first client exercises a controller press through several simulation steps, including pause and release. A headset and GPU are optional for these checks.

Link `Riftline::SDK` for the [public C++ interface](engine/include/rift/sdk). Link `Riftline::Engine` as well for native device and rendering integration. See [frame ownership](engine/README.md#frame-ownership), [settings](engine/Agent/CVars.md) and [dependencies](THIRD-PARTY.md).

## Downloads

**[Download SDK 1.4.0 and the OpenXR harness for Windows x64](https://github.com/jfbobier/riftline-black-tide/releases/download/v0.10.0/Riftline-Engine-SDK-1.4.0.zip)** · [Black Tide v0.10.0](https://github.com/jfbobier/riftline-black-tide/releases/tag/v0.10.0) · [SHA-256 checksums](https://github.com/jfbobier/riftline-black-tide/releases/download/v0.10.0/Black-Tide-v0.10.0-SHA256.txt)

SDK 1.4.0 includes spatial audio, a runnable C++ client, agent guides and branded Windows tools. [Download the Riftline brand kit](https://github.com/jfbobier/riftline-black-tide/releases/download/v0.10.0/Riftline-SDK-1.4.0-Brand-Kit.zip). [Download the Riftline Windows icon](engine/brand/riftline.ico) or [browse the logos](engine/brand/README.md).

## Test without a headset

The [OpenXR harness](engine/harness/) includes a simulator, a prebuilt probe and controller scenarios. Use a Direct3D-capable Windows PC. The process runs with its own runtime override and leaves the system runtime unchanged.

```powershell
.\rift.cmd test openxr --low
.\engine\harness\Verify.ps1
```

The first command returns a JSON result and the path to its captures. The second exercises both graphics modes with Khronos validation. Run `build.cmd xr-harness` to rebuild the probe and simulator.

## Engine features

- Native OpenXR swapchains, predicted poses, tracked controllers, haptics and per-eye visibility masks
- [Direct3D 11, native Direct3D 12 and D3D11On12](engine/PERFORMANCE.md), GPU timing, driver-aware shader caching, adaptive resolution and late pose updates
- [Clustered lighting, reflection probes, roughness filtering, colored bounce and decals](engine/GODOT.md) with [optional DXR paths](engine/TRANSPORT.md)
- Jolt rigid bodies and constraints, Recast and Detour navigation, RVO2 crowd avoidance and ozz-animation
- [Squad decisions and zero-gravity flight](engine/SDK.md#squad-coordination-and-zero-gravity), [ambient activity](engine/SDK.md#background-activity) and [head-tracked spatial audio](engine/SDK.md#spatial-audio)

### Spatial audio in SDK 1.4.0

The [spatial mixer](engine/include/rift/sdk/acoustics.hpp) tracks sources against the listener pose. It supports interpolated headphone filters, stereo speakers, Doppler shift, obstruction and room reflections. Publish scene snapshots to an XAudio2 worker or render offline. Inspect it with `rift.cmd sdk describe audio --json`. [Listen to the headphone demo](https://github.com/jfbobier/riftline-black-tide/releases/download/v0.10.0/Black-Tide-v0.10.0-Spatial-Audio.ogg) to hear a flyby, a market conversation and three acoustic environments.

### Background activity

[Background activity](engine/SDK.md#background-activity) adds deterministic paths and work cycles, visibility checks and civilian reactions. The weather pass uses shared wind and rain intensity for both eyes. Try `rift sdk describe ambient --json`. [Watch the 20-second Black Tide demo](https://github.com/jfbobier/riftline-black-tide/releases/download/v0.10.0/Black-Tide-v0.10.0-Spatial-Audio.mp4) to see the same routines drive traffic, robot maintenance and a market evacuation.

### Rendering and content tools

[Lighting, physics and offline reference guide](engine/TRANSPORT.md) covers the ten updates, hardware budgets and test commands. The laptop preset keeps a raster path. Native D3D12 can opt into DXR for static shadows, secondary reflections and bounce with `--rtx-ultra`. [The material converter](engine/tools/bake_material.py) writes textured levels of detail. The SDK adds [hit reactions and fabric](engine/include/rift/sdk/dynamics.hpp) and [rigid prop controls](engine/include/rift/sdk/physics.hpp).

Agents can run `rift.cmd reference --stop=26 --backend=falcor` in a built Black Tide checkout. [Check-References.ps1](engine/tools/Check-References.ps1) compares a manifest of views, records per-region errors and checks a saved baseline. A missing GPU backend fails strict mode. Use `--backend=cpu` on a machine without the Falcor dependencies.

[The standalone scenery pipeline](engine/SCANS.md) takes static GLB scans and a JSON catalog. It bakes reprojected materials, three levels of geometry and optional skyline silhouettes. The C++ helper selects one representation per object for both eyes. No game checkout or headset is required to author scenery.

Compiled shaders are cached per GPU driver and rechecked on startup. The [Radiance guide](engine/RADIANCE.md) covers the Shader Model 5 passes, resource bindings, laptop budgets and coefficient packer. A native OpenXR client can supply `stereoViews` to process two views together. Devices without vertex-stage render-target array indexing keep the separate eye path.

The native DX12 client now supports [DLSS Super Resolution](engine/DLSS.md) through NVIDIA Streamline. The MIT source includes the integration and headers. The proprietary runtime is an optional separate download. Black Tide v0.10.0 includes a launcher that offers to install that runtime on first use.

## Credits and implementation notes

The graphics and physics changes are original Riftline implementations. [The Forge](https://github.com/ConfettiFX/The-Forge) informed the GPU visibility and reflection passes. [Wicked Engine](https://github.com/turanszkij/WickedEngine) informed probe lighting, layered materials and volumetric scattering. [NVIDIA Falcor](https://github.com/NVIDIAGameWorks/Falcor) informed light selection and supplies the optional offline path tracer. The tool supports [falcorcomp](https://falcorcomp.readthedocs.io/en/stable/src/getting_started/installation.html) as a Falcor distribution and [Mitsuba 3](https://github.com/mitsuba-renderer/mitsuba3) for CPU reference rendering. [Jolt Physics](https://github.com/jrouwe/JoltPhysics) powers rigid bodies, joints and impulses. The material baker uses [meshoptimizer](https://github.com/zeux/meshoptimizer) and [trimesh](https://github.com/mikedh/trimesh). Each external tool retains its own license.

[Furkan Baytak's Unreal AI system](https://github.com/FurkanBaytak/Unreal-Engine-5.4-EnemyAI-System) informed the patrol and interruption rules. [Blaž Čerpnjak's Unity opponent](https://github.com/blaz-cerpnjak/intelligent-opponent-shooter-game-unity) informed the investigation and lost-contact states. The implementation is original C++ with no imported assets or code from those projects. The five activity priorities and interruptible weapon windup fit a small state machine. [Boost.SML](https://github.com/boost-ext/sml) and [HFSM2](https://github.com/andrew-gresyk/HFSM2) were considered for nested behaviours. Neither is required to build the SDK. [Recast and Detour](https://github.com/recastnavigation/recastnavigation) remain the navigation backend.

Riftline uses the fitted coefficients from [selfshadow/ltc_code](https://github.com/selfshadow/ltc_code) for rectangular lights. Credit goes to Eric Heitz, Jonathan Dupuy, Stephen Hill and David Neubelt for [Real-Time Polygonal-Light Shading with Linearly Transformed Cosines](https://eheitzresearch.wordpress.com/415-2/), ACM Transactions on Graphics (Proceedings of ACM SIGGRAPH 2016) 35(4), 2016.

The other six implementations are original Riftline code informed by [Filament](https://github.com/google/filament) for GGX filtering, [MJP’s Shadows](https://github.com/TheRealMJP/Shadows) for stable cascades, [UnrealEngineSkyAtmosphere](https://github.com/sebh/UnrealEngineSkyAtmosphere) for sky scattering, [Wicked Engine](https://github.com/turanszkij/WickedEngine) for rain and particles, [Intel XeGTAO](https://github.com/GameTechDev/XeGTAO) for horizon integration and [StereoKit](https://github.com/StereoKit/StereoKit) for instanced stereo. See the [implementation notes](engine/RADIANCE.md) and [upstream notices](engine/vendor/radiance).

## Godot credits

Thanks to the [Godot Engine](https://godotengine.org/) contributors, Juan Linietsky and Ariel Manzur for the MIT-licensed rendering, OpenXR and animation references. See [implementation notes and upstream source links](engine/GODOT.md) and the [Godot MIT license](engine/Godot-LICENSE.txt).

<details>
<summary>Earlier packages and benchmarks</summary>

**[Previous engine package with the OpenXR harness](https://github.com/jfbobier/riftline-black-tide/releases/download/v0.6.0/Riftline-Engine-Performance.zip)** · [Black Tide Performance v0.6.0](https://github.com/jfbobier/riftline-black-tide/releases/tag/v0.6.0) · [GPU timings](https://github.com/jfbobier/riftline-black-tide/releases/download/v0.6.0/Black-Tide-Performance.csv)

[Download the standalone Radiance engine archive](https://github.com/jfbobier/riftline-black-tide/releases/download/v0.5.0/Riftline-Engine-Radiance.zip) · [Black Tide v0.5.0](https://github.com/jfbobier/riftline-black-tide/releases/tag/v0.5.0)

</details>
