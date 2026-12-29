# Working on Riftline

Start at the [agent quickstart](Start.md) or go directly to a row below. Commands run from the checkout root. Inspect one module with `rift.cmd sdk describe <module> --json`. [API.json](API.json) lists the header, thread, example, actions, settings and revision. The [SDK guide](../SDK.md) defines lifetime rules.

| Goal | Open first | Check |
| --- | --- | --- |
| Bootstrap a new C++20 client | [First client](../examples/first-client/README.md) | `build.cmd engine-check` |
| Bind input or change timing | [Input and simulation](Recipes/FrameLoop.md) | Press, hold, pause and release |
| Add physics, navigation, AI or animation | [World systems](Recipes/World.md) | SDK tests, serial comparison, game replay |
| Add voices, motion or reflections | [World audio](Recipes/World.md#moving-sound-sources) | Mixer tests and optional live XR capture |
| Change graphics, views or controllers | [Stereo testing](Recipes/OpenXR.md) | Compare both eyes and inspect runtime settings |
| Add a setting or module, update the game snapshot | [Changing the SDK](Recipes/ChangeSDK.md) | Regenerate and verify the export and lock |
| Diagnose a failure | [Troubleshooting](Troubleshooting.md) | Repeat the smallest failing command |
| Select a broader verification pass | [Test matrix](Recipes/checks.md) | Report commands, artifacts and hardware limits |

Keep bindings, missions, weapon rules and assets in the client. Keep third-party headers outside the public interface. Mirror engine changes into a bundled checkout before updating its lock.
