# Riftline development

Read [the agent quickstart](engine/Agent/Start.md) for the shortest build and verification path. Use the [change map](engine/Agent/AGENTS.md) to find a task-specific recipe. The [SDK guide](engine/SDK.md) defines ownership and timing.

- Run commands at the repository root. Use `build.cmd engine-check` to exercise the first client, public SDK, physics and platform.
- Query `rift.cmd sdk describe <module> --json` before changing the interface. The [API manifest](engine/Agent/API.json) also works without a build.
- After changing public headers or registry definitions, rebuild, run `rift.cmd sdk generate` and check the export with `engine\tools\Verify-SDK.ps1`. Follow the [SDK change recipe](engine/Agent/Recipes/ChangeSDK.md) for the bundled game snapshot.
- The [OpenXR harness](engine/harness/README.md) runs a separate client process. Game-level tests need a built Black Tide checkout.
