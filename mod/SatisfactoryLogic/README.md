# SatisfactoryLogic (plugin de Unreal, versión 1.2.1)

El mod de verdad: lógica digital de 4 bits (señales 0–15) que corre en el servidor con el núcleo de `core/`
(el mismo código que pasa todas las pruebas de la CI) y actúa sobre el juego a través de **edificios vanilla**. Desde la 0.9
aporta además un Terminal y ocho puertas como edificios, con mallas del propio juego (sin modelos 3D nuevos): las entradas leen interruptores de energía, máquinas, generadores, contenedores
y depósitos de fluidos, y las salidas mueven interruptores, ponen máquinas en standby, cambian divisores inteligentes y
encienden luces. Los circuitos se montan con el comando de chat `/logic`.

**1.2.1 (27-dic-2026): poner nombres es más fácil.** Mirando una máquina de cerca, la tecla L abre una casilla para
ponerle nombre, la use o no la lógica. En la ventana de una pieza, la casilla del nombre sale al elegir la máquina, sin
esperar a «Aplicar», y «Aplicar» guarda también el nombre escrito. Un nombre de más de 32 letras dice que es demasiado
largo (ventana y comandos). El sensor avisa si le falta el segundo número. No cambia lo que se guarda en la partida.

**1.2.0 (27-dic-2026): nombres, tiempos y sensores que no parpadean.** Las piezas y las máquinas tienen nombre (ventana,
listas, etiquetas en el mundo y comandos: `/logic label`, `/logic name`). Tres piezas nuevas, Retardo, Reloj y Pulso, con
un hito de Tier 0 («Timers», 10 de mineral de hierro). Un sensor puede tener dos límites (`>=80:60`), un número exacto
(`=80`) y hasta 16 máquinas (`/logic also`, `/logic combine`). Un cartel puede enseñar el número de su sensor
(`/logic show`) y una salida, escribir en el chat (`/logic actuator message`). La ventana prueba una salida 5 segundos y
localiza piezas y máquinas. El guardado pasa a la versión 3: la 1.1.0 lo congela en vez de leerlo mal. Diseño en
[v1.2](../../docs/design/v1.2-names-and-timers.md).

**1.1.0 (26-dic-2026): circuitos a mano; probada en el juego el 26-dic-2026.** Se colocan
piezas (Sensor, puertas, Palanca, Salida), se unen con **Cable lógico** en dos clics (bola = salida, cubo = entrada) y
la tecla «usar» abre una ventana en español o inglés para elegir la máquina, el número y el lado del divisor. El
Terminal enseña todas las piezas con su ON/OFF; la consola de la 1.0.0 sigue en la pestaña «Avanzado». Dos hitos
nuevos de Tier 0 (10 de mineral de hierro cada uno): «Easy Circuits» y «Cables». `/logic selftest`, solo desde la
consola del servidor y sin nadie conectado, comprueba piezas y cables. La vista dibujada del circuito queda para más
adelante.

**1.0.0 (19-dic-2026): versión de publicación en ficsit.app** (`Version` 1, `SemVersion` 1.0.0, ya no beta). Mismo código que la 0.9.1 (compilada e instalada en el servidor el 19-dic-2026), solo cambian los números de versión; el Terminal y las puertas siguen **sin probar en el juego**.

**0.9.1 (19-dic-2026): compilada e instalada en el servidor; sin probar en el juego.** Añade a la 0.9 ocho **puertas
lógicas como edificios** (ver [Puertas como edificios](#puertas-como-edificios-091-sin-probar-en-el-juego)).

**0.9 (18-dic-2026): compilada e instalada en el servidor; sin probar en el juego; sin probar en el juego.** Lleva todo lo de la 0.8 y añade el
primer edificio propio, el **Terminal lógico** (ver [Terminal lógico](#terminal-lógico-09-sin-probar-en-el-juego)):
un bloque con la malla del interruptor inteligente del juego; al pulsar «usar» sobre él se abre el panel de la 0.8.

**0.8 (8-dic-2026): sin compilar todavía; no instalada; sin probar en el juego.** Lleva todo lo de la 0.7 y añade
un panel en pantalla (ver [Panel en pantalla](#panel-en-pantalla-08-sin-probar-en-el-juego)): `/logic ui` abre una
ventana con botones, los valores de cada pieza en vivo y una caja para escribir órdenes sin el chat; `/logic values`
da esos valores por chat.

**0.7 (8-dic-2026): sin compilar todavía; no instalada; sin probar en el juego.** Lleva todo lo de la 0.6 y añade
(ver [Puertas, recetas y aviso nuclear](#puertas-recetas-y-aviso-nuclear-07-sin-probar-en-el-juego)): puertas
(`sensor door`, `actuator door`), la receta de una máquina (`sensor recipe`, `actuator recipe`), el aviso de una
central nuclear (`sensor nuclear`), canales inalámbricos (`actuator tx`, `sensor rx`) y un sexto hito de Tier 0 con las paredes con puerta y la puerta automática. Era
el lote «con access transformers» de la hoja de ruta, adelantado: no los necesita.

**0.6 (8-dic-2026): rama `feat/v0.5-logistics`, sin compilar todavía; no instalada; sin probar en el juego.** Lleva
todo lo de la 0.5 y añade (ver [Escala, plantillas y permisos](#escala-plantillas-y-permisos-06-sin-probar-en-el-juego)):
el sumidero AWESOME (`sensor sink`, `sensor coupons`), la fase del juego (`sensor phase`), los jugadores conectados
(`sensor players`), el ascensor de personas (`sensor elevator`, `actuator elevator`), escalas para contar más de 15
(`fill ... /N`, `depot ... /N`), plantillas (`export`, `import`, `preset`, `templates`), permisos
(`/logic permissions`) y un quinto hito de Tier 0 con el sumidero, su tienda y el ascensor.

**0.5 (8-dic-2026): rama `feat/v0.5-logistics`, compilándose en CI; no instalada; sin probar en el juego.** Lleva
todo lo de la 0.4 y añade logística (ver [Logística](#logística-05-sin-probar-en-el-juego)): las entradas `docked`
(un tren, camión o dron atracado), `transfer` (cargando o descargando), `signal` (señal de vía en verde), `railswitch`
(posición de un desvío) y `depot` (un objeto del depósito dimensional), las salidas `actuator loadmode` (cargar o
descargar en un andén de mercancías o una estación de camiones) y `actuator railswitch` (mover un desvío), y un
cuarto hito de Tier 0 con vías, estaciones, andenes, señales, locomotora, vagón, estación de camiones, camión, puerto
y dron, y el cargador del depósito dimensional.

**0.4 (8-dic-2026): compila en CI e instalada en el servidor del propietario el 8-dic a las 08:26 UTC; sin probar en
el juego.** Lleva todo
lo de la 0.3 y añade energía y fluidos (ver [Energía y fluidos](#energía-y-fluidos-04-sin-probar-en-el-juego)): las
entradas `battery` (carga de las baterías del circuito), `load` (consumo contra capacidad), `fuse` (fusible fundido) y
`flow` (caudal de una bomba o válvula), las salidas `actuator fuse` (rearma el fusible) y `actuator valve` (abre la
válvula de 0 a 15, la primera salida analógica) y un tercer hito de Tier 0 con batería, interruptor de prioridad,
válvula, bomba y tres carteles. También trae el reloj (`sensor day`, `sensor hour`) y el cartel como pantalla
(`actuator sign`), que estaban previstos para la 0.3.x (ver [Reloj y carteles](#reloj-y-carteles-04-sin-probar-en-el-juego)).

**0.3 (7-dic-2026): rama `feat/v0.3-core-v2`, compilándose en CI; no instalada.** Añade las seis piezas del núcleo v2
(`edge`, `pulse`, `counter`, `random`, `dlatch`, `bit`; ver [Piezas](#piezas) y [Núcleo v2](#núcleo-v2-03)). No
añade edificios ni hitos: son piezas virtuales. Incluye las correcciones de la 0.2.1:

**0.2.1 (8-dic-2026): correcciones de una revisión del código antes de la primera prueba; compilándose, no
instalada.** `/logic pulse #id` ya cuenta solo el instante en que cambia la lectura (en 0.2 se comportaba como
`level`); un actuador sin nada conectado ya no apaga su interruptor al crearlo ni al desconectarlo; un divisor solo
admite un actuador (dos se pisaban las reglas guardadas y se perdían las del jugador); mirar un edificio usa los ojos
del personaje y ya no adivina «el más cercano en 8 m»; `standby` solo en máquinas, generadores y extractores.

**0.2 (7-dic-2026): compila en CI y está instalada en el servidor del propietario; sin probar en el juego.** Todo lo nuevo de 0.2 (sección
[Edificios de la fábrica](#edificios-de-la-fábrica-02-sin-probar-en-el-juego)) está **sin probar en el juego**.

**Estado (7-dic-2026): compila e instalado en un servidor dedicado, sin probar en el juego.** En el servidor se ha
visto que carga (versión, comando `/logic`, parches y hitos de ContentLib aplicados); nada de lo que sigue está
comprobado jugando todavía. Qué falta: la prueba del propietario con el cliente.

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
| `add edge [rising\|falling\|both]` | 0.3: 15 durante un paso en cada flanco (subida por defecto) | 0 |
| `add pulse <1-4096>` | 0.3: 15 durante N pasos tras una subida; otra subida lo reinicia | 0 |
| `add counter <1-15> [clamp\|wrap]` | 0.3: cuenta subidas, de 0 a M; satura o da la vuelta | 0 = sube, 1 = baja, 2 = reinicio |
| `add random` | 0.3: valor 0–15 nuevo en cada paso con la entrada > 0 | 0 = avanza |
| `add dlatch` | 0.3: copia D mientras la habilitación es > 0; si no, mantiene | 0 = D, 1 = habilitación |
| `add bit <0-3>` | 0.3: 15 si el bit n de la entrada está a 1 | 0 |
| `sensor lever\|power0\|power1 <interruptor>` | entrada desde un interruptor | ninguna |
| `actuator <interruptor>` (o `actuator switch <interruptor>`) | salida a un interruptor | 0 |
| `sensor fill [in\|out] [edificio] [>=N\|<N]` | 0.2: lo lleno que está un inventario (0–15) o 15/0 contra N objetos | ninguna |
| `sensor fluid [edificio] [>=N%\|<N%]` | 0.2: lo lleno que está un depósito de fluidos (0–15); 1.1: con porcentaje, 15 o 0 | ninguna |
| `sensor running [edificio]` | 0.2: 15 si la máquina está produciendo, si no 0 | ninguna |
| `actuator standby [edificio]` | 0.2: la máquina funciona con > 0 y queda en standby con 0 | 0 |
| `actuator splitter left\|center\|right [divisor]` | 0.2: con > 0 todo el divisor inteligente va a esa salida | 0 |
| `actuator light [luz]` | 0.2: luz o panel de control de luces encendido con > 0 | 0 |

Cada pieza recibe un número al crearla (`#1`, `#2`…; `/logic list` las muestra). `#7` es la salida de la pieza 7 y `#7.0` … `#7.7` son sus entradas. Un interruptor también se puede elegir por su posición en `/logic switches` (`@0`, `@1`…). Varias salidas en una
misma red se combinan con el máximo. Un paso lógico dura 0,1 s, y cada pieza con entradas tarda un paso en
responder ([semántica](../../docs/spec/01-semantica.md)).

Otros: `list`, `status`, `remove #id`, `disconnect #a #b.n`, `pulse #id` / `level #id` (una entrada que solo cuenta
el instante en que cambia, o su nivel; no confundir con la pieza `add pulse`), `resync` (vuelve a escribir todas las
salidas), `clear confirm`.

### Núcleo v2 (0.3)

Las seis piezas nuevas siguen la [semántica](../../docs/spec/01-semantica.md) §3.1 al pie de la letra (la misma que
prueban la CI, el oráculo y los mutantes). Lo que conviene saber al jugar:

- **Flancos.** `edge`, `pulse` y `counter` miran el cambio entre un paso y el siguiente. Un `edge` recién creado no ve
  ningún flanco en su primer paso; conectar más tarde un cable a una red alta sí es una subida.
- **`pulse` es redisparable**: una subida mientras está activo vuelve a contar N; una entrada alta sostenida no lo
  alarga. Con N = 50 son 5 s.
- **`counter`**: subida y bajada en el mismo paso se anulan; el reinicio manda mientras esté alto. La salida es la
  cuenta (0–M): «≥ k» se lee con `compare` y un `const k`, y cada bit con `bit`.
- **`random`** solo avanza con la entrada > 0 (`const 15` = un valor nuevo cada paso; un `edge` = uno por suceso). Es
  determinista: guardar y cargar repite la misma secuencia.
- **`dlatch`** copia el valor entero (un 9 sigue siendo 9). Con un `edge` en la habilitación es un registro.
- **Guardado.** Una partida que usa alguna de estas piezas se guarda en el formato 2 del núcleo; sin ellas, en el 1
  de siempre. La 0.2 no lee el formato 2: si se vuelve a la 0.2 con una partida así, la lógica se **congela** (no
  ejecuta y no sobrescribe nada) hasta volver a la 0.3.
- **Tier 0.** No hay hito nuevo: las piezas no son edificios y no cuestan nada.

## Edificios de la fábrica (0.2, sin probar en el juego)

**Nada de esta sección está probado en el juego.** Está escrito contra las cabeceras de FactoryGame y SML y
comprobado solo con un compilador sobre cabeceras de imitación.

### Elegir un edificio

Los generadores, divisores y contenedores no tienen nombre en vanilla (solo los interruptores de energía lo tienen),
así que el mod guarda sus propios nombres con la partida. Donde los comandos dicen `[edificio]` vale:

- **nada** (o `here`): el edificio que estás mirando (hasta 50 m), desde los ojos del personaje. Si lo que miras no
  es un edificio usable ni está pegado a uno, se niega en vez de adivinar. Comprueba siempre lo que te contesta el chat.
- **un nombre** dado con `/logic name` (o el nombre de un interruptor), entero o una parte que solo tenga uno.
- **`@n`**: el número que da `/logic near` o `/logic buildings`. Cambia si se construye o se desmonta algo, así que
  úsalo enseguida o, mejor, ponle un nombre. Ojo: en los comandos de interruptor (`lever`, `power0`, `power1`, `actuator <interruptor>`)
  `@n` sigue siendo el número de `/logic switches` como en 0.1; `near`, `buildings` y `look` lo muestran al lado
  («as a switch: @2»).

```text
/logic near [palabra] [metros]      edificios usables a tu alrededor (30 m por defecto), con su @n y qué se puede hacer con ellos
/logic buildings [palabra]          lo mismo en todo el mapa (palabra: parte del tipo, p. ej. generator, splitter, storage)
/logic look                         qué edificio estás mirando
/logic name gen1                    llama "gen1" al edificio que miras (una palabra; también /logic name gen1 @12)
/logic unname gen1                  quita el nombre
```

### Entradas nuevas

- `sensor fill [in|out] [edificio]`: lo lleno que está un inventario, de 0 a 15. Qué inventario: el **combustible**
  de un generador de combustible (solo la ranura de combustible: el agua del generador de carbón no cuenta), la
  **entrada** de una máquina (`in`, por defecto) o su **salida** (`out`), la salida de un extractor o minero, el
  almacén de un contenedor y el de un andén de carga de tren; `out` en una central nuclear son los residuos.
  **Regla**: cada ranura cuenta igual, como objetos / tamaño de su ranura (el de la pila de su objeto) y una ranura
  vacía como 0; el valor es `fullness` de la media (0 si está vacío; si no `mín(15, 1 + 14·lleno)` redondeado hacia
  abajo). Con una sola ranura es exactamente `fullness(objetos, pila)`: carbón en un generador de carbón (pila de 100)
  da 12 desde 79 unidades y 9 desde 58.
- `sensor fill ... >=N` o `<N`: en vez de 0–15, da **15 o 0** comparando el número de objetos de esas ranuras con `N`
  (`>=80` es «80 o más», `<60` es «menos de 60»). Es lo que hace falta para umbrales exactos.
- `sensor fluid [edificio]`: lo lleno que está un depósito de fluidos (*Fluid Buffer*, industrial), contenido contra
  capacidad, en litros.
- `sensor running [edificio]`: 15 si la máquina o el generador está produciendo, si no 0.

Una entrada lee el edificio una vez por paso; si el edificio se desmonta, la lógica conserva el último valor (como en 0.1).

### Salidas nuevas

- `actuator standby [máquina]`: con una señal **> 0 la máquina funciona**; con **0 queda en standby** (producción
  en pausa). Vale para máquinas, generadores y extractores (no para contenedores ni depósitos). Mientras no haya nada conectado a su entrada no escribe nada
  (tampoco con `resync`).
- `actuator splitter left|center|right [divisor]`: para el divisor inteligente o programable. Con una señal **> 0**
  el mod guarda las reglas que tiene el divisor y las reescribe todas para que apunten a esa salida (las reglas
  «Ninguno» se quitan); con **0** le devuelve sus reglas. Así que antes **ponle al divisor su regla normal** (por
  ejemplo «Cualquiera» en la salida que va a los generadores); sin ninguna regla el comando se niega. Si mientras está
  desviado cambias sus reglas a mano, al volver se pierden: se ponen las guardadas. `remove` y `clear confirm` le
  devuelven sus reglas. Sin comprobar: que `left`, `center` y `right` sean los índices 0, 1 y 2 de las reglas; al crear
  el actuador el chat muestra las reglas actuales con su índice (`[Coal -> 1]`) para comprobarlo, y también se puede
  escribir `0`, `1` o `2`.
- `actuator light [luz]`: farola, luz de techo, foco o **panel de control de luces**: encendido con > 0, apagado con 0. Igual
  que `standby`, sin nada conectado no escribe.
- `actuator [switch] <interruptor>`: el de 0.1. `switch` solo hace falta si el interruptor se llama como una palabra
  clave (`standby`, `light`, `splitter`).

Como en 0.1, solo escribe el servidor y solo cuando el valor cambia; si el edificio se desmonta, esa salida deja de
escribirse. Al conectar algo a la entrada de un actuador se vuelven a entregar todas las salidas una vez (como
`resync`).

### Ejemplo: 8 generadores de carbón y un divisor inteligente en una estación

Ocho generadores de carbón se alimentan desde un divisor inteligente en la estación de tren. Cuando **los 8 tienen 80
o más** de carbón, el divisor manda el carbón a la salida lateral (almacén o quemador); cuando **alguno baja de 60**,
vuelve a mandarlo a los generadores. Entre medias no cambia (un latch lo recuerda).

1. Pon al divisor su regla normal: «Cualquiera» (o «Carbón») en la salida que va a los generadores. Aquí la lateral es
   la izquierda.
2. Mira cada generador y dale nombre: `/logic name gen1`, … `/logic name gen8`. Mira el divisor: `/logic name divisor`.
   (O usa `/logic near generator` y `/logic name gen1 @n`.)
3. En el chat, con la red vacía (los números `#` son los que tendrán si no hay más piezas; si no, usa los que conteste
   el chat):

```text
/logic sensor fill gen1 >=80        #1  15 si gen1 tiene 80 o más de carbón
/logic sensor fill gen2 >=80        #2
/logic sensor fill gen3 >=80        #3
/logic sensor fill gen4 >=80        #4
/logic sensor fill gen5 >=80        #5
/logic sensor fill gen6 >=80        #6
/logic sensor fill gen7 >=80        #7
/logic sensor fill gen8 >=80        #8
/logic sensor fill gen1 <60         #9  15 si gen1 tiene menos de 60
/logic sensor fill gen2 <60         #10
/logic sensor fill gen3 <60         #11
/logic sensor fill gen4 <60         #12
/logic sensor fill gen5 <60         #13
/logic sensor fill gen6 <60         #14
/logic sensor fill gen7 <60         #15
/logic sensor fill gen8 <60         #16
/logic add and 8                    #17 los 8 llenos
/logic add or 8                     #18 alguno bajo
/logic add latch                    #19 set = #17, reset = #18 (gana el reset)
/logic actuator splitter left divisor   #20 con 15 todo a la izquierda; con 0 sus reglas de siempre
/logic connect #1 #17.0
/logic connect #2 #17.1
/logic connect #3 #17.2
/logic connect #4 #17.3
/logic connect #5 #17.4
/logic connect #6 #17.5
/logic connect #7 #17.6
/logic connect #8 #17.7
/logic connect #9 #18.0
/logic connect #10 #18.1
/logic connect #11 #18.2
/logic connect #12 #18.3
/logic connect #13 #18.4
/logic connect #14 #18.5
/logic connect #15 #18.6
/logic connect #16 #18.7
/logic connect #17 #19.0
/logic connect #18 #19.1
/logic connect #19 #20.0
```

Con 0–15 en vez de umbrales (`sensor fill genN`, `add const 12`, `add compare`) también se puede, pero los cortes ya
no son 80 y 60: `fill ≥ 12` es «79 o más» y `fill ≤ 8` es «57 o menos». Para cada generador: `compare` con
`#genN → .0` y `const 12 → .1` (da algo > 0 si fill ≥ 12) va al AND de 8; otro `compare` con `const 8 → .0` y
`#genN → .1` (da 8 si fill ≤ 8) va al OR de 8. Un mismo `const` puede ir a las 8 entradas.

### Desbloqueo (ContentLib, sin probar en el juego)

Un segundo hito de Tier 0, **«Satisfactory Logic: Factory I/O»** (10 de mineral de hierro, 5 s,
`ContentLib/Schematics/Schematic_HUB_SatisfactoryLogic_IO.json`), desbloquea lo que usan las entradas y salidas
nuevas, y `ContentLib/RecipePatches/` lo deja en 1–5 de mineral de hierro: divisor inteligente (3) y su versión
de elevador (3), divisor programable (5) y su versión de elevador (5), panel de control de luces (2), farola (1), luz
de techo (1), foco de pared (1), torre de focos (2), depósito de fluidos (3) y depósito industrial (5). Es un hito
nuevo y no se añaden recetas al de 0.1 porque en una partida donde ese ya está comprado las recetas nuevas
probablemente no llegarían. Los generadores y máquinas no se tocan: se usan los que ya tengas. Las rutas
(`/Game/FactoryGame/Recipes/Buildings/Recipe_<nombre>.Recipe_<nombre>_C`) están comprobadas en el índice del juego
(`tools/game_index/`) y la CI las revisa; falta verlas aplicadas en una partida.

## Energía y fluidos (0.4, sin probar en el juego)

Las tres entradas y la salida nuevas miran el **circuito eléctrico** del edificio que elijas: una máquina, un
generador, una batería, un poste o un enchufe de pared. Un interruptor de energía no vale, porque une dos circuitos
(para él siguen `power0` y `power1`). Si el edificio no está conectado a ningún circuito, el comando se niega; si se
desconecta después, la entrada conserva su último valor.

- `sensor battery [edificio]`: la carga de **todas las baterías** del circuito, de 0 a 15 (`fullness` de carga
  contra capacidad; 0 si el circuito no tiene baterías). Con `>=N%` o `<N%` (0–100; el `%` se puede omitir) da
  **15 o 0**: `battery >=90%` es «baterías al 90 % o más».
- `sensor load [edificio]`: el **consumo contra la capacidad de producción** del circuito, de 0 a 15 (15 al 100 % o
  más). Con `>=N%` o `<N%` (0–1000) da 15 o 0: `load >=95%` avisa antes de que salte el fusible. Sin generadores y
  con consumo, cuenta como más del 100 %.
- `sensor fuse [edificio]`: **15 si el fusible del circuito está fundido**, si no 0.
- `actuator fuse [edificio]`: cuando su señal pasa **de 0 a más de 0**, rearma el fusible del circuito si está
  fundido. Mantenerla alta no lo rearma una y otra vez si vuelve a saltar: hace falta volver a 0. Sin nada conectado
  no hace nada (como las demás salidas). Ese «ya estaba alta» no se guarda: al cargar la partida con la señal alta y
  el fusible fundido, se rearma una vez.

Ejemplo, encender la planta de reserva cuando las baterías bajan del 20 % y apagarla al llegar al 90 %:

```
/logic name baterias        (mirando un poste del circuito principal)
/logic sensor battery baterias <20%      -> #1
/logic sensor battery baterias >=90%     -> #2
/logic add latch                          -> #3 (0 = poner, 1 = quitar)
/logic connect #1 #3.0
/logic connect #2 #3.1
/logic actuator reserva                   -> #4 (el interruptor de la planta de reserva)
/logic connect #3 #4.0
```

Fluidos, en una **bomba** de tubería (Mk1 o Mk2) o una **válvula** (para el juego una válvula es una bomba sin
presión):

- `sensor flow [bomba o válvula]`: el caudal que pasa contra el máximo de esa bomba o válvula, de 0 a 15. Con
  `>=N%` o `<N%` (0–100) da 15 o 0.
- `actuator valve [bomba o válvula]`: la primera **salida analógica**. Pone el límite de caudal según la señal:
  **0 cerrada**, **15 abierta del todo** (el máximo de la propia bomba) y en medio `n/15` del máximo (8 es algo más
  de la mitad). Escribe solo cuando la señal cambia; si la mueves a mano, se queda como la dejes hasta el siguiente
  cambio. Al quitar la salida, la válvula se queda en su último valor (no se devuelve el de antes).

El tercer hito de Tier 0, **«Satisfactory Logic: Power, Fluids & Signs»** (10 de mineral de hierro, 5 s,
`ContentLib/Schematics/Schematic_HUB_SatisfactoryLogic_Power.json`), desbloquea la **batería** (*Power Storage*, 5
de mineral de hierro), el **interruptor de prioridad** (*Priority Power Switch*, 2), la **válvula** (2), la
**bomba de tubería** Mk1 (3) y tres **carteles** (pequeño, mediano y cuadrado pequeño, 1 cada uno). La lógica maneja el interruptor de prioridad como cualquier otro interruptor
(`actuator`, `lever`, `power0`, `power1`). Ojo: el juego también apaga los interruptores
de prioridad cuando falta energía, y la lógica solo escribe cuando su señal cambia, así que no lo vuelve a encender
hasta que su señal cambie. Las rutas están en el índice del juego y la CI las revisa.

Leer la carga usa los valores actuales de las estadísticas del circuito (no la gráfica, que da 0 hasta que se llena
su historial). Sin comprobar en el juego: que esos valores (y el caudal que marca la bomba) se actualicen en un
servidor dedicado al ritmo de la lógica, que el límite de caudal escrito por el servidor llegue a los clientes,
y qué cuentan `load` y `battery` cuando dos circuitos están unidos por un interruptor encendido (las estadísticas son
de cada circuito; puede que solo vean los generadores y baterías de su lado).

Un interruptor que se llame `fuse`, `valve` o `sign` se maneja con `/logic actuator switch <nombre>`.

### Reloj y carteles (0.4, sin probar en el juego)

- `sensor day`: **15 de día y 0 de noche**, según el reloj del mundo. No mira ningún edificio.
- `sensor hour`: la **hora del día dividida entre 2** (0–11: 7 son las 14 y las 15). Con `>=H` o `<H` (0–23) da 15
  o 0 comparando la hora: `hour >=20` es «de las 20:00 a medianoche».
- `actuator sign [cartel]`: el cartel como **pantalla**. Escribe antes en el cartel, con su menú de siempre, el texto
  con `{v}` donde va el número (por ejemplo `Carbón {v}`); al crear la salida el mod guarda los textos que tienen
  `{v}` y, cada vez que la señal cambia, los vuelve a escribir con el valor (0–15) en lugar de `{v}`. Si no hay
  ningún `{v}`, el comando se niega. Escribe como mucho dos veces por segundo (cada cambio hace que cada cliente
  vuelva a dibujar el cartel); un valor que llega antes espera y se escribe el último. Para cambiar el texto: quita
  la salida (`remove`), vuelve a escribir el texto con `{v}` y créala otra vez. Sin comprobar: que el texto escrito
  por el servidor llegue a los clientes (el juego avisa a los clientes con un contador de versión del cartel).

Ejemplo, lo lleno de carbón que está un generador, en un cartel: `/logic sensor fill generador1` (lee 0–15) y
`/logic actuator sign pantalla`, conectando la entrada a la salida.

**Volver a una versión anterior.** Una partida guardada con entradas o salidas de la 0.4 (energía, fluidos, reloj,
cartel) en una 0.3 o 0.2: esas entradas no leen nada y esas salidas no escriben (cuentan como escrituras fallidas en
`status`); el resto sigue igual, salvo lo que ya avisa la 0.3 sobre las piezas del núcleo v2.

## Logística (0.5, sin probar en el juego)

Entradas, en el edificio que elijas (mirándolo, con un nombre de `/logic name` o con `@n`):

- `sensor docked [estación, andén, estación de camiones o puerto de drones]`: **15 mientras hay algo atracado**, si no
  0. En un andén de mercancías y en una estación de camiones mira el vehículo atracado; en una estación de tren o un
  andén vacío, que su estado de atraque no esté en reposo (el tren llega, espera o carga); en un puerto de drones,
  que su dron esté atracado, cargando o descargando.
- `sensor transfer [andén de mercancías, estación de camiones o puerto]`: **15 mientras carga o descarga**. En un
  puerto de drones, `docked` mira el dron que está atracado en ese momento (suyo o de otro puerto).
- `sensor signal [señal de vía]`: **15 cuando deja pasar**: en verde (vía libre) o en amarillo (la señal de entrada
  a una estación, que manda al tren atracar); 0 en rojo o si no vigila ningún bloque. Vale para señales de bloque y de ruta.
- `sensor railswitch [desvío]`: la **posición** del desvío (0 la primera vía, 1 la segunda...). El desvío es la
  palanca que el juego pone junto al cruce.
- `sensor depot <objeto> [>=N|<N]`: el **depósito dimensional**. Sin umbral, lo lleno que está ese objeto contra
  su límite de subida (0–15); con `>=N` o `<N`, 15 o 0 según el número de objetos. El objeto se escribe como lo
  muestra el juego en inglés (`Iron Plate`; el servidor dedicado probablemente no conoce los nombres en español) o por su clase
  (`IronPlate`); si el nombre vale para varios, el comando dice cuáles. No mira ningún edificio.

Las entradas de llenado de siempre también valen aquí: `fill [estación de camiones]` es su carga, `fill in [puerto]`
lo que el puerto envía y `fill out [puerto]` lo que le traen sus drones; `fill [andén de mercancías]` ya funcionaba.

Salidas:

- `actuator loadmode [andén de mercancías o estación de camiones]`: con la señal **mayor que 0 carga** y con **0
  descarga** (lo mismo que el botón de su menú). Escribe solo cuando la señal cambia, así que a mano se puede
  cambiar y se queda así hasta el siguiente cambio.
- `actuator railswitch [desvío]`: pone el desvío en la **posición de la señal**: 0 la primera vía, 1 la segunda, y
  una señal más alta que el número de vías se queda en la última (en un desvío de dos vías, 15 es la segunda). Los
  trenes automáticos siguen moviendo los desvíos de su ruta como siempre; la lógica solo escribe cuando su señal
  cambia, así que no se pelea con ellos, pero un tren automático puede dejar el desvío distinto de lo que marca la
  lógica. Si hay un tren encima del cruce, espera a que pase para moverlo.

Un andén, una estación de camiones o un desvío solo admiten una salida de la lógica: dos se pisarían. Para combinar
varias condiciones, usa puertas.

Ejemplo (la prueba de la 0.5): un andén que **solo descarga si hay sitio** en el contenedor que lo vacía:

```
/logic name anden      (mirando el andén de mercancías)
/logic name almacen    (mirando el contenedor que sale del andén)
/logic sensor fill almacen <2000          -> #1 (15 mientras quedan menos de 2000 objetos)
/logic actuator loadmode anden            -> #2
/logic add not                             -> #3
/logic connect #1 #3.0
/logic connect #3 #2.0
```

Con sitio, `#1` da 15, `not` da 0 y el andén descarga; lleno, `#1` da 0, `not` da 15 y el andén pasa a cargar, así
que el tren no deja más (ojo: en modo carga se lleva lo que haya en el andén).

El cuarto hito de Tier 0, **«Satisfactory Logic: Logistics»** (10 de mineral de hierro, 5 s,
`ContentLib/Schematics/Schematic_HUB_SatisfactoryLogic_Logistics.json`), desbloquea en mineral de hierro: vía (1),
estación de tren (5), andén de mercancías (5), andén de fluidos (5), andén vacío (3), tope de vía (1), señal de
bloque (2), señal de ruta (2), locomotora eléctrica (5), vagón de mercancías (3), estación de camiones (5), camión
(5), puerto de drones (5), dron (3) y cargador del depósito dimensional (5). Las rutas están en el índice del juego y
la CI las revisa. El tractor ya viene desbloqueado en el juego y no se toca. Para que la locomotora ande, la vía tiene
que tener energía (la estación de tren la conecta).

Sin comprobar en el juego: que el estado de atraque de una estación vuelva a reposo cuando el tren se va (si no,
`docked` en una estación se quedaría en 15; en un andén de mercancías se mira el vagón atracado y no pasa), que el
nombre de los objetos esté disponible en el servidor dedicado, que se encuentren todos los objetos (el mod busca
entre los que el servidor tiene cargados en memoria; uno que no use ninguna receta ni edificio cargado podría salir
como «No item called...» aunque el nombre esté bien), que el límite del depósito sea el que muestra el juego, y que cambiar el modo de carga con un vehículo atracado haga lo mismo que el botón del menú.

Un interruptor que se llame `loadmode` o `railswitch` se maneja con `/logic actuator switch <nombre>`.

**Volver a una versión anterior.** Una partida guardada con entradas o salidas de la 0.5 en una 0.4 o anterior:
esas entradas no leen nada y esas salidas no escriben; el resto sigue igual (y lo que ya avisan la 0.3 y la 0.4).

## Escala, plantillas y permisos (0.6, sin probar en el juego)

Entradas nuevas que no miran ningún edificio:

- `sensor sink [>=N%|<N%]`: el **progreso hacia el siguiente cupón** del sumidero AWESOME (la pista normal, no la de
  exploración), de 0 a 15, o 15/0 contra un %.
- `sensor coupons [>=N|<N]`: los **cupones por imprimir**, hasta 15, o 15/0 contra N.
- `sensor phase`: la **fase del juego** (ascensor espacial): 0 la primera, 1 la siguiente...
- `sensor players [>=N|<N]`: los **jugadores conectados**, hasta 15, o 15/0 contra N.

El ascensor de personas (mirando su hueco o la base de una planta):

- `sensor elevator [ascensor]`: la **planta** en la que está la cabina, 0 la más baja (ordenadas por altura). Entre
  plantas conserva el último valor.
- `actuator elevator [ascensor]`: cuando la señal cambia, **llama a la cabina** a la planta de la señal (0 la más
  baja; una señal mayor que el número de plantas va a la última), como un botón de llamada.

**Escala** para contar más de 15: `sensor fill almacen /100` da un paso cada 100 objetos (0 con menos de 100, 1 con
100–199... y 15 con 1500 o más); vale también en `sensor depot <objeto> /N`.

**Plantillas.** `/logic export <nombre>` guarda en el servidor todas las piezas y conexiones como una lista de
comandos (`Saved/SatisfactoryLogic/Templates/<nombre>.slg`); `/logic import <nombre>` las vuelve a crear en esa u
otra partida del mismo servidor. Los edificios se escriben por su nombre de `/logic name` (o el rótulo del
interruptor): en la otra partida tiene que haber edificios con esos nombres. Si alguna entrada o salida está en un
edificio sin nombre, el `export` no guarda nada y dice cuántas faltan. Para sustituir una plantilla que ya existe:
`/logic export <nombre> confirm` (con permisos que no sean `everyone`, solo un administrador). El servidor guarda
como mucho 200 plantillas, y una importación lee archivos de hasta 1 MB y 512 líneas. La importación es **todo o nada**: si una línea falla, se
deshace lo que ya había hecho y dice por qué. En un archivo, `$1`... `$9` son los argumentos que van detrás del
nombre (`/logic import mi-plantilla gen1 almacen`) y `%k` la k-ésima pieza que ha creado el archivo.

`/logic preset` lista las plantillas que trae el mod, y `/logic preset <nombre> <argumentos>` crea una:

- `hysteresis <edificio> <bajo> <alto> <interruptor>`: enciende el interruptor con menos de `bajo` objetos y lo apaga
  con `alto` o más.
- `battery-backup <poste o edificio> <bajo%> <alto%> <interruptor>`: la planta de reserva según las baterías.
- `blinker <luz>`: parpadea una vez por segundo.
- `night-lights <luz o panel>`: encendida de noche y apagada de día.
- `unload-if-room <andén o estación de camiones> <contenedor> <máximo>`: la prueba de la 0.5 en una línea.

Los argumentos van separados por espacios: los nombres con espacios no sirven aquí (ponles otro con `/logic name`).
`/logic templates` lista las de serie y las guardadas.

**Permisos.** `/logic permissions` dice quién puede cambiar la lógica; un **administrador del servidor** (quien
entró con la contraseña de administrador, la consola del servidor o el anfitrión de una partida sin servidor) lo
cambia con `everyone` (todos, lo de siempre y lo que viene por defecto), `owners` (todos añaden piezas, pero solo
quien hizo una pieza, o un administrador, la cambia, conecta o quita; `clear`, `resync` y `unname` quedan para
administradores) o `admins` (solo administradores; los demás solo miran: `list`, `status`, `near`, `look`...). Con `owners`,
`/logic name` tampoco cambia el nombre que ya tiene un edificio (eso es de administradores).
Las piezas hechas antes de la 0.6 no tienen dueño: con `owners` solo las toca un administrador.

El quinto hito de Tier 0, **«Satisfactory Logic: Sink & Elevators»** (10 de mineral de hierro), desbloquea el
**sumidero AWESOME** (5), la **tienda AWESOME** (3), el **ascensor de personas** (2) y su **parada de planta** (2).

Sin comprobar en el juego: que el servidor dedicado sepa quién es administrador (se mira el nivel de privilegio
del jugador y su marca de administrador), que la llamada al ascensor desde el servidor funcione igual que un botón,
el orden de las plantas en ascensores torcidos y que el progreso del sumidero sea el que muestra el juego.

**Volver a una versión anterior.** Con piezas o permisos de la 0.6, una 0.5 ignora los permisos (vuelve a «todos»)
y no lee ni escribe las entradas y salidas nuevas; las plantillas guardadas siguen en el servidor.

## Puertas, recetas y aviso nuclear (0.7, sin probar en el juego)

Puertas (las paredes con puerta y la puerta automática; mirando la puerta):

- `sensor door [puerta]`: **15 mientras está abierta** o abriéndose, 0 cerrada o cerrándose.
- `actuator door [open] [puerta]`: con 0 **cierra con llave** la puerta; con una señal mayor que 0 la deja
  **automática** (se abre al acercarse, lo normal) o, con `open`, **abierta del todo**. Es lo mismo que cambia un
  jugador al usar la puerta, así que también se ve en su luz. Solo puertas que se pueden cerrar con llave.

Recetas de las máquinas (constructoras, ensambladoras, refinerías...):

- `sensor recipe <receta> [máquina]`: **15 mientras la máquina hace esa receta**, si no 0.
- `actuator recipe <receta0>,<receta1>,... [máquina]`: la máquina pasa a la receta número **señal** (0 la primera;
  una señal mayor que la lista usa la última). **Solo cambia cuando la máquina está vacía** (sin nada en la entrada
  ni en la salida): mientras tanto espera, sin tirar ni mover objetos. Para cambiar a tiempo, corta antes la
  entrada (por ejemplo con un divisor inteligente) y deja que la salida se vacíe. Una máquina que sigue recibiendo por la cinta no cambia nunca.

La receta se escribe **sin espacios**: el nombre del juego juntando las palabras (`IronPlate`, `CoatedIronPlate`),
un trozo que solo tenga una receta, o el nombre de la clase (`Recipe_IronPlate`). Solo valen las recetas
**desbloqueadas** para esa máquina; si no la encuentra, dice cuáles puede hacer.

- `sensor nuclear [central]`: el **aviso** de una central nuclear: 0 ninguno, 1 residuos llenos, 2 el combustible no
  casa con los residuos que tiene dentro.

**Canales inalámbricos** (sin edificio y sin cables, entre circuitos que estén lejos):

- `actuator tx <canal>`: **envía** por el canal lo que le llegue a su entrada.
- `sensor rx <canal>`: **recibe** el valor **más alto** que envían por ese canal todos sus `tx`, un tick después
  (unos 0,1 s). Un canal funciona como una red: con dos `tx`, gana el mayor.

El canal es una palabra (letras, números, `-` y `_`; sin distinguir mayúsculas). Los canales son de la partida, no
del jugador: con permisos `owners`, cualquiera puede escuchar un canal ajeno.

El sexto hito de Tier 0, **«Satisfactory Logic: Doors»** (10 de mineral de hierro), desbloquea la **pared con
puerta central** (2), la **pared con puerta lateral** (2) y la **puerta automática** (3).

**Cómo llega a lo privado.** El juego no da funciones públicas para la puerta ni para el aviso nuclear. El mod lee y
escribe sus propiedades por **reflexión** de Unreal, sin access transformers (que obligarían a recompilar todo el
SDK), y al cambiar una puerta repite los pasos que da el juego cuando un jugador la usa (visto en el binario del
servidor CL 523335): cambia la configuración, la marca para replicar, llama a `OnRep_DoorConfiguration` y despierta
la replicación del actor.

Sin comprobar en el juego: que las puertas se abran y cierren en el servidor dedicado y se vea en los clientes, qué
puertas se pueden cerrar con llave, que el cambio de receta de una máquina vacía no pierda nada y se vea en los
clientes, y los valores del aviso nuclear.

**Volver a una versión anterior.** Con piezas de la 0.7, una 0.6 no lee ni escribe las entradas y salidas nuevas
(se quedan quietas).

**No está y no se hará sin access transformers:** el cartel de píxeles (su función para pintar un píxel es privada y
no se ve cómo llega el color a los clientes) y los totales del grupo de circuitos (no son propiedades de Unreal; el
`sensor load` ya da el consumo de un circuito).

## Panel en pantalla (0.8, sin probar en el juego)

`/logic ui` abre el **panel de lógica** en la pantalla del jugador que lo escribe (en el servidor dedicado no hay
pantalla: el panel se dibuja en el PC de cada jugador):

- **Botones** `List`, `Status`, `Near`, `Look`, `Templates` y `Help`: lo mismo que esas órdenes por chat.
- **Valores en vivo**: cada segundo, lo que lee cada entrada (`#3 in 15 ...`) y lo que manda cada salida
  (`#7 out 0 ...`).
- **Salida**: la respuesta de la última orden.
- **Caja de órdenes**: cualquier orden de `/logic` sin escribir `/logic` (`add and 2`, `connect #1 #3.0`, ...);
  Enter la ejecuta. `Esc` o `Close` cierran el panel y devuelven el teclado y el ratón al juego.

`/logic values` da los mismos valores en vivo por chat (60 líneas como mucho).

Por dentro: el panel es Slate en C++ (sin assets) y habla con el servidor con un *remote call object* (RCO) de SML,
como pide la documentación de SML para mods multijugador: el cliente manda la línea de la orden al servidor, el
servidor la ejecuta con los mismos permisos que el chat (`/logic permissions`) y devuelve las líneas. El servidor
acepta como mucho 8 órdenes por segundo y jugador y órdenes de hasta 1024 caracteres.

Sin comprobar en el juego: que el panel se abra en un cliente conectado al servidor dedicado, que el ratón y el
teclado vuelvan bien al juego al cerrarlo, y el aspecto con distintas resoluciones.

**Volver a una versión anterior.** El panel no guarda nada en la partida: una 0.7 carga igual.

## Terminal lógico (0.9, sin probar en el juego)

Primer edificio propio del mod, escrito solo en C++ (sin Blueprints ni editor). Todo lo que lo forma es nativo: el
edificio, su descriptor, su receta y su pestaña del menú de construcción («Logic»). La malla es la del interruptor
inteligente del juego (`SM_SmartPowerSwitch_01`), que se busca por su ruta al arrancar: el mod no copia ningún recurso del juego.

- **Cómo se desbloquea:** el hito de Tier 0 «Satisfactory Logic: Terminal» (10 de mena de hierro) da la receta, que
  cuesta 5 de mena de hierro.
- **Qué hace:** mira el Terminal y pulsa «usar»: se abre el panel de `/logic ui` (en el PC del jugador que lo usa).
- **Qué no hace todavía:** no es una puerta lógica ni un cable; es solo la entrada al panel. Las puertas con malla
  propia (el resto de la 0.9) vendrán después de comprobar este en el juego.
- **Lo que hay que mirar en el juego:** que aparezca la pestaña «Logic», que el holograma se coloque, que se pueda
  construir y desmontar, que sobreviva a guardar y cargar, y que «usar» abra el panel. Sin icono propio (el menú
  lo muestra vacío) y sin el aviso de desbloqueo en la pantalla del hito (limitación conocida de los desbloqueos nativos).

## Puertas como edificios (0.9.1, sin probar en el juego)

Ocho edificios nuevos en la pestaña «Logic»: **AND, OR, NOT, XOR, NAND, NOR** (con la malla del interruptor del juego) y
**Latch** y **Toggle** (con la del panel de luces). Se desbloquean con el hito de Tier 0 «Satisfactory Logic: Gates»
(10 de mena de hierro); cada uno cuesta 2 de mena de hierro.

- **Colocar** uno crea la pieza en el núcleo, igual que `/logic add and 2`. Su número sale al mirarlo («AND Gate #12»).
- **Desmontar** uno quita la pieza y todas sus conexiones. El número se guarda con el edificio.
- **Cablear:** de momento por orden o por el panel: `/logic connect #12 #15`. Cables físicos entre edificios, no todavía.
- **«Usar»** sobre una puerta abre el panel, como el Terminal.
- Las piezas colocadas así pertenecen al «servidor» (la consola): con `/logic permissions owners` solo un administrador
  puede tocarlas por chat; desmontar el edificio funciona siempre.
- Limitaciones: puertas de 2 entradas fijas; sin icono; el aviso de desbloqueo del hito no sale (limitación de lo nativo).

## Lo que hace por dentro

- `ASatisfactoryLogicSubsystem` (subsistema de SML, solo en el servidor) crea `slg::Simulator` y
  `slg::host::FrameDriver`, registra un manejador del tick de fábrica y, en cada `PreFactoryTick`, sigue la
  secuencia de la [spec 02 §7.1](../../docs/spec/02-api-nucleo.md): convierte el tiempo en pasos con `StepPacer`
  (0,1 s por paso, máximo 4 por llamada), lee las entradas, ejecuta los pasos y escribe solo las salidas que cambian.
- Guarda con la partida los dos blobs del núcleo (`SLGC` y `SLGD`), los enlaces a los edificios, los nombres de
  `/logic name` y, para cada divisor desviado, sus reglas originales. Formato propio 2 (0.2); una partida de 0.1
  (formato 1) carga igual, y una de un formato más nuevo congela la lógica. Si al cargar
  el blob no se puede leer (versión más nueva o datos dañados), el mod se **congela**: no ejecuta nada y no
  sobrescribe el dato.
- Si se desmonta un edificio, su entrada conserva el último valor y su salida deja de escribirse.
- Si un jugador mueve a mano un interruptor, el standby o una luz de salida, manda la mano hasta que la lógica cambie
  de valor, se conecte algo a un actuador o se use `/logic resync`.
- Cualquier jugador del servidor puede usar `/logic`, salvo que un administrador lo limite con `/logic permissions`.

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
- Editor gráfico de conexiones: el panel de la 0.8 manda órdenes de texto y enseña valores, pero no dibuja el circuito.
- Servidor dedicado de Windows (`WindowsServer`): solo se empaquetan el cliente de Windows y el servidor Linux.
