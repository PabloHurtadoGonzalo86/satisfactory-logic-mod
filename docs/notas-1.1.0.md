# Textos de la 1.1.0 para ficsit.app

La 1.1.0 no llegó a subirse a ficsit.app. Después de escribir esto, el 26-dic-2026, el cable a mano, la ventana, el
Sensor, el Control, la Palanca y la AND se usaron con éxito en una partida real.

En inglés, porque la ficha es pública. La guía para jugadores en español está en `docs/guia/guia-1.1.html`.

## Changelog

> **1.1.0: build circuits by hand, no commands needed**
>
> **Please read first.** This version was checked on a dedicated server with an automatic test. **Nobody has placed
> cables with the build gun in a real game yet**, and the new window has not been used in a game either. If the cable
> tool fails for you, you can join the same pieces from their window ("Connect from..."). Keep a copy of your save.
>
> New
>
> - **Logic Cable** (1 Iron Ore, up to 100 m): click the output of a piece, then the input of another.
> - Three new pieces, 2 Iron Ore each: **Sensor** (reads a machine, a container, a battery, a train platform, the
>   time of day...), **Control** (drives a light, a machine, a splitter, a power switch, a valve, a sign, a door...)
>   and **Lever** (ON or OFF with the use key).
> - **A window for every piece** (use key): pick the machine from a list, choose what to read and when it is ON, see
>   the live value and what is missing.
> - A label over each piece with its state, for example "Sensor 83 items (80 items or more): ON".
> - The Logic Terminal lists all your pieces and the cables that are missing.
> - **English and Spanish**, chosen in the window.
> - Two new Tier 0 HUB milestones, 10 Iron Ore each.
>
> Fixed
>
> - The names of the splitter sides now match what you see: straight, right and left along the flow of the belt.
>
> Good to know
>
> - Circuits made with `/logic` in 1.0.0 keep working and the command is still there. They have no building in the
>   world, so cables cannot reach them.
> - When you cut the cable of a Control, the light or machine stays as it was. A splitter goes back to its own rules.
> - Change the rules of a splitter while its Control is OFF; changes made while it is ON are lost.
> - Cables cannot be placed inside the Blueprint Designer.
> - Center and Side Door Walls cost 2 Iron Plate as well as 2 Iron Ore.
> - The server and every player need the same version. Going back to 1.0.0 needs a save made before 1.1.0.
