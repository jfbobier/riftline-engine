# Frame scheduling and the Direct3D 12 backend

Riftline separates game simulation, render preparation, command recording and GPU execution. All OpenXR calls and graphics state changes stay on the render thread. The same game code can build against either graphics backend.

## CPU work

[Jobs](include/rift/jobs.hpp) owns between two and six persistent workers. The producer can fork multiple independent tasks into a group and join at the first consumer. A group drains all outstanding work before its inputs can go out of scope. Worker failures propagate at the join. Small indexed batches and nested work run inline. Never mutate input shared by a running task.

In Black Tide, enemy decisions write private copies. The game thread commits them in order. The Jolt step can overlap independent timer and input bookkeeping. The game joins that step before issuing impulses or replacing the world. Actor geometry and batches of up to six skin palettes run concurrently with visibility, light preparation and static shadow work. Adjacent section generation and audio remain independent. `--serial` runs the scheduler inline.

## Geometry and shadows

[Meshlets](include/rift/packets.hpp) retain source triangle order. Each parent covers up to sixteen leaves. A leaf contains up to 64 ordinary triangles or one complete tube with medium and far alternatives. The original mesh is retained for shadows, probes, shelter depth and reflections. The tube generator records simpler radial cross sections. Projected radius selects a common detail level for both eyes. Existing scan detail levels and distant building silhouettes remain active.

[GPU visibility](include/rift/packets.hlsl) runs in two stages for the main view. First the compute shader tests parent and leaf bounds against the union of the view frusta and builds a compact index stream for the depth pass. Then an 8 × 8 depth reduction records the farthest sample per eye, including uncovered pixels. The shader rejects an object only if it is hidden in every relevant view. It keeps large bounds and near-plane intersections conservatively. A prefix sum and expansion pass preserve draw order. The GPU produces indexed draw arguments without a CPU readback.

The cast uses per-joint bounds computed from vertices with nonzero influence. Their transformed union bounds each skin. Compute sets the instance count of a hidden material span to zero. Held weapons and overlays always render at full detail. `--no-hlod` disables tube simplification. `--no-culling` selects the original direct draws.

Static shadow layers have separate depth allocations. Each light-space projection stays snapped until the head leaves its guard band. A section change, new sun direction, change of extent or change of market light pair invalidates the affected maps. Each frame copies the static depth and draws moving casters on top. The cache trades GPU memory and depth copies for fewer geometry draws. Use `--no-shadow-cache` to force refresh.

## Native graphics

[The native device](include/rift/d12/device.hpp) implements the renderer's graphics operations using D3D12 resources, pipeline state objects, command lists, descriptors, explicit transitions and ExecuteIndirect. The shared front end uses D3D11-style input descriptions and Shader Model 5 bytecode. The native path has its own cache identity. It requires no mesh shader hardware.

Three fence-protected slots own command allocators, upload pages, resource lifetimes and shader-visible descriptor heaps. The renderer submits shared passes before the final pose update. The graphics queue can draw opaque geometry while the compute queue simulates rain and sparks. The compute list waits on the prior graphics submission. On a shelter change the first dispatch stays on the graphics queue. Graphics waits for compute before reading the particle buffer. A capture explicitly drains pending work. `--no-async` keeps weather on the graphics queue.

The game builds `Riftline12.dll` alongside `Riftline.exe`. Launch with `--dx12` to use the native backend. `--dx12 --bridge` requests D3D11On12 directly. If the module is unavailable the launcher can still use the bridge. If the runtime lacks the D3D12 OpenXR extension the launcher retries the D3D11 client. The default renderer uses Direct3D 11. To build only the base executable, configure CMake with `-DRIFT_DX12=OFF`.

On Tier 2 hardware the native renderer uses a symmetric fixed shading-rate image for the main opaque view. The middle stays at 1 × 1. The outer region uses 2 × 1 or 1 × 2 shading and the edges use 2 × 2. Weapons, particles, post-processing and HUD use normal rates. The image is display-centred and uses no gaze data. Use `--no-vrs` to disable it or `--vrs` for desktop comparisons.

## OpenXR timing

After the shared passes, the client locates both eyes and active aim spaces again for the original predicted display time. Invalid samples retain the earlier valid pose. The renderer updates the view, held meshes and interface without resampling buttons, replaying interactions or changing authoritative simulation state. This is a second CPU-side OpenXR pose sample before drawing. Use `--no-late` for a single sample.

[FrameBudget](include/rift/budget.hpp) filters GPU timestamps. It reserves 10 percent of the requested display interval, defaults to 100 Hz and steps the internal scale in sixteenths within 62.5–100 percent of the initial dimensions. Sustained overload reduces the scale sooner than spare time raises it. The output swapchains stay fixed. The final composite and HUD use the full output dimensions. The floor can still exceed the budget.

Balanced and Performance VR modes enable adaptation by default. `--native` and explicit `--scale=` values stay fixed unless `--adaptive` is supplied. `--fixed` disables adaptation. `--target-hz=90` sets another target. The runtime controls the actual display rate.

## Profiling

Run the harness with a game executable, for example from the Black Tide root in PowerShell.

```powershell
$test = @{ Executable = '.\Riftline.exe'; Stop = 28; Width = 800; Height = 880; Frames = 136; Profile = $true; Low = $true }
.\engine\harness\Test-OpenXR.ps1 @test
.\engine\harness\Test-OpenXR.ps1 @test -DX12
.\engine\harness\Test-OpenXR.ps1 @test -DX12 -Adaptive
```

Profiling fixes the simulation step at 1/90 second and writes delayed timestamp samples to `GpuTimes.csv` in each run directory. Compare the same stop and resolution after frame 44 to avoid capture readbacks and initial probe baking. A missing timestamp never stalls the D3D11 render loop. The D3D12 path reads the previous occupant of a retired frame slot. The OpenXR simulator checks submission and input. Measure headset transport, motion quality and compositor latency separately.
