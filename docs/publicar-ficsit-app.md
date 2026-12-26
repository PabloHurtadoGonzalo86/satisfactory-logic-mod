# Publicar SatisfactoryLogic en ficsit.app

Borrador del 7-dic-2026. Publicar lo hace el titular de la cuenta y **solo después** de que la prueba en el juego salga
bien. Base: [investigación de publicación](research/publishing-and-policy.md) (hallazgos c1, c6, c16, c21) y la
[guía oficial](https://docs.ficsit.app/satisfactory-modding/latest/UploadToSMR.html).

## Antes de compilar la versión que se publica

- **`Version` = mayor de `SemVersion`.** ficsit.app rechaza el `.uplugin` si no coinciden («SemVer major version should
  match Version», `smr-api/validation/validation.go`). Las compilaciones de prueba llevan `Version` 1, 2 y 3 con
  `SemVersion` 0.x: valen para el servidor (SML solo mira `SemVersion`) pero **no** para subir. La guía aconseja
  estrenar con **1.0.0** y `"Version": 1`.
- `GameVersion` presente (hoy `>=520140`) y dependencias con `^`: SML `^3.12.1`; ContentLib `^1.10.0` la añade la CI
  al empaquetar.
- `IsBetaVersion` a `false` cuando deje de ser una prueba.
- Licencia MIT (`LICENSE`), compatible con la GPL-3.0 de SML; el código está en GitHub.
- Subir el zip **multiplataforma** de la CI, `SatisfactoryLogic.zip` (carpetas `Windows/` y `LinuxServer/`), no los
  zips por plataforma. No hay `WindowsServer`: un servidor dedicado de Windows no podrá usarlo hasta que la CI lo
  compile.

Los textos de la 1.1.0 están en [notas de la 1.1.0](notas-1.1.0.md).

## En ficsit.app

1. Entrar con GitHub. *Mods → New Mod*, referencia **`SatisfactoryLogic`** (no se puede cambiar nunca y tiene que
   coincidir con el `.uplugin`).
2. Rellenar la **transparencia sobre IA** (obligatoria antes de subir ninguna versión) y la de **uso de red**
   (ninguno), con los textos de abajo.
3. Al menos una captura.
4. *New Version*: subir `SatisfactoryLogic.zip`. Comprobar que muestra los destinos Windows y LinuxServer y las
   dependencias SML y ContentLib.

## Textos para la ficha (en inglés)

**Short description**

> Deterministic 4-bit digital logic for your factory, built with the /logic chat command: gates, timers, counters and
> memory driving vanilla switches, machines, splitters and lights.

**Description**

> Satisfactory Logic adds server-side digital logic with signals 0–15, stepped every 0.1 s by the factory tick.
> Circuits are driven with the /logic chat command; a Logic Terminal and eight gate buildings (AND, OR, NOT, XOR,
> NAND, NOR, Latch, Toggle) reuse vanilla models and open the panel. Inputs read vanilla buildings (power switch levers and power, how full a machine,
> generator, container or fluid buffer is, whether a machine is producing, the battery charge, load and fuse of a
> power circuit, the flow through a pump or valve, day and hour, docked and transferring trains, trucks and drones,
> rail signals and switches, items in the dimensional depot, AWESOME Sink progress and coupons, the game phase,
> players online, the floor of a personnel elevator, whether a door is open, the recipe a machine makes, the warning
> of a nuclear plant) and outputs drive power switches, machine standby, smart and programmable splitter rules,
> lights, fuse resets, valve openings (0–15), numbers on signs, the load or unload mode of freight platforms and truck
> stations, rail switches, elevator calls, door locks and machine recipes.
>
> Parts: constants, NOT/AND/OR/XOR/NAND/NOR/XNOR (up to 8 inputs), delays, comparators, latches, toggles, clocks,
> edge detectors, retriggerable pulses, up/down counters, a deterministic random source, D latches and bit
> extractors, plus named wireless channels. Circuits are built and wired with the `/logic` chat command and are
> saved with the world; they can be exported as templates and imported in other worlds of the same server, and a
> server admin can limit who may change them.
>
> `/logic ui` opens an on-screen panel (Slate, no assets) with buttons, the live value of every input and output
> refreshed each second, and a box to type commands without the chat; it talks to the server through a Remote Call
> Object and obeys the same permissions as the chat command.
>
> Example: keep 8 coal generators fed and send the extra coal elsewhere only when all of them hold 80 or more, and
> back as soon as one drops below 60.
>
> Unlocks: eight Tier 0 HUB milestones (10 Iron Ore each) make the Logic Terminal and the gate buildings (2–5 Iron Ore) and the power switch, smart and programmable splitters,
> lights, fluid buffers, power storage, the priority power switch, valves, pipeline pumps, three signs, railways,
> train stations, platforms, signals, the electric locomotive, freight cars, truck stations, trucks, drone ports,
> drones, the dimensional depot uploader, the AWESOME Sink and Shop, personnel elevators, door walls and the
> automated gate cost 1–5 Iron Ore.
>
> Server and every client need the mod (same version). Not affiliated with or endorsed by Coffee Stain Studios.

**AI disclosure**

> The source code, documentation and tests of this mod were written with Claude (Anthropic), a generative AI, under
> the direction of the author, who tests it in game. The logic core is checked in CI by unit, property, golden,
> mutation and fuzz tests.

**Network use**

> None. The mod makes no network connections of its own; it only uses Satisfactory's normal multiplayer replication.
