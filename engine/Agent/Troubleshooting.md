# Troubleshooting a Riftline task

Run commands from the repository root in PowerShell. Check `$LASTEXITCODE` immediately after a native command. Retain a failing run's logs when comparing fixes.

| Symptom | First check | Recovery |
| --- | --- | --- |
| `cl.exe`, `rc.exe` or Ninja missing | Confirm the x64 C++ tools, Windows SDK and Visual Studio CMake tools | Run `build.cmd engine-check` from an x64 developer environment |
| CMake reports a different source path | Inspect `RIFT_BUILD` and the cached source directory | Select a fresh build folder specific to this checkout |
| Laptop runs out of compiler memory | Inspect parallel compiler count | Set `$env:RIFT_JOBS='2'` and rerun |
| No CLI actions, or the wrong actions | Run `rift.cmd --help` and check `game` | Build Black Tide and pass the correct contract from the game root |
| A path with spaces fails | Check the current directory and resolved path | Quote the entire `"--contract=..."` argument. The wrapper resolves file paths relative to the caller |
| Query shows an old revision | Compare the JSON query with [API.json](API.json) | Rebuild the selected executable. [Regenerate](Recipes/ChangeSDK.md) when the public surface changed |
| Snapshot mismatch | Check base commit, path set and the first named blob in both trees | Reconcile source and generated files before refreshing the lock |
| Setting has no effect | Check `changePolicy`, `requested`, `effective`, `source` and `reason` | Restart for startup-only settings. Check device capabilities in a real run |
| A press fires twice | Look for a missing `tick.index` in `Buttons::get` | Run the [first client](../examples/first-client/README.md) and the serial single-press check |
| Wrong stereo backend | Check `stereo.client` and `stereo.backend` | Use a built game for native D3D12 comparisons. Follow [stereo testing](Recipes/OpenXR.md) |
| SDK or game tests are silent | Check whether the run requested an output device | Use the device-free mixer checks or opt into [live audio](Recipes/OpenXR.md#live-audio) |

## Find the relevant output

- CLI queries print JSON. The wrapper creates per-run directories for game commands. Some queries return just the report body.
- Stereo runs return an `artifacts` path containing `result.json`, captures and logs. Game profile runs also include CPU and GPU timing files.
- CTest records `Testing/Temporary/LastTest.log` under the standalone build folder. The default is `build/standalone`.
- Standalone export verification writes a comparison under `agent-output`. Build outputs and screenshots belong outside source commits.

Return to the [agent task map](AGENTS.md) or [check matrix](Recipes/checks.md).
