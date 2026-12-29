# Stereo testing without a headset

The [harness](../../harness/README.md) runs the simulator in a child process. It needs a Windows GPU and the checked-in loader, simulator and validation layer. The script does not switch the user's default OpenXR runtime.

## Establish the baseline

Run from the checkout root in PowerShell.

```powershell
$run = .\rift.cmd test openxr --low --dx12 | ConvertFrom-Json
if ($LASTEXITCODE -or !$run.ok -or !$run.stereo.passed) { throw 'Stereo check failed' }
$run.stereo | Format-List client, backend, width, height, stereoFrames, validation
Get-ChildItem -LiteralPath $run.artifacts
```

The standalone checkout runs `xr-probe.exe`. Black Tide uses `Riftline.exe` when built. In the standalone probe the DX12 request can report `D3D11On12`. In the game it can report native `D3D12`. Read the reported backend. The default run requests 32 stereo frames at 800 × 880 per eye. Check the paired captures, validation output and `result.json`.

## Isolate a regression in Black Tide

From the built game root, start with a fixed scene, resolution and preset. Change one variable per comparison.

```powershell
.\rift.cmd test openxr --mission=28 --actions --dx12 --low
.\rift.cmd capture --mission=28 --dx12 --low
.\rift.cmd capture --mission=28 --dx12 --low --dual-pass
.\rift.cmd test lighting --dx12 --low
```

- A button fires twice. Check sampled edges and substep indices in the [input recipe](FrameLoop.md).
- Only one eye is wrong. Compare the two submission paths, view matrices, visibility masks, history buffers and slice indices. Both eyes should see the same simulation snapshot. Parallax is expected.
- The scene moves during a head turn. Repeat with `--no-late`. Use the same predicted display time for pose updates. Late poses must never resubmit gameplay events.

## Live audio

From a built Black Tide checkout, use the harness directly to enable a real sound device. This plays through the selected Windows output.

```powershell
.\engine\harness\Test-OpenXR.ps1 -Executable .\Riftline.exe -DX12 -Low -Stop 27 -Frames 96 -Audio
```

Look for nonzero audible blocks in `Riftline.log`. This establishes that the application mixed audio while submitting stereo frames. Localization on physical headphones requires a listening test.

## Measure a change

```powershell
$run = .\rift.cmd profile --mission=28 --frames=136 --dx12 --low | ConvertFrom-Json
$run | Select-Object runtime, fallback, gpuMs, cpuSimulationMs, artifacts
```

Inspect `Capabilities.json` and any requested/effective differences. Compare warm runs on the same adapter, driver, per-eye resolution and client. Join CPU and GPU samples by frame number. GPU timings arrive late, so sample counts can differ. Report median, p95 and sample count. A simulator result alone cannot establish physical headset refresh or transport latency. See [performance](../../PERFORMANCE.md).
