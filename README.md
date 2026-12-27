# Satisfactory Logic

**English** · [Español](README.es.md)

A mod for [Satisfactory](https://www.satisfactorygame.com/) that lets your factory make its own decisions. Place a
sensor, a few logic pieces and a control, join them with cables, and choose everything in a window. You do not need to
know any commands, and the windows are in **English and Spanish**.

**[Download](https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod/releases/latest)** ·
**[Player guide](https://pablohurtadogonzalo86.github.io/satisfactory-logic-mod/guia/guide-en.html)** ·
**[ficsit.app page](https://ficsit.app/mod/SatisfactoryLogic)** ·
**[Report a problem](https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod/issues)**

## What you can build

- Send spare coal to storage while every generator holds 80 or more, and bring it back when one drops below 60.
- Start your backup power when the batteries are low.
- Stop a machine when a container has enough items.
- Turn on a light when a train docks, or when night falls.
- Lock a door from far away, or show the reading of a sensor on a sign.

## How it works

1. A **Sensor** reads something: the items in a container or machine, a fluid level, a battery, a docked train, the time
   of day and more. It then says ON or OFF.
2. **Gates and timers** combine those signals: AND, OR, NOT, XOR, NAND, NOR, Latch, Toggle, Delay, Clock and Pulse.
3. A **Control** acts on a machine: a light, a power switch, a smart splitter, a valve, a sign, a door and more.

You join the pieces with **Logic Cable** in two clicks. A **Lever** gives you a switch to use by hand, and the **Logic
Terminal** lists every piece and its state. You can name pieces and machines, read up to 16 machines with one sensor, and
set separate ON and OFF limits.

Everything is unlocked in **HUB Tier 0**. Each of the eleven milestones costs 10 Iron Ore, each logic piece 2, a cable 1
and the Terminal 5. The milestones also unlock many vanilla buildings early, at a very low cost.

## Installation

| Where | Version | How |
| --- | --- | --- |
| [GitHub releases](https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod/releases/latest) | The latest | By hand, see below |
| [ficsit.app](https://ficsit.app/mod/SatisfactoryLogic) and Mod Manager | 1.0.0 | Search for "Satisfactory Logic" in the Mod Manager |

**Version 1.0.0 has no hand-placed cables, names or timers.** ficsit.app has paused uploads since 21 December 2026, so newer
versions are only on GitHub for now.

To install a GitHub release:

1. Install **SML** 3.12.1 or later and **ContentLib** 1.10.0 or later with the Satisfactory Mod Manager.
2. Close the game. Download the file that ends in `-Windows.zip`.
3. Extract it into `FactoryGame/Mods/SatisfactoryLogic`, inside the game folder. `SatisfactoryLogic.uplugin` must be
   directly in that folder.
4. On a dedicated Linux server, do the same with `SatisfactoryLogic-LinuxServer.zip`. There is no build for dedicated
   Windows servers yet.

In multiplayer, the server and every player need **the same version** of the mod. Make a copy of your save first.

## Status

The mod works and is in active development. Pieces, cables, windows, names, sensors with several machines and ON/OFF
limits have been used in a real game. The timers, "Try it" and "Find" have only passed automatic tests on a dedicated
server, so please [tell us](https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod/issues) if something goes
wrong. You can write in English or Spanish.

## For developers

The logic runs on the server in fixed steps of 0.1 s. Signals carry a value from 0 to 15, like Redstone, and the same
circuit always gives the same result. The simulator core is plain C++20 without Unreal, so it can be tested on its own.

| Folder | Contents |
| --- | --- |
| [`core/`](core) | The simulator core and its tests |
| [`mod/SatisfactoryLogic/`](mod/SatisfactoryLogic) | The Unreal plugin: buildings, cables, windows and commands |
| [`packs/CircuitryIronOre/`](packs/CircuitryIronOre) | A separate mod, [Circuitry: Iron Ore Recipes](https://ficsit.app/mod/CircuitryIronOre) |
| [`docs/`](docs) | The [documentation site](https://pablohurtadogonzalo86.github.io/satisfactory-logic-mod/): theory, specification and design |
| [`scripts/`](scripts), [`tools/`](tools) | Checks and tools for the repository |

The player guide is in English and Spanish. The technical documentation is in Spanish only for now.

To run the core tests, see [`core/README.md`](core/README.md). GitHub Actions runs them on every change and also builds the
mod for Windows and Linux.

## Use of AI

The code, documentation and tests were written with Claude (Anthropic), a generative AI, under the direction of the
author.

## Legal

This is a fan project. It is **not affiliated with or endorsed by** Coffee Stain Studios, Mojang, Microsoft or Wube.
Third-party licences and credits are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Released under the [MIT licence](LICENSE).
