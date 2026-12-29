# DLSS Super Resolution in Riftline

Black Tide can use NVIDIA DLSS Quality with native Direct3D 12. The integration is experimental. It requests Super Resolution only. It does not generate frames, alter the OpenXR runtime, use gaze data or change the headset refresh rate.

## Playing

Extract the Windows package and run **Play OpenXR - DLSS Quality.cmd**. On first use the launcher offers to install the optional NVIDIA runtime. Review the [NVIDIA RTX SDK license](https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt) before installing. The installer fetches the [Streamline 2.14.16 release](https://github.com/NVIDIA-RTX/Streamline/releases/tag/v2.14.16), verifies the ZIP against the pinned SHA-256 and extracts the four production x64 DLLs and DLSS license. The SDK ZIP is about 276 MB. Declining installation starts the existing adaptive DX12 path.

You can also supply a previously downloaded official ZIP. From the game directory in PowerShell run

```powershell
.\Install-DLSS.ps1 -Archive 'C:\Downloads\streamline-sdk-v2.14.16.zip'
.\Riftline.exe --vr --native --dx12 --dlss-quality
```

For desktop use `--desktop --dx12 --dlss-quality`. The regular launchers leave Streamline unloaded. Removing the optional `NVIDIA\Streamline` directory returns the installation to its original state. Keep the DLLs in this directory. The loader verifies their individual hashes and rejects additional DLLs.

Check `Riftline.log` for a line beginning with `DLSS Quality`. It gives the recommended render dimensions, actual output dimensions and number of views. A normal shutdown logs the evaluation count. In VR there should be two evaluations per rendered frame. If the driver, GPU or runtime is unavailable, the game logs the failure and keeps rendering with its existing DX12 pipeline. The existing OpenXR fallback to D3D11 also remains available.

## Renderer integration

[The optional Streamline adapter](include/rift/dlss.hpp) initializes before DXGI and selects the adapter supplied by the OpenXR runtime. The client provides its own project GUID and engine version. Each eye gets a separate viewport with independent history and the same frame token. Only the desktop or spectator swapchain uses the Streamline presentation proxy. In stereo, presentation waits until after both evaluations. OpenXR continues to own the headset swapchains.

The engine asks the SDK for the Quality input size. Output dimensions stay fixed. Adaptive scaling and variable-rate shading are disabled during reconstruction. The projection uses a shared 32-sample jitter sequence, with independent asymmetric eye frusta. [TemporalFrame](include/rift/temporal.hpp) supplies unjittered projection and reprojection matrices. Resizing, switching sections, transitions and sudden changes of pose reset history.

The game supplies linear HDR color with ambient occlusion, standard device depth and unjittered current-to-previous motion vectors in UV units. A depth-based camera pass covers static surfaces. A second pass compares previous and current bone transforms for skinned characters and weapons. Procedural effects and rigid debris use camera motion only. Watch for ghosting around those objects, weapon changes and disocclusions. Bloom, tone mapping and the HUD are composited after reconstruction. The spatial anti-aliasing pass is skipped for reconstructed frames.

## Verification

From the Black Tide folder, exercise either the input diagnostics or the full NVIDIA path.

```powershell
$test = @{ Executable = '.\Riftline.exe'; Stop = 28; Width = 800; Height = 880; Low = $true }
.\engine\harness\Test-OpenXR.ps1 @test -TemporalInputs -ExerciseActions
.\engine\harness\Test-OpenXR.ps1 @test -TemporalInputs -DualPass
.\engine\harness\Test-OpenXR.ps1 @test -DLSSQuality
```

The first two commands use a diagnostic render size, sample GPU inputs from each eye and display a spatial preview without NVIDIA inference. The last command reports `dlssQuality` in `result.json`. A false value means the run only tested fallback. A successful run on a non-RTX adapter gives no evidence of DLSS image quality or performance. On RTX hardware compare the same headset scene, render preset and output dimensions with and without `--dlss-quality`. Inspect fast head turns, near weapons, neon edges and particles.

## Source and licenses

The engine includes [Streamline public headers](vendor/streamline) from commit [625db07](https://github.com/NVIDIA-RTX/Streamline/tree/625db07d4bca5abc67d781c42af7e7fb0761f1b6/include) under the [MIT license](vendor/streamline/LICENSE.txt). The NVIDIA runtime and models remain separate under NVIDIA's terms. The source and preview ZIPs omit those binaries. The integration follows the [DLSS guide](https://github.com/NVIDIA-RTX/Streamline/blob/v2.14.16/docs/ProgrammingGuideDLSS.md) and [manual hooking guide](https://github.com/NVIDIA-RTX/Streamline/blob/v2.14.16/docs/ProgrammingGuideManualHooking.md).
