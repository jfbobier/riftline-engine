# World systems

Start from the repository root. Pick one service and read its published header and example. A useful first change connects one existing trigger to one visible or audible outcome.

```powershell
$api = Get-Content -Raw .\engine\Agent\API.json | ConvertFrom-Json
$api.modules | Where-Object { $_.name -in 'physics','navigation','animation','tactics','ambient','audio' } |
    Format-Table name, owner, thread, header, example
```

## Moving a prop

The [physics interface](../../include/rift/sdk/physics.hpp) uses the `kinetics` namespace. Construct the collision volumes once from the same geometry that drives gameplay. Supply dimensions in metres and mass in kilograms.

```cpp
std::vector<kinetics::Solid> solids{
    {{0,-.10f,0}, {8,.20f,8}, true}
};
auto world = kinetics::makeWorld(solids, false);
int box = world->prop({0,1,-2}, {.4f,.4f,.4f}, 3.f);
world->kick(box, {0,1,-2}, {1,0,0});
world->step(1.f/120.f);
kinetics::PropPose pose{};
bool present = world->pose(box, pose);
```

Here the step is synchronous. When dispatching a step through `rift::jobs().fork`, give it the world handle and elapsed time by value. Join before reading poses, applying impulses, retiring props or clearing the world. Rebuild handles after a level change. Cover a free fall, a collision and retirement in a test. See [the platform test](../../tests/smoke.cpp).

## Moving an actor

| Decision | Interface | Evidence |
| --- | --- | --- |
| Can the actor reach a point? | `kinetics::buildRoutes`, `Routes::path` | A route reaches the destination without crossing a wall |
| How should nearby actors pass? | `kinetics::avoid` | Walkers have preferred velocities and use their separate results |
| Who should take cover? | [Squad tactics](../../include/rift/sdk/tactics.hpp) | With the same snapshot, serial and parallel decisions agree |
| Which pose is visible? | `kinetics::compress` and `evaluate` | Frame-major animation keys have the expected bone count and loop state |
| Is the NPC a bystander? | [Ambient activity](../../include/rift/sdk/ambient.hpp) | The witness can flee and return without joining the target roster |

Read a stable actor snapshot. Let each worker write a separate result. Join and publish in a consistent order before either eye reads the state. For level generation and replay with a working client, see the [Black Tide contract guide](https://github.com/jfbobier/riftline-black-tide/tree/main/games/black-tide).

## Moving sound sources

Read [acoustics](../../include/rift/sdk/acoustics.hpp) and [the mixer contract](../../SDK.md#spatial-audio). A moving loop needs an immutable mono clip, a stable key and an updated anchor. Here `head` is a world-space frame, `position` and `velocity` are world-space vectors and `pcm` outlives the mixer.

```cpp
namespace ac = rift::sdk::acoustics;
ac::Scene scene;
scene.head = head;
scene.follow(7, {position, velocity, 1.f, 0.f});
scene.play({pcm, {}, .3f, 1.f, 7, 1, true});
```

Submit the latest scene on each game frame. Reusing key 7 preserves the loop cursor. Dropping its anchor fades it out. Increment the epoch for discontinuous changes of scene. Keep collision queries on the simulation thread. Give the worker stable PCM, filter storage and a scene snapshot.

Start with the device-free checks in [sdk_checks.cpp](../../tests/sdk_checks.cpp). Compare left and right energy before and after a pass. Test an unobstructed and a blocked path. For a game using the Windows stream, try the [live OpenXR check](OpenXR.md#live-audio).
