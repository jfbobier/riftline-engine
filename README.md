# Riftline Engine · Windows x64

See [the engine guide](engine/README.md) and [dependency notices](THIRD-PARTY.md).
The [OpenXR harness](engine/harness/README.md) comes ready to run. From this directory use PowerShell to run `.\engine\harness\Verify.ps1`. It writes checks and stereo images under `xr-capture`. Rebuild with `build.cmd xr-harness`.

For the library alone run `build.cmd engine-check` for the standalone engine test, using Visual Studio Build Tools, a Windows SDK and the C++ CMake tools. The Khronos loader is included for clients that call OpenXR. The game is distributed separately.
