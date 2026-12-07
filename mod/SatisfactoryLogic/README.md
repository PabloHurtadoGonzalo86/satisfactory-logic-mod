# SatisfactoryLogic (plugin de Unreal, versión 0.1.0)

El mod de verdad: lógica digital de 4 bits (señales 0–15) que corre en el servidor con el núcleo de `core/`
(el mismo código que pasa todas las pruebas de la CI) y actúa sobre el juego a través de **interruptores de energía
vanilla**. No añade edificios ni modelos 3D nuevos: las entradas y salidas son los interruptores de energía que ya
construyes en el juego, y los circuitos se montan con el comando de chat `/logic`.

**Estado (7-dic-2026): escrito y en compilación, sin probar en el juego.** Nada de lo que sigue está comprobado
dentro de Satisfactory todavía. Qué falta: que la compilación en GitHub Actions salga bien, cargarlo en el servidor y
en el cliente, y la prueba del propietario.

## Cómo se juega

0. En el HUB, compra el hito **«Satisfactory Logic»** (**Tier 0**, 10 de mineral de hierro, 5 s). Desbloquea el
   interruptor de energía, que con el mod cuesta **1 de mineral de hierro** (vanilla: investigación de caterio en el
   MAM). Regla del proyecto: todo lo que use la lógica se desbloquea en Tier 0 y cuesta muy poco mineral de hierro.
   Lo hacen los JSON de `ContentLib/` (el mod depende de ContentLib; la CI los mete en el zip y añade la dependencia
   al `.uplugin` empaquetado; `scripts/add_contentlib_to_zip.py` también refresca un zip ya hecho). La ruta de la
   receta del interruptor (`/Game/FactoryGame/Recipes/Buildings/Recipe_PowerSwitch`) está comprobada en el índice del
   juego (`tools/game_index/`) y la CI revisa todas las rutas; falta verlo aplicado en una partida.
1. Construye interruptores de energía (*Power Switch*) y **ponles nombre** desde su menú (por ejemplo `boton`,
   `puerta`, `luces`). El nombre es como el mod los encuentra.
2. En el chat del juego:

```text
/logic switches                     lista los interruptores (@0, @1…) con su nombre y si están encendidos
/logic sensor lever boton           #1 = entrada: la palanca del interruptor "boton" (encendido = 15, apagado = 0)
/logic sensor power0 generador      #2 = entrada: ¿hay energía en el lado 0 del interruptor "generador"? (15 / 0)
/logic actuator luces               #3 = salida: enciende "luces" si su entrada es > 0, la apaga si es 0
/logic add and 2                    #4 = puerta AND de 2 entradas
/logic connect #1 #4.0              la salida de #1 a la entrada 0 de #4
/logic connect #2 #4.1              la salida de #2 a la entrada 1 de #4
/logic connect #4 #3.0              la salida de #4 a la entrada de #3
```

Resultado: las luces se encienden solo si la palanca `boton` está encendida **y** hay energía en `generador`.

### Piezas

| Comando | Pieza | Entradas |
| --- | --- | --- |
| `add const <0-15>` | valor fijo; `set #id <v>` lo cambia | ninguna |
| `add not` | NOT | 0 |
| `add and\|or\|xor\|nand\|nor\|xnor [1-8]` | puerta (2 entradas por defecto) | 0 .. n−1 |
| `add delay <1-255>` | retraso de N pasos | 0 |
| `add compare` | A si B ≤ A, si no 0 | 0 = A, 1 = B |
| `add subtract` | máx(A − B, 0) | 0 = A, 1 = B |
| `add latch` | memoria; gana el reset | 0 = set, 1 = reset |
| `add toggle` | cambia con cada flanco de subida | 0 |
| `add clock <periodo> <alto>` | reloj: `alto` pasos a 15 de cada `periodo` | ninguna |
| `sensor lever\|power0\|power1 <interruptor>` | entrada desde un interruptor | ninguna |
| `actuator <interruptor>` | salida a un interruptor | 0 |

Cada pieza recibe un número al crearla (`#1`, `#2`…; `/logic list` las muestra). `#7` es la salida de la pieza 7 y `#7.0` … `#7.7` son sus entradas. Un interruptor también se puede elegir por su posición en `/logic switches` (`@0`, `@1`…). Varias salidas en una
misma red se combinan con el máximo. Un paso lógico dura 0,1 s, y cada pieza con entradas tarda un paso en
responder ([semántica](../../docs/spec/01-semantica.md)).

Otros: `list`, `status`, `remove #id`, `disconnect #a #b.n`, `pulse #id` / `level #id` (una entrada que solo cuenta
el instante en que cambia, o su nivel), `resync` (vuelve a escribir todas las salidas), `clear confirm`.

## Lo que hace por dentro

- `ASatisfactoryLogicSubsystem` (subsistema de SML, solo en el servidor) crea `slg::Simulator` y
  `slg::host::FrameDriver`, registra un manejador del tick de fábrica y, en cada `PreFactoryTick`, sigue la
  secuencia de la [spec 02 §7.1](../../docs/spec/02-api-nucleo.md): convierte el tiempo en pasos con `StepPacer`
  (0,1 s por paso, máximo 4 por llamada), lee las entradas, ejecuta los pasos y escribe solo las salidas que cambian.
- Guarda con la partida los dos blobs del núcleo (`SLGC` y `SLGD`) y los enlaces a los interruptores. Si al cargar
  el blob no se puede leer (versión más nueva o datos dañados), el mod se **congela**: no ejecuta nada y no
  sobrescribe el dato.
- Si se desmonta un interruptor, su entrada conserva el último valor y su salida deja de escribirse.
- Si un jugador mueve a mano un interruptor de salida, manda la mano hasta que la lógica cambie de valor o se use
  `/logic resync`.
- Cualquier jugador del servidor puede usar `/logic`.

## Compilar

El núcleo va copiado en `Source/SatisfactoryLogic/Private/SlgCore`. Tras tocar `core/`:

```sh
python3 -I scripts/sync_core_into_mod.py         # la CI comprueba que la copia está al día
```

En GitHub: *Actions → Mod build (Unreal) → Run workflow* con `plugin = SatisfactoryLogic` y `targets =
windows-and-linux` (cliente y servidor) o `linux-server` (solo servidor, más rápido). Ver
[compilar en CI](../../docs/spike/03-compilar-en-ci.md).

## Lo que no hace todavía

- Edificios propios de puertas y cables (necesitan modelos, iconos, recetas y el editor de Unreal).
- Interfaz gráfica: todo es por chat.
- Servidor dedicado de Windows (`WindowsServer`): solo se empaquetan el cliente de Windows y el servidor Linux.
