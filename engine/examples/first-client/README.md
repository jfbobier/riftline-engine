# Your first Riftline client

[main.cpp](main.cpp) is a small C++20 client that runs without a window, headset or audio device. It uses the public SDK to move a point and count trigger presses. The [CMake project](CMakeLists.txt) works both in this checkout and as a project of its own.

## Run from the checkout

In PowerShell at the repository root, run

```powershell
.\build.cmd engine-check
if ($LASTEXITCODE) { throw 'Build or tests failed' }
$build = if ($env:RIFT_BUILD) { $env:RIFT_BUILD } else { 'build' }
& (Join-Path $build 'standalone\examples\first-client\rift-first-client.exe')
```

Expected output

```json
{"ok":true,"pulses":2,"steps":8,"zMetres":-0.04}
```

A 10 ms frame splits into two 5 ms substeps at the 120 Hz step limit. Four active frames yield eight substeps. Half-speed world time and a speed of 2 m/s produce 4 cm along local −Z. The paused frame adds no motion. Press, hold, pause, release, press produces exactly two pulses.

## Start your own project

Copy this folder into a new, empty project directory. Run the commands below in an x64 Visual Studio developer shell with CMake and Ninja available. Substitute the actual checkout path for `C:\src\Riftline-Engine`.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DRIFTLINE_ROOT=C:\src\Riftline-Engine"
cmake --build build --target rift-first-client --parallel 4
.\build\rift-first-client.exe
```

The root you pass contains `engine\CMakeLists.txt`. Keep the same C++20 toolchain and static MSVC runtime. Link `Riftline::SDK` for public services. A client that creates native devices also links `Riftline::Engine` and supplies its platform loop, rendering, assets and OpenXR loader.

## Make one observable change

In your copy, change the world scale callback from `.5f` to `1.f`. The position becomes −0.08 m. The original assertion now fails, while the press and step counts stay the same. Update the expected distance to `.08f` and rebuild. This separates a change in movement from an input regression.

The next step is to supply real controller samples using the [input and simulation recipe](../../Agent/Recipes/FrameLoop.md) in the SDK checkout.
