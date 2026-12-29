# Riftline SDK 1.0

Riftline exposes a source SDK for x64 MSVC and C++20. Start with [the agent guide](Agent/AGENTS.md), [the public API manifest](Agent/API.json) and [the compiled example](examples/sdk_usage.cpp). No editor or network connection is needed for a build.

## Build and inspect

From a Windows checkout with Visual Studio Build Tools, CMake and Ninja installed, run

```powershell
.\build.cmd engine-check
.\rift.cmd sdk describe physics --json
.\rift.cmd sdk schedule --json
.\rift.cmd sdk list-cvars r.targetHz --json
.\rift.cmd sdk capabilities --json
.\rift.cmd sdk schema --json
.\rift.cmd sdk generate
```

The engine check runs platform tests and SDK tests, builds the public example and writes the console client at the repository root. A game checkout uses the compiled game for queries so its action map and settings are visible. Run the game build first after editing the engine. The PowerShell wrapper accepts working directories containing spaces. The native console entry point is `rift-sdk.exe`. A game can implement the same commands with `sdk::describe`. Use `--output=path.json` for direct calls to the Windows GUI executable.

## Link from a CMake project

```cmake
cmake_minimum_required(VERSION 3.22)
project(MyClient LANGUAGES CXX)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_subdirectory("${RIFTLINE_ROOT}/engine" rift EXCLUDE_FROM_ALL)
add_executable(client main.cpp)
target_link_libraries(client PRIVATE Riftline::SDK)
```

Use the same MSVC toolset and static CRT across this boundary. Include `<sdk/sdk.hpp>` or individual public headers in `include/rift/sdk`. The API is versioned at source level. Layout and DLL compatibility across releases are unspecified. Code that creates Riftline graphics devices, sessions or game-specific rendering passes currently also links `Riftline::Engine`. Those headers remain implementation details. The manifest revision is a content digest of the SDK headers and registry implementation. The game snapshot records its engine base commit and the hash of every bundled engine file.

## Timing and ownership

* Input belongs to one gameplay frame. Store controller bindings in permanent game-owned storage. Validate before OpenXR initialization. An immutable action map describes hand, control and whether a value is held or pressed. Read pressed actions at substep zero. Keep the sampled state for the frame.
* `Steps::divide(dt,120)` clamps the elapsed interval to 100 ms and subdivides it evenly. Ten milliseconds produces two 5 ms steps. Pause by passing the pause flag or skipping simulation. `Tick::seconds` measures gameplay time and `worldSeconds` includes the scale sampled at each step. Use `Cadence` for less frequent work.
* `simulation()` is the validated dependency graph that drives `simulate`. `prepare` advances game clocks. `physics` dispatches a world step. `bookkeeping` overlaps independent work. `join` must drain the physics group before controls, actors or effects touch the world. Dispatch with `rift::jobs().fork(group, fn)`. Use `Group::join` to propagate errors and drain siblings. Submit work from the owning thread. Nested work runs inline.
* Use `Schedule` for additional graphs. The constructor rejects duplicate names, unknown prerequisites and cycles. Execution order follows the dependency walk and declaration order for peers. A callback receives the original node index and metadata. The presentation schedule describes the native frame loop. OpenXR owns the timing and swapchain calls.
* Entities are value components. Workers may read immutable spans, write to disjoint indices and publish in source order after joining. `WorldServices` owns physics and navigation handles. Clear them after outstanding work joins. A handle copied into a job keeps the resource alive.
* Prepare shared rendering once, finish all game writes and keep the world alive through both views. The render thread can refresh `Poses` at the same predicted display time. It has no button fields. Both eyes consume the same published game state. Submit each eye with its own visibility mask and temporal history.
* `Asset<T>::replace` constructs a new immutable value before publication. The owning thread acquires snapshots and hands them to consumers. Do not race replacement against snapshot acquisition. `Watch` waits for two equal size and timestamp readings. The caller controls polling and the safe point.

## Settings and evidence

The [registry](src/sdk.cpp) generates [the CVar table](Agent/CVars.md), [a commented INI file](Agent/settings.example.ini) and [a schema](Agent/Schemas/settings.schema.json) for tools that represent the same typed values as JSON. Runtime input is UTF-8 INI with one unquoted key=value per line. Use true or false for booleans. Empty lines and lines starting with # or a semicolon are ignored. Duplicate keys in one file, invalid numbers and unknown names reject the layer. CLI aliases and `--set=key=value` follow argument order.

Defaults, game preset, user file, command line and live overrides apply in that order. Restart-only values are forbidden in the live file. Changing a startup value during reload rejects the transaction. Call `Settings::commit` at a frame boundary. The hot loop reads the typed options snapshot. Device-free queries show `probed=false`. Only a live report can confirm hardware support. Inspect requested, effective, source and reason before accepting a benchmark. A target of 100 Hz allocates 9 ms for adaptive rendering and leaves headset refresh unchanged.

`Trace` records inclusive CPU wall times in milliseconds. Simulation contains substep spans. The physics column measures dispatch on the owning thread and join includes any wait. CPU wall time includes runtime waits. Geometry can run once for a stereo pair or once per eye. GPU times come from delayed hardware queries, so the final frames can lack samples. Join CSVs on frame number. Use [the test recipes](Agent/Recipes/checks.md) for reproducible checks.
