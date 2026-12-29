# Changing the SDK and its game snapshot

Use this path for a new public setting, service or header. For game-specific rules, edit the client and run its replay. The [SDK](../../SDK.md) exposes a C++ source interface.

## Add a setting

Trace `audio.echo` through [Options](../../include/rift/sdk/settings.hpp), [the registry](../../src/sdk.cpp) and [the checks](../../tests/sdk_checks.cpp). Use the same path for a new option.

1. Give the typed option a default. Register its key, field, change policy, help, bounds and any aliases. Document the fallback for unsupported hardware.
2. Read effective values from a consistent snapshot. Mark a setting live only when every consumer can adopt it at a frame boundary. Startup-only changes in a live layer reject the transaction.
3. Test a valid override, invalid input and the fallback. Inspect a setting without starting a device.

```powershell
.\rift.cmd sdk list-cvars r.targetHz --json
.\rift.cmd sdk capabilities --json
```

A device-free query reports `runtime.probed=false`. Verify graphics fallbacks with the [stereo recipe](OpenXR.md).

## Add a module

Put reusable code under `engine/include/rift/sdk`. Export the header from [sdk.hpp](../../include/rift/sdk/sdk.hpp). Register a module with its header, owner, thread, summary and a working example in `modules()` in [sdk.cpp](../../src/sdk.cpp). Keep platform and vendor headers behind the adapter. Add a test that consumes the public surface.

## Rebuild and regenerate

Use the standalone engine root. The build hashes SDK headers and the registry implementation. Even a header-only edit can change the revision.

```powershell
.\build.cmd engine-check
if ($LASTEXITCODE) { throw 'Fix the engine checks before export' }
.\rift.cmd sdk generate
if ($LASTEXITCODE) { throw 'Export failed' }
.\engine\tools\Verify-SDK.ps1
git diff -- engine/Agent
```

The generator owns [API.json](../API.json), [CVars.md](../CVars.md), [the INI example](../settings.example.ini) and [the schema](../Schemas/settings.schema.json). The Markdown recipes are maintained separately. A stale binary exports its old registry.

## Keep a bundled client aligned

Black Tide includes the full `engine/` tree. Compare both working trees before copying changed files. Preserve unrelated edits in either tree. Include new tracked paths, harness files, brand assets and generated files. Use the same line-ending attributes in both repositories.

The game's `engine.lock.json` records the source repository, `baseCommit` from the standalone engine's HEAD, `sdkRevision` from the manifest, and `files` keyed by repository-relative paths. The file values are Git blob IDs. Enumerate the engine files with `git ls-files --cached --others --exclude-standard engine` and feed those paths to `git hash-object --stdin-paths` in the same order in each checkout. Compare the whole maps before updating the lock. A local preview can include uncommitted files on top of the base. For publication pin the pushed engine commit.

From Black Tide's root, substitute the actual engine path and run

```powershell
.\build.cmd engine-check
if ($LASTEXITCODE) { throw 'Bundled SDK build failed' }
.\build.cmd
if ($LASTEXITCODE) { throw 'Client build failed' }
.\rift.cmd test combat.single-press
.\engine\tools\Verify-SDK.ps1 -ReferenceEngine 'C:\src\Riftline-Engine'
.\rift.cmd test campaign
```

A source comparison checks the engine snapshot. The game replay checks its behavior. Include both results when reporting a migration.
