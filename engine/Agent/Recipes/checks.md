# Checks by task

[Agent task map](../AGENTS.md) · [First client](../../examples/first-client/README.md) · [Stereo checks](OpenXR.md) · [SDK changes](ChangeSDK.md)

Run from the engine root to rebuild and inspect the public API.

```powershell
.\build.cmd engine-check
.\engine\tools\Verify-SDK.ps1
.\rift.cmd sdk describe input --json
.\rift.cmd sdk list-cvars --json
.\rift.cmd sdk schedule --json
.\rift.cmd test openxr
```

Run the following from a compiled Black Tide checkout.

```powershell
.\rift.cmd test combat.single-press
.\rift.cmd test combat.single-press --serial
.\rift.cmd test campaign
.\rift.cmd level validate games\black-tide\contracts\black-relay.rift --playtest
.\rift.cmd test lighting --low --dx12
.\rift.cmd test openxr --mission=28 --actions --dx12 --low
.\rift.cmd capture --mission=28 --stereo --dual-pass --no-late --low
.\rift.cmd profile --mission=28 --frames=500 --low --dx12
.\rift.cmd tune --mission=28 --frames=136 --low
```

The combat test runs actual game code without rendering. Expect one recovery edge and one shot in two substeps at the default rate. Stereo checks run separately through the included OpenXR simulator. A mission argument here is the one-based campaign stop, equivalent to --stop. Set --width and --height per eye. The wrapper defaults to 800 by 880 per eye. Use 32 to 600 frames.

The wrapper creates a separate agent-output directory for client runs. Inspect report.json for queries, levels.json for topology, result.json for stereo and Capabilities.json for the effective runtime settings. A nonzero exit code means the operation failed. A passing fallback run cannot establish native DLSS performance. Check stereo.dlssQuality before reporting inference.

Tuning measures fixed-resolution D3D12 with and without peripheral shading. The generated recommendation.ini enables VRS only when the median improves by over 3% and the p95 cost rises by at most 3%. Inspect the captures for quality and repeat on the target GPU. A tuning run leaves user settings untouched.
