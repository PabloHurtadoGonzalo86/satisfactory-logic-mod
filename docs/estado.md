# Estado del proyecto

Última actualización: 8-dic-2026. Esta página se actualiza con cada hito; los detalles y las fuentes están en
las demás secciones de la web.

## Dónde estamos

| Fase | Qué es | Estado |
| --- | --- | --- |
| 0. Investigación | 7 temas con fuentes primarias, 78 veredictos de escépticos independientes (46 confirmados, 31 parcialmente correctos, 0 refutados, 1 no verificable) y un crítico de huecos | **Hecha**: [Investigación](research/README.md) |
| 1. Teoría | 7 documentos en español, de binario y hexadecimal a máquinas de estado; cada cifra la genera y comprueba un script | **Hecha y revisada**: una revisión independiente halló 22 problemas de prosa y se corrigieron ([revisión](review/theory-review-20261013.md)) |
| 2. Especificación del núcleo | Semántica, API, plan de pruebas y decisiones; tres arquitectos propusieron, dos jueces puntuaron | **Hecha**: [especificación](spec/01-semantica.md) |
| 3. Núcleo del simulador (C++ sin Unreal) | Implementación, oráculo independiente en Python, tests, mutantes y revisiones | **Hecho y en revisión**: núcleo, capa del anfitrión, pruebas de propiedades, trazas doradas, mutantes y oráculo coinciden; las 29 ambigüedades que halló el oráculo están arbitradas ([ambigüedades](spec/ambiguities.md)) |
| 4. Prueba mínima en el PC del propietario | Qué puede y qué no puede hacer un mod en el juego (tipo de cable, gancho de tick, edificio nativo en servidor Linux) | **Compila en CI** (7-dic-2026): el plugin se compila y empaqueta para Windows y para el servidor Linux en GitHub Actions con el motor de CSS, Wine y MSVC ([compilar en CI](spike/03-compilar-en-ci.md)). Lo que falta es la prueba dentro del juego, que se hace con la 0.1 de la fase 5 |
| 5. Adaptador de Unreal | Subsistema de servidor, sensores y actuadores, edificios | **0.4 instalada en el servidor (8-dic-2026, 08:26 UTC); 0.5 (logística) compilándose; 0.6 (escalas, plantillas, permisos, sumidero, ascensor) y 0.7 (puertas, recetas, aviso nuclear, sin access transformers) compilándose; 0.8 (panel en pantalla con `/logic ui`) escrita y por compilar; sin probar en el juego.** La 0.4 cargó con 19 parches de receta y 3/3 hitos de Tier 0. Antes, la 0.2 (7-dic-2026): plugin `SatisfactoryLogic` con el núcleo, el tick de fábrica, el guardado y el comando `/logic`; entradas y salidas son interruptores de energía vanilla, y un hito de Tier 0 (10 de mineral de hierro) desbloquea el interruptor a 1 de mineral ([README del plugin](https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod/tree/main/mod/SatisfactoryLogic)). La **0.2** (sensores de fábrica con umbrales, divisor inteligente, standby, luces) compila en CI y está instalada en el servidor desde el 7-dic-2026 (21:55 UTC): el log muestra la versión 0.2.0, el comando `/logic`, 12/12 parches de receta y 2/2 hitos de ContentLib, y el monitor del servidor los dos hitos de Tier 0 con sus precios en mineral de hierro. Las rutas de receta de ContentLib están comprobadas en el índice del juego y la CI las revisa. Plan hasta la 1.0 en la [hoja de ruta](roadmap.md). La **0.3** (rama `feat/v0.3-core-v2`: las seis piezas del núcleo v2 en `/logic add`) se está compilando; no está instalada. La **0.4** (rama `feat/v0.4-energy`, sobre la 0.3: carga de baterías, carga del circuito, fusible y su rearme, caudal y válvula de 0 a 15, día y hora, el valor en un cartel, más un hito de Tier 0 con batería, interruptor de prioridad, válvula, bomba y carteles) también se está compilando; no está instalada. Falta la prueba del propietario en el juego |
| 6. Publicación | Mod en ficsit.app con declaración de uso de IA | Pendiente de las fases 4 y 5. La **web y el repositorio ya son públicos** desde el 13-oct-2026. Aparte, el 7-dic-2026 se publicó el mod hermano [Circuitry: Iron Ore Recipes](https://ficsit.app/mod/CircuitryIronOre) (`packs/CircuitryIronOre`), que no forma parte de este simulador |

## Qué se puede verificar aquí y qué no

- **Aquí, de forma automática:** el núcleo sin Unreal (tests, propiedades, mutantes, hashes dorados, comparación
  con un oráculo escrito aparte) y la teoría (scripts). Se ejecutan en CI en cada cambio.
- **Solo en el PC del propietario:** compilar y empaquetar con el motor de Unreal (acceso restringido) y probar
  dentro del juego. "0 avisos" se refiere a nuestro código: el SDK de Satisfactory emite avisos que no controlamos.

## Decisiones tomadas y abiertas

Las decisiones del propietario están en [Decisiones del proyecto](decisions/0001-decisiones-iniciales.md). El diseño
del núcleo ya aplica valores por defecto a cinco puntos que conviene que el propietario confirme
([Decisiones del diseño](spec/04-decisiones.md)); el arbitraje de las ambigüedades añadió D28 a D35 (clasificación de
estados, orden de `decode`, ids de un lote y política del `FrameDriver`), con D31 a D35 también por confirmar:

| Id | Punto | Valor por defecto aplicado |
| --- | --- | --- |
| D04 | Qué domina en el latch nativo si S y R valen a la vez | Gana R (reinicio) |
| D09 | Valor canónico de "verdadero" | 15 |
| D13 | Duración del paso lógico y tope de pasos por llamada | 100 ms y 4 pasos (a medir en un servidor real) |
| D16 | Guarda contra el transitorio tras editar un circuito | Activa |
| D23 | Cómo llamar al diseño en público | "Diseño desde cero", sin afirmar "clean-room" |

## Qué sigue

1. Prueba del propietario en el juego con la 0.4 (ya en el servidor, con su paquete para el PC en el SFTP): lo
   básico, `look`/`name` en el servidor dedicado, el ejemplo de los 8 generadores, la energía, las válvulas, el reloj
   y los carteles.
2. Corregir lo que salga de esa prueba.
3. La 0.5 (logística: trenes, andenes, desvíos, señales, camiones, drones y depósito dimensional) se instala solo
   cuando el propietario lo diga, con su prueba: un andén que solo descarga si hay sitio.
4. La 0.6 (escala, plantillas, permisos, sumidero y ascensor) y la 0.7 (puertas, recetas y aviso nuclear) se
   compilan en CI y se instalan solo cuando el propietario lo diga.
5. Seguir la [hoja de ruta](roadmap.md): la 0.8 (panel en pantalla) está escrita; quedan 0.9 (edificios lógicos) y 1.0. El lote «con
   access transformers» se hizo sin ellos en la 0.7; el cartel de píxeles y los totales de grupo quedan fuera.
6. Publicar en ficsit.app ([lista y textos](publicar-ficsit-app.md)) con la declaración de uso de IA cuando la prueba salga bien.
