# Satisfactory Logic

**English.** A mod for Satisfactory that lets your factory make its own decisions: sensors, gates, timers and controls,
joined with cables and set up in a window, in English or Spanish.
[Player guide](guia/guide-en.html) ·
[Download](https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod/releases/latest) ·
[About the project](https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod#readme).
The technical pages of this site are in Spanish only for now.

**Español.** Un mod para Satisfactory que hace que tu fábrica decida sola: sensores, puertas, tiempos y controles, unidos
con cables y ajustados en una ventana, en español o en inglés.
[Guía para jugadores](guia/guia-1.1.html) ·
[Descargar](https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod/releases/latest) ·
[Sobre el proyecto](https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod/blob/main/README.es.md).

## Por dónde empezar

| Si quieres… | Lee… |
| --- | --- |
| Saber qué está hecho y qué falta | [Estado del proyecto](estado.md) |
| Aprender la teoría desde cero (binario, puertas, memoria, relojes, máquinas de estado) | [Teoría](theory/README.md) |
| Ver cómo funciona exactamente el simulador | [Especificación](spec/01-semantica.md) |
| Saber por qué se decidió cada cosa | [Decisiones](decisions/0001-decisiones-iniciales.md) |
| Comprobar de dónde sale cada afirmación | [Investigación](research/README.md) |
| Ver qué errores encontró la revisión independiente de la teoría | [Revisión](review/theory-review-20261013.md) |

## Por qué otro mod de lógica

Ya existe **Circuitry** (195 480 descargas a 13-oct-2026), con puertas, latches y temporizadores. Este proyecto
apuesta por lo que no hemos encontrado en él, y que habrá que confirmar en el juego: un modelo de **tiempo discreto
determinista con retardo de propagación**, señales 0–15 como la fuerza de Redstone, licencia permisiva y una
documentación que explica la teoría completa con ejemplos comprobados por scripts. Los detalles y las fuentes están
en [Decisiones](decisions/0001-decisiones-iniciales.md) e [Investigación](research/prior-art.md).

## Cómo se comprueba lo que aquí se afirma

- Cada tabla, cifra y forma de onda de la teoría la **genera y re-comprueba un script** de Python (`check_*.py`).
- Los ejemplos y los valores de hash de la especificación se recalcularon de forma independiente a mano y por script.
- Las páginas de investigación se **generan** a partir de los datos originales (con veredictos de escépticos que
  intentaron refutarlas), y la CI falla si alguien las edita a mano.
- Lo que no está verificado se marca como **propuesta** o **sin verificar**; no se afirma nada del juego sin fuente.

## Aviso

Proyecto de aficionados, **no afiliado ni respaldado** por Coffee Stain Studios, Mojang, Microsoft ni Wube. Más
detalles, licencias y atribuciones en los [avisos de terceros](https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod/blob/main/THIRD_PARTY_NOTICES.md).
Parte del código y la documentación se ha escrito con ayuda de Claude (Anthropic).
