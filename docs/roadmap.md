# Satisfactory Logic: hoja de ruta de 0.1 a 1.0

7-dic-2026. Juego CL 523335, SML 3.12.1, UE 5.6. Todas las referencias `archivo:línea` son de
`sml-src/Source/FactoryGame/Public/` (o `Mods/SML/Source/SML/Public/` si se indica SML) y se han comprobado una a una.
Los `.cpp` del SDK son stubs vacíos: una cabecera demuestra que el método **existe y es público**, no lo que hace.
Todo efecto en el juego queda "por probar". "AT" significa access transformer (recompila todo el SDK, más horas de CI).

## 1. Resumen

En la 1.0, Satisfactory Logic será un simulador de lógica de 4 bits (0–15), determinista y que corre en el servidor.
Lee casi todo lo que el juego expone: inventarios, combustible, energía, baterías, fluidos, máquinas, trenes,
estaciones, drones y hora del día. Y actúa sobre todo lo que tiene un setter público: interruptores, prioridad,
standby, overclock, reglas de los divisores, luces, bombas y válvulas, carga y descarga de estaciones, desvíos y
piloto automático de trenes, y carteles. Tendrá las piezas de redstone (comparador, observador, extensor de pulso,
contador, memoria, reloj, aleatorio y canales inalámbricos) y más: sensores con umbral exacto, valores grandes
mediante umbrales y partición en bits, plantillas de circuitos y permisos. Se maneja con `/logic` mirando o
acercándote a un edificio; la interfaz gráfica y los edificios propios con cables visibles son la parte final.
Todo lo que la lógica necesita se desbloquea en el HUB Tier 0 por muy poco mineral de hierro.

## 2. Catálogo de sistemas del juego

Leyenda. **S**: qué lee un sensor y cómo se pasa a 0..15. **A**: qué cambia un actuador. **Pub / AT**: si es
público en la cabecera y si hace falta access transformer. Solo-servidor: la cabecera solo lo marca en las luces
(BlueprintAuthorityOnly) y en el piloto del tren ("must be called server"), y se indica en la columna API; de los
demás no dice nada, pero el mod llama a todo desde el servidor. Dificultad: B = baja, M = media, A = alta.

| Sistema | S (lectura → 0..15) | A (acción) | API (archivo:línea) | Pub / AT | Dif. | Versión |
|---|---|---|---|---|---|---|
| Interruptor de energía | palanca 15/0; energía por lado | encender/apagar | `Buildables/FGBuildableCircuitSwitch.h:47` SetSwitchOn, `:53` IsSwitchOn | sí / no | B | 0.1 (hecho) |
| Interruptor de prioridad | prioridad (valor saturado a 15; 0 = no se desconecta nunca) | `SetPriority(v)` | `Buildables/FGBuildablePriorityPowerSwitch.h:45,52` | sí / no | B | 0.3 |
| Circuito: energía y fusible | HasPower 15/0; fusible 15/0 | **rearmar fusible** | `FGPowerCircuit.h:256` HasPower, `:163` IsFuseTriggered, `:159` ResetFuse | sí / no | B | 0.2 (lectura), 0.3 (rearme) |
| Circuito: consumo y capacidad | `fullness(consumo, capacidad)`; se refresca 1 vez/s | — | `FGPowerCircuit.h:167` GetPowerProductionCapacity, `:267` GetMaximumPowerConsumption, `:171` GetStats | sí; no se replica: solo servidor | M | 0.3 |
| Totales del grupo de circuitos | consumo y producción base | — | `FGPowerCircuit.h:427,430` mConsumption/mBaseProduction son **privados** | AT Friend (como FRM) | M | nunca sin AT (0.7: descartado) |
| Baterías | % del circuito `FGPowerCircuit.h:223` (divide por la capacidad sin protección: sin baterías da NaN, el adaptador pone 0), % por batería `Buildables/FGBuildablePowerStorage.h:56`, estado `:76` | — | ver columna S | sí / no | B | 0.3 |
| Generadores de combustible (carbón, fuel) | combustible = `GetNumItems(GetCurrentFuelClass)` / `GetSlotSize(GetFuelInventoryIndex, clase)` o `UFGItemDescriptor::GetStackSize` (`Resources/FGItemDescriptor.h:251`); agua (suplementario) | standby | `Buildables/FGBuildableGeneratorFuel.h:54,92,96,103,116`; `FGInventoryComponent.h:415,493` | sí / no | B | **0.2** |
| Generadores: carga (todos, también geotérmico y eólico) | `GetLoadPercentage` (0..100 → escala); geotérmico mín./máx. | — | `Buildables/FGBuildableGenerator.h:83`; `Buildables/FGBuildableGeneratorGeoThermal.h:35,39`; el eólico (`Buildables/FGBuildableWindTurbine.h:13`) no tiene getters propios | sí / no | B | 0.3 |
| Nuclear y residuos | residuos con `GetWasteInventory` (llenado); aviso 0/1/2 | standby | `Buildables/FGBuildableGeneratorNuclear.h:36`; el aviso `:58` es **protegido**, su campo `:69` es UPROPERTY | lectura sí; aviso por reflexión | B | 0.3; aviso **0.7** |
| Aumentador de energía alienígena | % de aumento, combustible | standby | `FGBuildablePowerBooster.h:41,55` (en `Public/`, no en `Buildables/`) | sí / no | B | 0.3 |
| Máquinas de producción | produciendo, en pausa, estado (enum `GetProductionIndicatorStatus`), productividad (0..1 → escala), progreso | standby; reloj de velocidad | `Buildables/FGBuildableFactory.h:156,189,194,198,218` y `:185` SetIsProductionPaused, `:238` SetPendingPotential (dentro de `GetCurrentMin/MaxPotential` `:242,:250`, que dependen de los fragmentos) | sí / no | B | 0.2 (standby), 0.3 (potencial) |
| Inventarios de máquinas | llenado o umbral de cualquier pieza | — | `Buildables/FGBuildableManufacturer.h:157,161` | sí | B | 0.2 |
| Receta | receta actual (comparar con una dada) | `SetRecipe` | `Buildables/FGBuildableManufacturer.h:165,174`; el comentario de `:167` exige vaciar antes los inventarios | sí | M (espera a que la máquina esté vacía) | **0.7** |
| Acelerador de partículas | consumo actual frente a mín./máx. | standby | `Buildables/FGBuildableManufacturerVariablePower.h:29,33`; consumo real `FGPowerInfoComponent.h:127` | sí | B | 0.3 |
| Cintas y elevadores | atascada 15/0; velocidad | — | `Buildables/FGBuildableConveyorBase.h:166,338` | sí | B | 0.3 |
| Monitor de cinta | objetos/min con escala elegida | — | `Buildables/FGBuildableConveyorMonitor.h:98,101` | sí | B | 0.3 |
| Divisor y fusionador normales | búfer interno | **no encontrado** (sin setters) | `Buildables/FGBuildableConveyorAttachment.h:137` | — | — | — |
| Divisor inteligente o programable | reglas actuales | **reglas por salida** (`UFGWildCardDescriptor` = cualquiera, `UFGNoneDescriptor`, `UFGOverflowDescriptor`) | `Buildables/FGBuildableSplitterSmart.h:105,113,116,119`; `Resources/FGWildCardDescriptor.h:14`, `Resources/FGOverflowDescriptor.h:14` | sí / no | M (qué índice es cada salida: por probar) | **0.2** |
| Fusionador de prioridad | prioridades | `SetPriorityByInputIndex` | `Buildables/FGBuildableMergerPriority.h:31,47` | sí | B | 0.3 |
| Almacenes (contenedor, industrial) | llenado o umbral (por objeto o total) | — | `Buildables/FGBuildableStorage.h:30`; `FGInventoryComponent.h:415,443,451` | sí | B | **0.2** |
| Depósito dimensional | objetos subidos frente al límite | — | `FGCentralStorageSubsystem.h:65,92` | sí | B | 0.5 |
| Depósitos de fluido | `fullness(contenido, máx.)`; entrada y salida | — | `Buildables/FGBuildablePipeReservoir.h:67,71,75,79` | sí | B | 0.3 |
| Tuberías | caudal (indicador) | — | `Buildables/FGBuildablePipeline.h:132` | sí | B | 0.3 |
| Bombas y válvulas | caudal, límite | **límite de caudal** (0..15 → 0..máx.) | `Buildables/FGBuildablePipelinePump.h:93,97,101,117` | sí | M | 0.3 |
| Extractores de agua, minas, pozos | ritmo por minuto, inventario de salida | standby, potencial | `Buildables/FGBuildableResourceExtractor.h:35,47`; fracking `Buildables/FGBuildableFrackingActivator.h:51` | sí | B | 0.3 |
| Trenes | estado, atracado, descarrilado, piloto automático activado, parada actual | piloto automático; parada actual del horario | `FGTrain.h:614,539,591,479,483` (comentario: "must be called server"); `FGRailroadTimeTable.h:92,96` | sí / no | M | 0.5 |
| Estaciones y andenes | estado de atraque, cargando o descargando, ritmos, inventario | **modo carga o descarga** | `Buildables/FGBuildableTrainPlatform.h:75`; `Buildables/FGBuildableTrainPlatformCargo.h:37,53,57,61,83,87` | sí | M | 0.5 |
| Señales de vía | aspecto (valor del enum, saturado a 15) | **no encontrado** | `Buildables/FGBuildableRailroadSignal.h:89,93` | sí | B | 0.5 |
| Desvíos de vía | posición | **SetSwitchPosition** | `Buildables/FGBuildableRailroadSwitchControl.h:78,95` | sí | M | 0.5 |
| Camiones y estaciones de vehículos | inventarios, combustible, cargando o descargando | modo carga o descarga | `Buildables/FGBuildableDockingStation.h:106,110,130,134,146` | sí | B | 0.5 |
| Piloto automático de camión o tractor | velocidad, combustible `WheeledVehicles/FGWheeledVehicle.h:87,95` | **no encontrado** (ningún setter público) | — | — | — | — |
| Drones y puertos | estado del dron (enum), ritmos medios, inventarios | **no encontrado** un emparejamiento seguro; `SetDroneStatus` (`FGDroneStationInfo.h:254`) es público pero parece interno: no usar | `FGDroneStationInfo.h:198,269,281`; `Buildables/FGBuildableDroneStation.h:145,149` | sí | B (leer) | 0.5 |
| Luces y panel de luces | encendida | encender; intensidad y color (`FLightSourceControlData`) | `Buildables/FGBuildableLightSource.h:95,99,103` (BlueprintAuthorityOnly); `Buildables/FGBuildableLightsControlPanel.h:34,38` | sí / no | B | **0.2** |
| Puertas | abierta 15/0 (`mDoorState`) | cerrar con llave, automática o abierta | `FGBuildableDoor.h:123` getter **protegido**; `:139,143` campos privados con UPROPERTY | **sin AT**: reflexión, `MARK_PROPERTY_DIRTY`, `OnRep_DoorConfiguration` y `FlushNetDormancy`, como `OnUse` en el binario | M | **0.7** |
| Carteles (widget) | — | **texto y colores** (`FPrefabSignData`) | `Buildables/FGBuildableWidgetSign.h:101` SetPrefabSignData | sí | M | 0.4 |
| Cartel de píxeles | — | `SetPixelColor` es **privado** (no UFUNCTION) y `mColorArray` no se replica | `Buildables/FGBuildablePixelSign.h:39,52` | AT y más | A | nunca sin AT |
| Sumidero AWESOME | puntos totales, cupones, progreso al siguiente cupón | — | `FGResourceSinkSubsystem.h:122,130,138` | sí | B | 0.6 |
| Ascensor espacial y fases | fase actual | — | `FGGamePhaseManager.h:209,211`; el edificio no tiene getters útiles | sí | B | 0.6 |
| Ascensor de personas | planta actual, ocupantes | **llamar a una planta** | `Buildables/FGBuildableElevator.h:70,194,216,263` | sí | M | 0.6 |
| Hipertubos y lanzadores | lanzador: energía cargada `Buildables/FGBuildableJumppad.h:64` | **no encontrado** | — | sí | — | 0.6 (solo lectura) |
| Hora del día | hora (0..23 → /2), día o noche 15/0 | — | `FGTimeSubsystem.h:97,105` | sí | B | 0.4 |
| Clima | **no encontrado** (`FGWeatherReaction.h:31` no tiene getters de estado) | — | — | — | — | — |
| Presencia de jugadores | nº de jugadores, alguien a menos de R m | — | **no está en FactoryGame**: es del motor (`AGameStateBase::PlayerArray`); por probar | — | M | 0.6 |

**El ejemplo del dueño (central de carbón), resuelto.** `fullness(n, 100)` da 12 para todo n de 79 a 85 y 9 de 58 a
64. Con la escala analógica, "≥ 80" se queda en "≥ 79", y "< 60" solo puede ser "≤ 57" o "≤ 64". Por eso la 0.2
añade un **sensor de umbral calculado en el adaptador** (`fuel gen1 >=80` → 15 o 0), sin tocar el núcleo. El
denominador sale de `GetSlotSize` y no se fija a 100. Circuito: 8 sensores `>=80` → `and 8` → S del `latch`;
8 sensores `<60` → `or 8` → R (gana R); el latch → actuador del divisor inteligente (latch 15 = regla "cualquiera" a
la salida del almacén, latch 0 = a los generadores). Latencia: AND y latch, 2 pasos (0,2 s) más la escritura. El
divisor ya trae la regla "desbordamiento", que desvía sin lógica cuando se llena la cinta; la lógica añade la
histéresis y el criterio de "todos". Para el agua bastará con un sensor `water gen1 <50%` (`GetSupplementalAmount`).

## 3. Paridad con redstone de Minecraft

| Redstone | Hoy | Falta |
|---|---|---|
| Comparador (comparar, restar) | `compare`, `subtract`; `fullness` | nada |
| Observador (flanco) | `pulse` en las entradas; `toggle` | pieza `edge` (sube, baja o ambos) con salida de 1 paso: **núcleo v2** |
| Extensor de pulso | `delay` (retrasa, no alarga) | `pulse <n>` (monoestable): **núcleo v2** |
| Contadores | `toggle` en cascada (binario) | `counter <máx.>` con incrementar, reiniciar y salida 0..15: **núcleo v2** |
| Memoria | `latch`, `toggle`, NOR cruzadas | `dlatch` (dato + reloj) para registros: **núcleo v2** |
| Relojes | `clock <periodo> <alto>` | nada |
| Aleatoriedad | — | `random` con semilla guardada (determinista): **núcleo v2** |
| Multiplexor | con puertas | `mux`/`select` (opcional) |
| Pantallas | — | cartel con texto (`SetPrefabSignData`) mostrando un número o un mensaje: 0.4. Siete segmentos con 7 luces: necesita una pieza `bit n` (**núcleo v2**) o una cadena de compare/subtract |
| Cables inalámbricos | `actuator tx <canal>` y `sensor rx <canal>` (0.7: el mayor valor enviado, un tick después) | nada |

## 4. Más allá de redstone

- **Valores por encima de 15.** El núcleo se queda en 4 bits. Hay tres caminos compatibles, por orden: (1)
  **umbrales en el sensor** (`count storage1 iron >=5000`): resuelve el 90 % de los casos y no toca el núcleo;
  (2) **escala analógica configurable** (`scale 0..2400`): 16 escalones lineales o logarítmicos; (3) **partición en
  bits** (`bits 0..3`, `4..7`…): 4 sensores dan cada uno un bit (0/15), y con las puertas se monta un bus de 8 a 16 bits.
  Un tipo de señal de 32 bits en el núcleo rompería la semántica, las trazas doradas y el oráculo: no lo recomiendo
  antes de la 1.0.
- **Buses.** Se agrupan N redes con un nombre (`bus fuel[8]`) solo en el adaptador, para conectarlas con un comando.
- **Canales con nombre o inalámbricos.** Una red global con nombre que se fusiona por máximo, como cualquier red.
- **Plantillas.** `/logic export <nombre>` y `import` (texto en el chat o archivo en el servidor), con parámetros
  (`preset coalplant gens=@3..@10 splitter=@1`). Sirve también para los tests.
- **Permisos.** Hoy cualquier jugador puede usar `/logic`. Hay que añadir dueño por circuito y una lista de
  administradores en la configuración del mod; `UCommandSender::GetPlayer()` (SML `Command/CommandSender.h:28`)
  identifica al jugador, y devuelve nulo para la consola, que contará como administrador.

## 5. Interfaz

**(a) "Mira un edificio y escribe el comando".** Los edificios no se pueden nombrar: solo
`AFGBuildableCircuitSwitch` (`Buildables/FGBuildableCircuitSwitch.h:20`) y `AFGDroneStationInfo`
(`FGDroneStationInfo.h:159`) implementan `IFGBuildingTagInterface`. Por eso los generadores y los divisores
necesitan un **registro de nombres propio del mod**, guardado en la partida. Hay dos formas de elegir el edificio:

1. **Puntería.** `GetCameraComponentWorldLocation` y `GetCameraComponentForwardVector`
   (`FGCharacterPlayer.h:788,791`) son públicos, pero no está comprobado que el servidor dedicado conozca la
   puntería real del cliente. `mCachedUseState` (`:1744`) no se replica y probablemente solo exista en el cliente.
   Por probar.
2. **Proximidad** (la que propongo para la 0.2): `/logic near generator 30` lista los edificios de esa clase a
   menos de 30 m del jugador (`@0..@n`), y `/logic name @3 gen1` les pone nombre. Funciona en servidor dedicado
   sin depender de la puntería.

**(b) Edificios propios y cables visibles.** La lógica y los datos pueden ser C++; las mallas, materiales e iconos
necesitan el editor (precedente: Teleport Logistics los importa con un script de Python del editor). Ejecutar
`UnrealEditor-Cmd -run=pythonscript` bajo Wine en CI **no se ha probado**: necesita una prueba de una tarde antes de
planificarlo. Atajo sin assets: reutilizar mallas e iconos vanilla por ruta. Los cables visibles necesitan un actor
de spline propio. Veredicto: con mallas reutilizadas, sale de CI; con assets propios, hace falta el PC del dueño.

**(c) Widget o interfaz gráfica.** La interfaz en Slate C++ es viable sin editor (Teleport lo hace). Las peticiones
del cliente van por un RCO (`GetRemoteCallObjectOfClass`, `FGPlayerController.h:136`), nunca por multicast. La
lista de piezas y el editor de conexiones vendrían en la 0.8 (antes 0.7: la 0.7 es ahora el lote de puertas y recetas).

## 6. Plan por versiones

Las horas son de trabajo efectivo, sin contar CI. Cada ejecución de CI dura de 2 a 3,5 h y cada versión necesita al
menos 2. La prueba en el juego la tiene que hacer el dueño.

| Versión | Contenido | Hito Tier 0 (1–2 de mineral de hierro por receta) | Prueba que la cierra | Horas |
|---|---|---|---|---|
| **0.2 Central de carbón** | Enlace genérico (`AFGBuildable`) y registro de nombres; `near`/`name`; sensores: llenado y **umbral** de inventarios, combustible y agua de generadores, máquina produciendo o en standby, energía y fusible; actuadores: standby, **regla del divisor inteligente**, luz | "Satisfactory Logic II": divisor inteligente y programable, luces y panel de luces | el ejemplo del dueño con 8 generadores en una partida de prueba | 10–14 |
| **0.3 Paridad redstone** | **núcleo v2** (0.3.0, 7-dic-2026: compilando): `edge`, `pulse n`, `counter`, `random`, `dlatch`, `bit n`; después (0.3.x) canales con nombre (el cartel como pantalla y la hora del día pasaron a la 0.4.0) | ninguno en 0.3.0 (piezas virtuales); "III": carteles | trazas doradas, oráculo y mutantes en Linux (hecho: 125 muertos, 0 supervivientes); un contador en un cartel | 8–12 |
| 0.4 Energía y fluidos | **0.4.0** (8-dic-2026: compila; instalada en el servidor el 8-dic): `sensor battery\|load [>=N%\|<N%]`, `sensor fuse`, `actuator fuse` (rearme en la subida), `sensor flow` y `actuator valve` (límite de caudal 0–15, la primera salida analógica); `sensor day\|hour` y `actuator sign` (el valor en un cartel, adelantados de la 0.3.x); hito "Satisfactory Logic: Power, Fluids & Signs" con batería, interruptor de prioridad, válvula, bomba y tres carteles. Después (0.4.x): estadísticas (1 s), baterías, prioridad, rearme de fusible, carga, nuclear, aumentador; depósitos, bombas y válvulas, extractores; cinta atascada, monitor, fusionador de prioridad; potencial como actuador analógico | "IV": interruptor de prioridad, válvula y bomba, batería, monitor de cinta (los depósitos de fluido ya están en el hito de la 0.2) | baterías y una planta de agua | 8–10 |
| 0.5 Logística | **0.5.0** (8-dic-2026: compilando): `sensor docked` y `sensor transfer` (estaciones y andenes de tren, estaciones de camiones, puertos de drones), `sensor signal` (verde = 15), `sensor railswitch` (posición), `sensor depot <objeto> [>=N\|<N]` (depósito dimensional), `actuator loadmode` (andén de mercancías o estación de camiones) y `actuator railswitch` (posición del desvío); llenado de estaciones de camiones y puertos. Después (0.5.x): el tren en sí (piloto automático, descarrilado, parada actual) desde el andén donde está atracado | "V": trenes, estaciones, desvíos, camiones, drones y puertos (decidido por el dueño el 7-dic: todo en Tier 0) | estación que solo descarga si hay sitio | 8–10 |
| 0.6 Escala y plantillas | **0.6.0** (8-dic-2026: sin compilar): escalas `/N`, `export`/`import`/`preset`/`templates`, permisos (`everyone`/`owners`/`admins`); `sensor sink\|coupons\|phase\|players`, `sensor elevator` y `actuator elevator`. Pendiente para 0.6.x: buses y partición en bits de valores grandes | "Sink & Elevators": sumidero, tienda, ascensor y parada | plantilla importada en otra partida | 8–10 |
| 0.7 Puertas y recetas | **0.7.0** (8-dic-2026: sin compilar): `sensor door`, `actuator door [open]`, `sensor recipe`, `actuator recipe` (solo con la máquina vacía), `sensor nuclear`, canales inalámbricos `tx`/`rx`. Era el lote de la 0.9 «con access transformers»: se hace **sin AT**, por reflexión de Unreal (puerta y aviso nuclear) o con la API pública (`SetRecipe`), y por eso se adelanta | "Doors": paredes con puerta central y lateral, puerta automática | cerrar una puerta de noche y cambiar una receta | 4–6 |
| 0.8 Interfaz | **0.8.0** (8-dic-2026: sin compilar): RCO y panel Slate con `/logic ui` (botones, valores en vivo cada segundo, caja de órdenes) y `/logic values`. Después (0.8.x): editor gráfico de conexiones | ninguno | uso sin chat, en multijugador | 12–20 |
| 0.9 Edificios lógicos | **0.9.0** (18-dic-2026: sin compilar): **0.9.1** (18-dic-2026: sin compilar): ocho puertas como edificios (AND, OR, NOT, XOR, NAND, NOR, Latch, Toggle; colocar crea la pieza, desmontar la quita). **0.9.0** (instalada): el Terminal lógico, edificio nativo en C++ con la malla del interruptor inteligente (rutas leídas del índice del juego), receta y hito de Tier 0, «usar» abre el panel. Después (0.9.x): puertas con malla propia; assets propios | los edificios propios | colocar, guardar, desmontar | 15–30 |
| 1.0 Publicación | ficsit.app con aviso de uso de IA, referencia definitiva, documentación, rendimiento medido | opción para volver a los costes vanilla | revisión en SMR | 4–6 |

**Estimación honesta.** De 0.2 a 0.6 (todo por chat y con edificios vanilla): **42–56 h**, cerca de las 48 h que
calcula el dueño. Con la 0.7 a la 1.0 son **80–125 h**, más el tiempo del dueño para probar y para los assets. Las
48 h no llegan a la 1.0 completa: llegan a una 0.6 muy capaz.

**Carriles en paralelo.**

| Carril | Trabajo | Depende de |
|---|---|---|
| A. Sensores | un archivo por familia (energía, inventario, fluidos, trenes…) | enlace genérico y registro de la 0.2 |
| B. Actuadores | lo mismo, más la política de "manda la mano" | enlace genérico de la 0.2 |
| C. Núcleo v2 | piezas nuevas, oráculo y mutantes, todo en Linux | nada (puede empezar ya) |
| D. Pruebas y documentación | partidas de prueba, guion de pruebas del dueño, README y web | interfaz de A y B |
| E. CI y publicación | caché, matriz de compilación, empaquetado de ContentLib, ficsit.app, verificación del log de ContentLib | nada |

El enlace genérico de la 0.2 va primero y en serie; después, A, B y C van en paralelo, con un archivo de comandos
por familia para no chocar en `ExecuteCommand`.

**Estado del carril C (7-dic-2026, rama `feat/core-v2`).** El núcleo ya tiene las seis piezas (kinds 10 a 15; semántica
en 01 §3.1, decisiones D36 a D39): `Spec`, límites (`maxPulse`), simulador, lint, blob `formatVersion = 2` (solo cuando la
netlist usa una pieza nueva; los guardados v1 se leen y se reescriben igual), oráculo, goldens G15 a G21 y `v2_kinds`,
pruebas y mutantes M101 a M129 (CI: 125 muertos, 4 equivalentes, 0 supervivientes). La rama `feat/v0.3-core-v2` las
lleva al plugin como 0.3.0 (`/logic add edge|pulse|counter|random|dlatch|bit`, adelantadas de la 0.4 a la 0.3 porque
el carril C acabó antes). Falta la decisión del dueño sobre D37 y D39.

### 6.1 Desbloqueo en Tier 0 (regla del dueño)

- **Hoy** (commit `db08d62`; el encargo hablaba de Tier 1 y 50 de mineral, pero eso ya no es así): hay un hito
  "Satisfactory Logic" (Tier 0, 10 de mineral de hierro) y el interruptor de energía cuesta 1 de mineral de hierro.
  `GetHubSchematicsForTier` está en `FGSchematicManager.h:215` (no en la 213) y devuelve hitos y tutoriales.
- **Un hito nuevo por versión**, como en la columna de la tabla, en vez de ampliar el mismo: las recetas
  desbloqueadas se guardan en la partida (`FGRecipeManager.h:179` `mAvailableRecipes`, SaveGame), así que una
  receta añadida a un hito ya comprado probablemente no llegue a las partidas existentes. Por probar.
- **Equilibrio.** Estos edificios pasan a estar disponibles antes y casi gratis. No he comprobado en qué tier se
  desbloquea cada uno en vanilla: hay que confirmarlo en el juego.
- **Rutas comprobadas.** Las rutas de receta y de objeto salen del índice IoStore del servidor
  (`tools/game_index/object-paths-CL523335.txt`), y CI (`scripts/check_contentlib_paths.py`) falla si un JSON de
  ContentLib apunta a algo que no existe o no está en CRLF. Ojo: no todas siguen el patrón. Las estaciones de tren,
  andenes y señales están en `/Game/FactoryGame/Buildable/Factory/Train/...`, y las puertas en
  `/Game/FactoryGame/Recipes/Buildings/Walls/`. Tras cada actualización del juego se regenera la lista
  (`tools/game_index/README.md`). La prueba de cada versión sigue incluyendo mirar en el log del servidor que
  ContentLib aplica los parches y que el hito de Tier 0 se ve bien durante el tutorial.

## 7. Riesgos y pruebas

- **En Linux, en cada cambio:** núcleo (tests, propiedades, mutantes, oráculo y trazas doradas). Las piezas nuevas
  de la 0.4 entran con su traza dorada.
- **En CI:** compilación de servidor y cliente (única prueba del pegamento de Unreal).
- **En el servidor dedicado (sin interfaz):** líneas `[SATLOGIC] event=...` por cada sensor o actuador enlazado y
  cada escritura, más un comando `/logic selftest` que recorre los enlaces y dice cuáles han perdido su edificio.
  Además: guardar, recargar, rearrancar el servidor y probar la pausa automática.
- **Con cliente (el dueño):** ver que el divisor cambia de verdad, que las luces se replican, el multijugador con
  dos jugadores, y la puntería frente a la proximidad.
- **Lo que no debe romperse: las partidas de 0.1.** Reglas:
  - `FSlgBinding::Switch` (`TObjectPtr<AFGBuildableCircuitSwitch>`) se queda como está; los edificios nuevos van en
    un campo aparte (`Target`).
  - `ESlgSensorSource` y `ESlgBindingRole` solo crecen por el final.
  - `LogicSaveVersion` pasa a 2.
  - El blob del núcleo v2 tiene que leer el v1.
  - Una partida de 0.1 debe cargar en todas las versiones posteriores. **Al revés no:** la 0.1 se congela si
    encuentra un blob más nuevo. La actualización es de un solo sentido y debe avisarse en las notas de versión.
- **Otros riesgos:**
  - La latencia de 1 s de las estadísticas de energía.
  - Qué índice corresponde a cada salida del divisor.
  - Que los efectos de los setters no se ven en el SDK, que solo tiene stubs.
  - Que quitar el mod deja el estado vanilla tal y como lo dejó (interruptores, standby, reglas).
  - Que el servidor de producción no se puede usar para trabajos pesados: las pruebas, en una partida aparte.

## Decisiones que necesita el dueño

1. ~~¿Trenes, drones y estaciones también en Tier 0?~~ **Decidido (7-dic): sí, todo en Tier 0**, aunque cambie la
   progresión del juego.
2. ¿Un hito nuevo por versión (lo que recomiendo) o un solo hito ampliado, si la prueba demuestra que funciona?
3. ¿Seleccionar edificios por proximidad (fiable) o esperar a validar la puntería en el servidor dedicado?
4. ¿Aceptas que la 1.0 son 80–125 h y que en 48 h se llega a una 0.6?
5. ¿Los edificios propios con assets se hacen en tu PC, o probamos primero el editor bajo Wine en CI?
6. ¿Quién puede usar `/logic`: todos, los dueños de cada circuito o solo los administradores?
7. ¿Opción de configuración para volver a los costes vanilla?
