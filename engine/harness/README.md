# Riftline OpenXR harness

A local Windows x64 test rig. The engine package contains the runner, a headset-free stereo probe, a build of [OpenXR Simulator](https://github.com/elliotttate/OpenXR-Simulator/tree/692a66de570189b29c684f48c6ef306a07d5764f), the Windows OpenXR loader and the Khronos core validation layer. It runs offline. Use a Windows desktop session with a Direct3D-capable GPU. You can leave the headset disconnected.

## Quick start

From the extracted package root in PowerShell

```powershell
.\engine\harness\Verify.ps1
```

The runner tests D3D11 and D3D12 separately. The two-eye probe uses Riftline's production OpenXR and graphics code. Each eye shows a distinct band, a head-relative crosshair and a box fixed in world space. Each run submits 32 stereo frames and checks the 64 mm eye separation, tracked aim, trigger and a subsequent head turn. It compares both eyes and the before and after frames. It rejects missing captures, validation warnings or errors, missing D3D12 when requested, and abnormal process exits.

In the full Black Tide package, add `-Game` for the campaign scenarios. Add `-FourK` for 3840 × 2160 per-eye buffers. Example commands

```powershell
.\engine\harness\Verify.ps1 -Game -FourK -OutputDirectory .\checks
.\engine\harness\Test-OpenXR.ps1 -DX12 -Width 1280 -Height 1400
.\engine\harness\Test-OpenXR.ps1 -Executable .\Riftline.exe -Stop 28 -ExerciseActions
.\engine\harness\Test-OpenXR.ps1 -Executable .\Riftline.exe -Stop 27 -ExpectStickMotion -StairTest
.\engine\harness\Test-OpenXR.ps1 -Executable .\Riftline.exe -Stop 28 -Deck skybridge
```

Every run has its own directory inside `xr-capture` by default. Read `result.json`, `Riftline.log`, `validation.txt` and the four BMPs. The JSON success file is only written after the checks pass. A failure throws and leaves diagnostics for inspection. The simulator receives the headset profile and initial trigger via its settings and command files. After frame 5, the runner publishes the new head pose through an atomic rename.

The runner sets `XR_RUNTIME_JSON`, `XR_API_LAYER_PATH`, `XR_ENABLE_API_LAYERS`, `SIMXR_AUTOMATION_ONLY`, `SIMXR_DATA_DIR` and `RIFT_SIM_SCENARIO` on the child process only. It never registers an OpenXR runtime or changes the headset configuration. To use your own manifest pass `-Manifest`. To use a different layer installation pass `-ValidationLayerDirectory`. These checks exercise application behavior and submission. They cannot certify headset comfort, controller alignment, stream latency or sustainable refresh rate.

## Profiling a game

The standalone probe uses D3D11 and D3D11On12. For native D3D12, supply a current Black Tide executable with its sibling `Riftline12.dll` and use `-DX12`. The runner records the actual backend in `result.json`. Add `-Bridge` to test D3D11On12 explicitly.

Use `-Profile -Frames 136` for GPU timestamps with a fixed simulation step. Use `-Adaptive` on longer runs to exercise dynamic resolution. Run separate comparisons with `-NoVRS`, `-NoCulling`, `-Serial` or `-DualPass`. The [performance guide](../PERFORMANCE.md) gives repeatable examples. Keep simulation and validation settings consistent when comparing runs.

## Rebuilding and adapting

Run `build.cmd xr-harness` from the package root using x64 MSVC, the Windows SDK and the Visual Studio C++ CMake tools with Ninja. CMake extracts [the runtime source](simulator-src.zip) in the build directory and produces the simulator and probe in `engine/harness/bin`. The loader and validation layer are the Khronos SDK binaries. [probe.cpp](probe.cpp) is a minimal native client for another engine project. The test runner expects the Riftline test command line, log and BMP conventions. For a different OpenXR application, adapt these checks to that client's output or use the simulator manifest directly in the client's process environment.

The runtime is the Windows source subset of OpenXR Simulator 1.7.1 revision `692a66de570189b29c684f48c6ef306a07d5764f` used from the flat2vrharness checkout. We added D3D11 and D3D12 preview cleanup and two test-only input sequences in `src/runtime.cpp`. The default tracking scenario accepts file commands. The stairs scenario holds the left stick forward and applies a single right snap turn through the client's turn latch. The abilities scenario drives grip, stick click and vertical stick actions at prescribed frames. All three share one DLL. [Simulator license](Simulator-LICENSE) · [Khronos license](validation/LICENSE) · [Software notices](../../THIRD-PARTY.md).

## Live audio

For a client that supports `--test-audio`, add `-Audio` to enable its real sound device during the simulation. This can play sound through the default Windows output. The default test stays silent. Black Tide checks that the worker mixed non-silent audio blocks. For the populated market, run

```powershell
.\engine\harness\Test-OpenXR.ps1 -Executable .\Riftline.exe -DX12 -Low -Stop 27 -Frames 96 -Audio
```
