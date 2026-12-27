# Satisfactory Logic

[English](README.md) · **Español**

Un mod para [Satisfactory](https://www.satisfactorygame.com/) que hace que tu fábrica decida sola. Colocas un sensor,
unas piezas de lógica y un control, los unes con cables y lo eliges todo en una ventana. No hace falta saber ningún
comando, y las ventanas están en **español y en inglés**.

**[Descargar](https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod/releases/latest)** ·
**[Guía para jugadores](https://pablohurtadogonzalo86.github.io/satisfactory-logic-mod/guia/guia-1.1.html)** ·
**[Página en ficsit.app](https://ficsit.app/mod/SatisfactoryLogic)** ·
**[Avisar de un problema](https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod/issues)**

## Qué puedes montar

- Mandar al almacén el carbón que sobra mientras todos los generadores tengan 80 o más, y recuperarlo cuando uno baje de 60.
- Encender la energía de reserva cuando las baterías estén bajas.
- Parar una máquina cuando un contenedor ya tenga bastante.
- Encender una luz cuando llegue un tren o cuando se haga de noche.
- Cerrar una puerta desde lejos o enseñar en un cartel lo que lee un sensor.

## Cómo funciona

1. Un **Sensor** lee algo: los objetos de un contenedor o de una máquina, un nivel de fluido, una batería, un tren
   atracado, la hora del día y más cosas. Con eso dice ON u OFF.
2. Las **puertas y los tiempos** combinan esas señales: AND, OR, NOT, XOR, NAND, NOR, Memoria, Conmutador, Retardo, Reloj
   y Pulso.
3. Un **Control** actúa sobre una máquina: una luz, un interruptor de energía, un divisor inteligente, una válvula, un
   cartel, una puerta y más cosas.

Las piezas se unen con **Cable lógico** en dos clics. La **Palanca** es un interruptor para usar a mano y el **Terminal
lógico** enseña todas las piezas y su estado. Puedes poner nombre a piezas y máquinas, leer hasta 16 máquinas con un
sensor y poner un límite para ON y otro para OFF.

Todo se desbloquea en el **Tier 0 del HUB**. Cada uno de los once hitos cuesta 10 de mineral de hierro; cada pieza de
lógica, 2; un cable, 1; y el Terminal, 5. Los hitos también adelantan muchos edificios del juego a un coste muy bajo.

## Instalación

| Dónde | Versión | Cómo |
| --- | --- | --- |
| [Versiones en GitHub](https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod/releases/latest) | La última | A mano, como se explica abajo |
| [ficsit.app](https://ficsit.app/mod/SatisfactoryLogic) y Mod Manager | 1.0.0 | Busca «Satisfactory Logic» en el Mod Manager |

**La 1.0.0 no tiene cables a mano, nombres ni tiempos.** ficsit.app tiene las subidas en pausa desde el 21 de diciembre de
2026, así que las versiones nuevas están de momento solo en GitHub.

Para instalar una versión de GitHub:

1. Instala **SML** 3.12.1 o posterior y **ContentLib** 1.10.0 o posterior con el Satisfactory Mod Manager.
2. Cierra el juego. Descarga el archivo que acaba en `-Windows.zip`.
3. Descomprímelo en `FactoryGame/Mods/SatisfactoryLogic`, dentro de la carpeta del juego. `SatisfactoryLogic.uplugin`
   tiene que quedar directamente en esa carpeta.
4. En un servidor dedicado de Linux, haz lo mismo con `SatisfactoryLogic-LinuxServer.zip`. Todavía no hay versión para
   servidores dedicados de Windows.

En multijugador, el servidor y todos los jugadores necesitan **la misma versión** del mod. Haz antes una copia de tu
partida.

## Estado

El mod funciona y sigue en desarrollo. Las piezas, los cables, las ventanas, los nombres, los sensores con varias máquinas
y los dos límites se han usado en una partida real. Los tiempos, «Probar» y «Localizar» solo han pasado pruebas
automáticas en un servidor dedicado, así que [avísanos](https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod/issues)
si algo falla. Puedes escribir en español o en inglés.

## Para desarrolladores

La lógica corre en el servidor en pasos fijos de 0,1 s. Las señales llevan un valor de 0 a 15, como la Redstone, y el
mismo circuito da siempre el mismo resultado. El núcleo del simulador es C++20 sin Unreal, así que se prueba por separado.

| Carpeta | Contenido |
| --- | --- |
| [`core/`](core) | El núcleo del simulador y sus pruebas |
| [`mod/SatisfactoryLogic/`](mod/SatisfactoryLogic) | El plugin de Unreal: edificios, cables, ventanas y comandos |
| [`packs/CircuitryIronOre/`](packs/CircuitryIronOre) | Un mod aparte, [Circuitry: Iron Ore Recipes](https://ficsit.app/mod/CircuitryIronOre) |
| [`docs/`](docs) | La [web de documentación](https://pablohurtadogonzalo86.github.io/satisfactory-logic-mod/): teoría, especificación y diseño |
| [`scripts/`](scripts), [`tools/`](tools) | Comprobaciones y herramientas del repositorio |

La guía para jugadores está en español y en inglés. La documentación técnica, de momento, solo en español.

Para pasar las pruebas del núcleo, mira [`core/README.md`](core/README.md). GitHub Actions las pasa en cada cambio y
también compila el mod para Windows y Linux.

## Uso de IA

El código, la documentación y las pruebas se han escrito con Claude (Anthropic), una IA generativa, bajo la dirección del
autor.

## Aviso legal

Es un proyecto de aficionados, **no afiliado ni respaldado** por Coffee Stain Studios, Mojang, Microsoft ni Wube. Las
licencias y los créditos de terceros están en [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Publicado con la [licencia MIT](LICENSE).
