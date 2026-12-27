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

Los textos de la 1.2.1 están en [notas de la 1.2.1](notas-1.2.1.md). Ni la 1.1.0 ni la 1.2.0 llegaron a subirse a
ficsit.app (subidas en pausa desde el 21-dic-2026), así que al subir la 1.2.1 se añaden también las notas de la
[1.2.0](notas-1.2.0.md) y de la [1.1.0](notas-1.1.0.md).

## En ficsit.app

1. Entrar con GitHub. *Mods → New Mod*, referencia **`SatisfactoryLogic`** (no se puede cambiar nunca y tiene que
   coincidir con el `.uplugin`).
2. Rellenar la **transparencia sobre IA** (obligatoria antes de subir ninguna versión) y la de **uso de red**
   (ninguno), con los textos de abajo.
3. Al menos una captura.
4. *New Version*: subir `SatisfactoryLogic.zip`. Comprobar que muestra los destinos Windows y LinuxServer y las
   dependencias SML y ContentLib.

## Textos para la ficha (en inglés)

**Short description** (máximo 128 caracteres)

> Build logic circuits with cables: sensors, gates and controls for your machines, lights and splitters. English and Spanish.

**Description**

> Satisfactory Logic lets you automate your factory with simple circuits: place a **Sensor**, a **Lever**, gates and a **Control**, and join them with the **Logic Cable**. No commands needed. Every piece has its own window, in **English or Spanish**.
>
> **How it works**
>
> 1. A **Sensor** reads something: how full a machine or a container is, whether it is working, a battery, a docked train, the time of day...
> 2. Gates (AND, OR, NOT, XOR, NAND, NOR, Latch, Toggle) and timers (Delay, Clock, Pulse) combine the signals.
> 3. A **Control** acts: a light, a machine on standby, a splitter, a power switch, a valve, a sign, a door, a chat message...
>
> Give **names** to pieces and machines, read up to 16 machines with one sensor and set separate ON and OFF limits.
>
> Example: send the extra coal elsewhere only when all your coal generators hold 80 or more, and bring it back as soon as one drops below 60.
>
> **Good to know:** pieces, cables, the piece window, names, one sensor for several machines and ON/OFF limits have been used in a real game. The timers (Delay, Clock, Pulse), "Try it" and "Find" passed an automatic test on a dedicated server but have not been used in a real game yet. Keep a copy of your save and please report problems on GitHub.
>
> **Unlocks:** eleven Tier 0 HUB milestones, 10 Iron Ore each. The logic pieces cost 1-5 Iron Ore. They also make many vanilla buildings available early at a tiny Iron Ore cost: power switches, smart and programmable splitters, lights, fluid buffers, power storage, valves, pumps, signs, railways and trains, trucks, drones, the dimensional depot uploader, the AWESOME Sink and Shop, personnel elevators, door walls and the automated gate. Center and Side Door Walls also need 2 Iron Plate.
>
> **For advanced users:** the `/logic` chat command is still there, with signals 0-15, delays, comparators, clocks, counters, memory, named wireless channels and templates. A server admin can limit who may change circuits. The logic runs on the server, every 0.1 s.
>
> The server and every client need the mod, in the same version. Not affiliated with or endorsed by Coffee Stain Studios.

**AI disclosure**

> The source code, documentation and tests of this mod were written with Claude (Anthropic), a generative AI, under the direction of the author. The logic core is checked in CI by unit, property, golden, mutation and fuzz tests. Each version is checked on a dedicated server with an automatic test; part of the windows has also been used in a real game.

**Network use**

> None. The mod makes no network connections of its own; it only uses Satisfactory's normal multiplayer replication.
