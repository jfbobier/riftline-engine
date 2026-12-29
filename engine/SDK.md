# Riftline SDK 1.4

Riftline exposes a source SDK for x64 MSVC and C++20. Start with the [agent quickstart](Agent/Start.md), [runnable client](examples/first-client/README.md), [task map](Agent/AGENTS.md), [the public API manifest](Agent/API.json) and [the compiled example](examples/sdk_usage.cpp). No editor or network connection is needed for a build.

## Build and inspect

From a Windows checkout with Visual Studio Build Tools, CMake and Ninja installed, run

```powershell
.\build.cmd engine-check
.\rift.cmd sdk describe physics --json
.\rift.cmd sdk schedule --json
.\rift.cmd sdk list-cvars r.targetHz --json
.\rift.cmd sdk capabilities --json
.\rift.cmd sdk schema --json
```

For public API changes, [rebuild and generate](Agent/Recipes/ChangeSDK.md) the checked-in manifest with `rift.cmd sdk generate`.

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

## Squad coordination and zero gravity

`sdk/tactics.hpp` exposes a per-team Contact. Feed sightings, approximate sounds and elapsed world time. When gathering team snapshots, keep stable member order. Call coordinate before dispatching individual jobs. Apply the resulting orders against the game's navigation and cover queries. Cover::consider ranks hidden positions with a preference for a nearby firing lane. obstructs tests whether an ally lies along a shot. Never write contact memory from a worker.

`sdk/flight.hpp` integrates velocity in metres per second. Pass tracking-space hand positions, world-oriented thrust vectors and held input to Body::step once per simulation substep. The first callback tests a hand against gameplay geometry. The second accepts or rejects a proposed displacement from the beginning of this step. Apply the returned displacement once to the tracking origin. Acquiring a grip arrests motion and moving that hand pulls the body in the opposite direction. Losing tracking releases that grip. A boost uses a rising edge and a cooldown. Pause simulation when the headset is unfocused. Use stop before teleporting.

The OpenXR adapter reserves the left menu button for pause when the action map assigns right B. It otherwise uses B as before. The harness accepts `-Contract path.rift` for a game that supports contracts.

Behaviour::update selects disabled, visible engagement, investigation, patrol or idle in descending priority. The windup event is latched until a shot or interruption. An interrupted shot must signal again before firing. Patrol priorities and animation cues were inspired by [Furkan Baytak's UE5.4 EnemyAI project](https://github.com/FurkanBaytak/Unreal-Engine-5.4-EnemyAI-System). Riftline implements them independently in C++.

## Background activity

[Ambient motion and reactions](include/rift/sdk/ambient.hpp) are independent of the combat entity list. Inspect the module with `rift sdk describe ambient --json`. Set `world.activity=false` or pass `--no-activity` for a comparison in Black Tide.

- Give each `Lane` an origin, end, midpoint offset, travel time, repeat period and fractional phase. Sample once per world time for both eyes. Endpoints should be out of view for opaque objects. `weight` fades emissive effects and is zero between passes.
- Use `phase` and `window` for coordinated shifts or work loops. They take world time in seconds and do not advance a random stream. `conditions` gives gust velocity and rain intensity. Write the horizontal wind and intensity to `Lighting` before dispatching weather.
- For a civilian or worker, call `perceives` with a unit gaze direction and a visibility callback. Call `Witness::notice` for a perceived danger or sound. It returns true once per interruption. Repeated evidence extends cover time. Pass the scaled simulation delta, escape distance and speeds to `step`. Use `travel` along a game-authored route and `fear` for pose blending. The game decides which signals count, how to navigate and when to emit audio.
- Keep witness updates on the simulation thread. Render workers sample the same immutable state. Reset witnesses on level replacement. Check `tests/sdk_checks.cpp` for pause, repeated alerts, return, obstruction and analytic motion cases.

## Spatial audio

Run `rift sdk describe audio --json`. The [acoustics module](include/rift/sdk/acoustics.hpp) works without a device. [Stream](include/rift/acoustic_stream.hpp) is its XAudio2 adapter. Use the [SDK checks](tests/sdk_checks.cpp) as a small runnable example.

1. Decode immutable mono, signed 16-bit PCM at 44.1 kHz. Construct one heap-owned `acoustics::Mixer` or `rift::audio::Stream` per listener. An empty filter span selects equal-power stereo. A headphone bank has 48 stereo responses of 192 taps each, in three elevation rings at −0.64, 0 and +0.64 radians. Each ring starts at front and turns right in 16 steps.
2. On the simulation thread create a fresh `acoustics::Scene` per frame. Set its head to the world-space OpenXR centre pose in metres, with −Z forward. Supply listener and source velocities in metres per second. Use a new epoch on teleport or level reset. Pause freezes voices and delay lines.
3. Call `probe` with a nearest-hit callback returning distance in metres. Cache the room across frames. Six rays estimate first reflections and late decay. Set `Medium::Metal` for a resonant enclosure or `Medium::Vacuum` for dry output. Use a separate visibility query for each source's obstruction from 0 to 1. Geometry stays on the simulation thread.
4. Submit each transient once with `play`. For moving sounds pass a nonzero key and call `follow` each snapshot. A matching loop retains its playhead, another clip with that key replaces it, and removing the anchor fades it out. A snapshot supports 16 anchors and 32 start events. The 16-voice mixer steals lower priority voices first.
5. For live audio call `Stream::submit` after simulation. The worker queues up to three 10 ms stereo blocks. For offline audio call `Mixer::update` then `render` with interleaved stereo output. Keep clips and impulse data alive through stream destruction. Use one writer per mixer. Only the stream's submit method crosses threads.

The model uses head-relative filtering, a bounded radial Doppler shift, distance and obstruction filtering, six first reflections and a four-line feedback delay network. Reflections approximate the listener's surroundings. Individual reflected paths through multiple rooms and personalized ear measurements are outside this model.
