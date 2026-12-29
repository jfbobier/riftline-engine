# Riftline development

Start with [the SDK guide](engine/SDK.md) and [the change map](engine/Agent/AGENTS.md). Run `build.cmd engine-check` to exercise the compiled example, public API, physics and platform. Use `rift sdk generate` after changing public headers or registry definitions. Verify generated output with `engine\tools\Verify-SDK.ps1`. The [OpenXR harness](engine/harness/README.md) runs in an isolated client process.
