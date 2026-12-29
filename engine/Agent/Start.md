# Start here as a coding agent

Riftline is a source SDK for native Windows x64 games. Its command line exposes the runtime contract to tools. Use the smallest path below for the requested change.

## 1. Identify the checkout

From the repository root in PowerShell, run

```powershell
$manifest = Get-Content -Raw .\engine\Agent\API.json | ConvertFrom-Json
$manifest | Select-Object sdk, revision, platform, target
$manifest.modules | Select-Object name, header, owner, thread
Test-Path .\games\black-tide\CMakeLists.txt
.\rift.cmd --help
```

The file check identifies game **source**. The wrapper's `game` field reports whether it found a built `Riftline.exe`. In an unbuilt game checkout these answers differ. The checked-in manifest describes the generic SDK. Query the compiled game to see its own actions.

## 2. Get a working baseline

Use Visual Studio C++ Build Tools with the Windows SDK, CMake 3.22 or newer and Ninja. The build script finds the x64 toolchain. Vendored native dependencies build locally. Python, an editor, a GPU and a headset are unnecessary for the first client.

```powershell
.\build.cmd engine-check
if ($LASTEXITCODE) { throw 'Engine checks failed' }
.\engine\tools\Verify-SDK.ps1
.\rift.cmd sdk describe input --json
```

Expect three passing CTest cases named `first-client`, `sdk` and `platform`. Run [the first client](../examples/first-client/README.md) to see an input edge survive two simulation substeps. To reduce compiler memory use, set `$env:RIFT_JOBS = '2'` before building. The default build directory is `build`. Use separate `RIFT_BUILD` paths for different checkouts.

In Black Tide, build the game after building the engine, then run

```powershell
.\build.cmd
if ($LASTEXITCODE) { throw 'Game build failed' }
.\rift.cmd test combat.single-press
.\rift.cmd sdk describe input --json
```

Expect one press and one shot at the default step rate. The [command runner](../tools/rift.ps1) routes queries to the game when present. An old game binary can report an old SDK revision.

## 3. Trace one feature

For a request involving a moving sound, ask the runtime where that API lives.

```powershell
$api = .\rift.cmd sdk describe audio --json | ConvertFrom-Json
if ($LASTEXITCODE -or !$api.modules) { throw 'Audio module unavailable' }
$module = $api.modules | Where-Object name -eq 'audio'
$module | Format-List name, summary, owner, thread, header, example
Get-Content (Join-Path 'engine\include\rift' $module.header) -TotalCount 24
Select-String -Path (Join-Path 'engine' $module.example) -Pattern 'acoustics'
```

Use the same lookup with `input`, `gameplay`, `physics`, `navigation`, `animation`, `tactics`, `ambient`, `flight`, `dynamics`, `world`, `jobs`, `rendering`, `xr` or `diagnostics`. Pick the implementation and checks from the [task map](AGENTS.md).

## 4. Close the loop

- Prove the behavior with a small repeatable test. Check an edge case such as a paused frame, a held trigger, an occluded sound or a missing device.
- For public API changes, follow [regeneration and snapshot verification](Recipes/ChangeSDK.md). For graphics changes, use the [OpenXR recipe](Recipes/OpenXR.md).
- Report the SDK revision, files changed, commands and outcomes. Include the output directory for captures and the runtime, resolution and adapter for timing claims. Distinguish simulated runs from headset tests.

See [troubleshooting](Troubleshooting.md) if the first check fails.
