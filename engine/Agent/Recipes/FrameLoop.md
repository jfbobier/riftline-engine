# Input and simulation

Start with the [first client](../../examples/first-client/main.cpp), [input types](../../include/rift/sdk/input.hpp) and [runtime](../../include/rift/sdk/runtime.hpp). Inspect the compiled schedule before introducing a new dependency.

```powershell
$graph = .\rift.cmd sdk schedule --json | ConvertFrom-Json
$graph.frame | Format-Table name, owner, clock, after
$graph.substeps | Format-Table name, owner, clock, after
```

## Add an action

1. Give the game permanent storage for an `Action` array and its names. `ActionMap` borrows a span. Validate it before creating the session. Use up to 32 distinct names of 1–63 lowercase ASCII letters, digits, underscores or hyphens. Check the reserved names in the header.
2. Choose a hand, control and edge. A one-shot ability uses `Edge::pressed`. A continuous grip uses `Edge::held`. Inspect `Profile::path` for every supported controller. An empty path means the profile lacks that binding.
3. Sample one `ControllerFrame` per game frame. Call `buttons.sample(id, down, changed)` with the runtime's change flag. Pass `tick.index` into every substep read. Omitting it defaults to zero, which can fire a pressed action twice.
4. Write gameplay state once in `Phase::controls`. Supply refreshed `Poses` for display if needed. Late pose data carries no new button edges.

## Choose the clock and owner

| Work | Placement | Reason |
| --- | --- | --- |
| Advance timers | `prepare` | Use `seconds` for unscaled input and `worldSeconds` for slow motion |
| Dispatch physics | `physics` | Capture handles and read-only inputs by value |
| Independent counters | `bookkeeping` | The world step may still be running |
| Read results | After `join` | Join propagates worker errors before world queries |
| Apply actions, actors, effects | `controls`, `actors`, `effects` | Both eyes see the same resulting state |

`Steps::divide` caps a long interval at 100 ms. Passing zero elapsed time still yields one zero-duration step. Use the pause argument to get zero substeps. A `Cadence` lets expensive decisions run less frequently than locomotion.

## Verify the change

Rebuild `engine-check` and test down, held, release, a second press and pause. In Black Tide, inspect the actual bindings and compare serial and parallel runs.

```powershell
.\rift.cmd sdk describe input --contract=games/black-tide/contracts/tidal-lock.rift --json
.\rift.cmd test combat.single-press
.\rift.cmd test combat.single-press --serial
```

The Zero-G contract has its own input map. For a profile change, also run the [stereo test](OpenXR.md) with tracked controllers.
