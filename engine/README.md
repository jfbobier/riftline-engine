# Riftline Engine

**The open source VR-first agentic game engine SDK**

[Agent quickstart](Agent/Start.md) · [First client](examples/first-client/README.md) · [SDK](SDK.md) · [Brand assets](brand/README.md)

A native Windows x64 C++20 library for OpenXR and desktop games. The library compiles in isolation. The Black Tide campaign, renderer styles, actors, sound bank, input mapping to actions and mission rules live in the game. There is no editor process.

## Offline scenery

[Convert scans and bake distant silhouettes](SCANS.md) from the command line. The tool takes a JSON catalog and GLBs. It produces three levels of detail, reprojected maps and an optional eight-view atlas for skyline geometry. The same head position selects geometry for both eyes.

## Test stereo without a headset

Run `.\engine\harness\Verify.ps1` in PowerShell from the package root. The [included harness](harness/README.md) runs both graphics modes against its own simulator with Khronos validation and writes JSON and stereo captures. The independent client uses the same OpenXR code as the game. Use `build.cmd xr-harness` to rebuild the probe and simulator.

## Build a second application

Use an x64 MSVC developer shell with a recent Windows SDK, Ninja and CMake 3.22 or newer. The dependency sources and OpenXR headers are included. No network or Python is needed for the engine build.

```powershell
cmake -S engine -B build-platform -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-platform --parallel 4
ctest --test-dir build-platform --output-on-failure
```

From the combined tree, `build.cmd engine-check` builds and runs the same test. For another game, use `add_subdirectory(engine)`, link to `Riftline::Engine` and match the static MSVC runtime. Put the matching Khronos x64 loader DLL alongside any executable that calls OpenXR. See [the smoke test](tests/smoke.cpp) for a minimal non-rendering client.

## Frame ownership

| Component | Owner and inputs |
|---|---|
| [OpenXR](include/rift/vr.hpp), [graphics](include/rift/graphics.hpp), [timestamps](include/rift/timing.hpp) | The game loop owns session state, tracking, controller actions, frame prediction, swapchain access and presentation. Both eyes consume the same simulation and pose results. |
| [Job scheduler](include/rift/jobs.hpp) | The producer schedules independent tasks and indexed batches on two to six persistent workers. A group waits for all of its tasks and propagates exceptions. Nested calls execute inline. |
| [Navigation and local avoidance](src/steering.cpp) | Recast builds walkable polygons from collision geometry. Detour queries read the mesh. RVO2 computes desired velocities for nearby actors. The client resolves actual movement against gameplay collision. |
| [Animation](src/motion.cpp), [leg solver](include/rift/plant.hpp) | ozz compresses and samples the retargeted transform palette, with per-thread sampling state. The client selects clips, contacts, weapon alignment and hit reactions. |
| [Physics](src/kinetics.cpp) | A game-owned Jolt world has one writer at a time. Join the simulation job before accessing its results. Static boxes, linked bodies and bounded debris share the level coordinates. The API returns value poses for rendering. |
| [Irradiance](include/rift/irradiance.hpp) | Reusable CPU volume calculation and D3D uploads. Games provide emissive and blocker geometry. The game can bake the next section off-thread. |
| [Spatial audio](include/rift/spatial.hpp) | Directional stereo response filters. The game supplies waveforms and decides which cues need positional rendering. |

Black Tide batches enemy decisions against a stable view of the world and applies the results in order. Physics overlaps independent bookkeeping. The renderer builds actor geometry and skinning palettes while preparing the static scene. Use `--serial` to run scheduled work on the caller. Streaming and audio remain independent.

See [Frame scheduling and the Direct3D 12 backend](PERFORMANCE.md) for render passes, GPU visibility, pose updates and profiling. Define `RIFT_NATIVE12` in the client target to use the native backend. Black Tide's [CMake targets](https://github.com/jfbobier/riftline-black-tide/blob/main/games/black-tide/CMakeLists.txt) show how to ship both renderers.

## Reuse

The original engine source is MIT licensed. See [the dependency notices](../THIRD-PARTY.md). The three libraries in `vendor/native-src.zip` are source trees. CMake unpacks them into a build folder keyed by the archive hash. RVO2 is plain source under `vendor/rvo2`. To repack the archive, put each GitHub source ZIP in the same working directory, named `jolt.zip`, `ozz.zip` and `recast.zip`, and run `python engine/tools/pack-dependencies.py PATH` with Python 3.11 or later. The script validates the three digests before writing.

## Rendering and animation helpers

[Lighting, reflection probes, decals, OpenXR visibility masks and arm IK](GODOT.md) includes the Godot references and integration guide.

[The Radiance guide](RADIANCE.md) covers area lights, GGX filtering, stable shadow cascades, scattering, rain and sparks, horizon occlusion, stereo instancing and the driver-aware shader cache. For a game that accepts the command-line options, pass `-DualPass` or `-Low` to the OpenXR harness to exercise the separate eye path or laptop preset.
