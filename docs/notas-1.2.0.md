# Textos de la 1.2.0 para ficsit.app

En inglés, porque la ficha es pública. La guía para jugadores en español está en `docs/guia/guia-1.1.html`.

## Changelog

> **1.2.0: names, timers, and sensors that do not blink**
>
> New
>
> - **Names** for pieces and machines, in their window. They show over the pieces, in every list, and `/logic` commands
>   understand them (write `_` for a space). Look at a machine to see which pieces use it.
> - Three new pieces, 2 Iron Ore each: **Delay** (up to 25.5 seconds), **Clock** and **Pulse**. The times are chosen in
>   their window. One new Tier 0 HUB milestone, 10 Iron Ore.
> - **ON and OFF limits** for a sensor: for example ON from 80 items and OFF below 60, so it does not blink around one
>   number. Also "exactly this number".
> - **One sensor, up to 16 machines**: use the lowest, the highest or the sum of all of them.
> - **Try it**: hold a Control ON or OFF for 5 seconds to see what it does, then the circuit decides again.
> - **Find**: a mark in the world with the distance to a piece or a machine.
> - Signs can show ON/OFF or the number of the sensor connected to them.
> - A Control can write a **chat message** when it turns ON (at most one every 10 seconds).
> - The machine list shows how much each one holds and has a search box. The Logic Terminal has a search box and an
>   "Only problems" filter.
> - A Control says when its splitter has no belt.
>
> Good to know
>
> - Circuits from 1.0.0 and 1.1.0 keep working as they are.
> - The server and every player need the same version. **Going back to 1.1.0 needs a save made before 1.2.0**: with a
>   newer save, 1.1.0 keeps the logic stopped instead of reading it wrong.
> - The new windows passed an automatic test on a dedicated server, but nobody has used them in a real game yet. Keep a
>   copy of your save and please report problems on GitHub.
