# Working on Riftline

Use the repository root for commands. Start with `rift sdk describe <module> --json`. The [manifest](API.json) includes the SDK revision, public headers, thread ownership, examples, actions and graph. The [SDK guide](../SDK.md) covers linking and lifetime rules.

| Change | Source | Verify |
| --- | --- | --- |
| Controller control or interaction profile | include/rift/sdk/input.hpp and include/rift/vr.hpp | engine-check, test openxr |
| Simulation order or time scale | include/rift/sdk/runtime.hpp | engine-check, sdk schedule, campaign |
| Settings or availability | include/rift/sdk/settings.hpp and src/sdk.cpp | engine-check, sdk generate, Verify-SDK.ps1 |
| Physics, navigation or animation | include/rift/sdk/physics.hpp and src | engine-check and the game replay |
| Rendering | include/rift and the game's rendering adapter | test lighting, capture, profile |

Keep game actions, rules, weapons and environments in the game. Keep third-party headers outside the public interface. Follow [the checks](Recipes/checks.md). Generated files should agree with a clean export. Source changes to the engine must be mirrored in the bundled engine before updating its lock.
