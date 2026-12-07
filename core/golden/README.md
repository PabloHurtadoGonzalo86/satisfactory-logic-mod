# Trazas doradas (`semanticsVersion = 1`)

Todo lo que hay aquí lo emite el oráculo (`tools/oracle/`), no el núcleo C++. Se regenera con

```
python3 -I tools/oracle/make_goldens.py            # escribe
python3 -I tools/oracle/make_goldens.py --check    # solo compara con el disco
```

y se revisa contra el texto de la spec con `python3 -I -m unittest` en `tools/oracle`. Según 03 §5, estos
ficheros solo cambian en commits que también tocan `docs/spec/`. 02 §6.5 pide un directorio por
`semanticsVersion`; mientras haya una sola, viven todos aquí.

**`formatVersion` 2 (núcleo v2, 02 §6.5).** El catálogo v2 (01 §3.1: `Edge`, `Pulse`, `Counter`, `Random`,
`DLatch` y `Bit`, kinds 10 a 15) no cambia `semanticsVersion`, así que sus goldens también son planos y
viven aquí. Solo cambia el contenedor del blob: `encode` escribe la versión más baja que representa la
netlist, de modo que `lat_not.slgc` (G7) y `all_kinds.slgc` siguen siendo blobs v1, byte a byte los de
antes (son los fixtures de "v1 se sigue leyendo"), y `v2_kinds.slgc` es el único blob v2. Al decodificar,
un kind de 10 a 15 en un blob v1 y un blob v2 sin ninguno son `FormatCorrupt`; `formatVersion > 2` o
`semanticsVersion > 1`, `FormatTooNew`.

Formato de texto (03 §4), tal como lo fija el oráculo; cada punto donde la spec era ambigua está
razonado en `docs/spec/ambiguities.md`:

- Los ficheros no llevan comentarios ni tabuladores, usan `\n` y terminan en `\n`.
- `ticks n` da **n+1 filas** (`τ = 0..n`): la fila `n` muestra el estado tras el último paso.
- Los valores son enteros decimales (`15`, no `F`); la huella son 16 dígitos hexadecimales en mayúsculas.
- `row` es una sola línea con `|` literal; las secciones vacías se escriben igual (`in |`, `cmd |`).
- `st` lista solo los componentes con estado (no `const` ni `sensor`): `s`, `[f1,f2,…]` (Delay),
  `q/p` (Toggle y Edge; un `Edge` recién creado sale `0/2`), `c` (Clock), `c/p` (Pulse), `c/a/b` (Counter),
  el `s` de 64 bits en decimal (Random) y el entero (DLatch, Bit).
- `op` y `m` se escriben con nombre (`and|or|xor`, `compare|subtract`, `rising|falling|both` en `edge`,
  `clamp|wrap` en `counter`); el oráculo acepta también los códigos 0, 1, 2. En `counter`, `n` es el
  máximo `M`; `pulse` y `bit` usan `n`; `random` y `dlatch` solo admiten `seed` (el del `random`, de 0 a
  65535).
- `e <τ> add c <id> <kind> …` lleva el id explícito (el oráculo acepta también `add c <kind> …`); todas
  las líneas `e` de un mismo `τ` forman un único lote atómico, en orden de línea, y se aplican antes que
  las líneas `i` de ese `τ`.

| Golden | Ficheros | Origen | Qué fija |
|---|---|---|---|
| G1 `lat_not` | `.lnet .lscn .ltrace` | 02 §6.4 | sensor → NOT → actuador; las cinco huellas de la tabla |
| G7 | `lat_not.slgc` | 02 §6.4 | blob de G1 (`hostStepMicros = 100000`, `tick = 0`): 95 bytes, cola `3D144EE313AE954F`, `structureHash` `84C3FB7A3ACB833C` |
| G2 `ring3`, `ring3_zero` | `.lnet .lscn .ltrace` | 01 §9.1 | anillo de 3 NOT con semillas `(F,0,F)` (periodo 6) y `(0,0,0)` (periodo 2) |
| G3 `and_delay2` | `.lnet .lscn .ltrace` | 01 §9.2 | dos sensores → AND → `Delay(2)` → actuador; W = 4 filas |
| G4 `latch_both`, `latch_pulse` | `.lnet .lscn .ltrace` | 01 §9.3 | `Latch` nativo (id 5) frente a dos NOR cruzadas (ids 3 y 4) |
| G5 `ring2` | `.lnet .lscn .ltrace` | 03 §4 | doble búfer: `X1 = (F,F)`; el control en sitio no es un golden |
| G6 `wired9` | `.lnet .lscn .ltrace` | 03 §4 | dos `Const(9)` en un actuador: `o = 9`, no 15 |
| G8 `toggle_new_high` | `.lnet .lscn .ltrace` | 01 §6.2 | `Toggle` creado y cableado en el mismo lote a una red alta: no conmuta |
| G9 `toggle_edit_connect` | `.lnet .lscn .ltrace` | 01 §6.2 | `Toggle` cableado después: conmuta una vez (fila 4) |
| G10 `clock6_3` | `.lnet .lscn .ltrace` | 03 §4 | `Clock(6,3)`: `c = 0..5`; el actuador (id 2) ve la salida un tick después |
| G11 `burst3` | `.lnet .lscn .ltrace` | 02 §7.2 | traza del núcleo de la ráfaga: muestras `(15,15)`, `(15,0)`, `(15,0)` |
| G11 `burst3.lburst`, `burst3_single.lburst` | texto | 02 §7.2 | llamada de 3 pasos y tres llamadas de 1 paso; `changes` esperado |
| G12 `pacer.lpacer` | texto | 02 §7.3 | `dt = 250000, 30000, 530000` → 2, 0, 4 pasos, 2 descartados, `acc = 10000` |
| G13 `chain3` | `.lnet .lscn .ltrace` | 01 §8 | cota alcanzada: `X2 ≠ z`, `X3 = z` |
| G14 `mergeloop`, `mergeloop_e9` | `.lnet .lscn .ltrace` | 01 §5 | lazo creado por fusión: periodo 2 con `e = 0`; `B = 0` fijo y `C = 15, 9, 9…` con `e = 9` |
| extra `all_kinds` | `.lnet .lscn .ltrace`, `all_kinds.slgc` | oráculo (no está en 03 §4) | los 9 kinds, `Compare` con `A = B`, `Subtract`, `Xor`, todas las ediciones (`add c`, `rep c`, `del c`, `add w`, `del w`); el blob a `tick = 8` lleva `Delay(3)` con `[0,0,15]`, `Toggle` `0/1`, `Clock` con `c = 3` y `nextId = 16` con 14 componentes. Las filas 1 a 5 se derivaron a mano (ver `test_oracle.py`). Motivo: `docs/spec/ambiguities.md` C1 |
| G15 `edge_modes` | `.lnet .lscn .ltrace` | 01 §3.1 | sensor 1 → `Edge` `Rising` (2), `Falling` (3) y `Both` (4), actuador 5 en la salida de 4; `e = 0,0,15,15,0,0,9,0,15,15,15,0,0` (`ticks 12`): `Rising` da 15 en las filas 3, 7 y 9, `Falling` en 5, 8 y 12 y `Both` en todas esas; el actuador las repite una fila después (4, 6, 8, 9 y 10; la de la fila 12 caería en la 13, fuera de la traza) |
| G16 `edge_first_tick` | `.lnet .lscn .ltrace` | 01 §6.2 | `Const(15)` (1) y `Const(0)` (2); el lote de `τ = 1` crea 3 a 5 cableados a 1, 6 a 8 cableados a 2 y 9 a 11 sin cable (`Rising`, `Falling`, `Both` en cada grupo), todos `0/2`, y ninguno da pulso; 9 a 11 se cablean a 1 en `τ = 3` y solo `Rising` (9) y `Both` (11) dan 15, en la fila 4 |
| G17 `pulse3` | `.lnet .lscn .ltrace` | 01 §3.1 | sensor 1 → `Pulse(3)` (2) → actuador 3: entrada de una fila (`τ = 1`) da las filas 2 a 4 en alto; entrada sostenida de `τ = 7` a 12, las filas 8 a 10; flancos en `τ = 15` y 17 (redisparo), las filas 16 a 20 |
| G18 `counter_modes` | `.lnet .lscn .ltrace` | 01 §3.1 | sensores sube (1), baja (2) y reinicio (3) → `Counter(3, Clamp)` (4) y `Counter(3, Wrap)` (5): bajar de 0 (fila 2: 0 y 3), subir hasta `M` y más allá (satura en 3; da la vuelta a 0 en la fila 14), subida simultánea de los dos pines en `τ = 7` (se anula), reinicio alto de `τ = 17` a 19 con una subida en 18 que se pierde, y soltarlo en 20 con la subida aún alta no cuenta; la subida de `τ = 23` vuelve a contar |
| G19 `random_seq` | `.lnet .lscn .ltrace` | 01 §3.1 | `Random` (1, seed 0) con `Const(15)` (2) en `u0` y actuador 4 en su salida: el `cmd` de las filas 1 a 16 es el vector `14, 5, 4, 13, 9, 1, 6, 12, 0, 3, 10, 7, 15, 2, 8, 13`; `Random` 3 sin cable mantiene `s`; `Random` 6 avanza solo tras las filas con el sensor 5 veraz (3, 4, 8 con 1, 9 con 9 y 13) |
| G20 `dlatch_reg` | `.lnet .lscn .ltrace` | 01 §3.1 | sensores D (1) y E (2) → `DLatch` (3) → actuador 4: sigue a D mientras E (`q = 5, 9, 4`; el 9 sale 9), mantiene con E = 0 aunque D cambie y, cuando D y E cambian en la misma fila, toma la D de esa fila al abrir (`τ = 7`, `q = 3`) y mantiene al cerrar (`τ = 8`, sigue en 3, no 11) |
| G21 `bit_split` | `.lnet .lscn .ltrace` | 01 §3.1 | sensor 1 → `Bit(0)` a `Bit(3)` (2 a 5); `e = τ` en las filas 0 a 15 (`ticks 16`): la fila `τ + 1` muestra los bits de `τ` |
| extra `v2_kinds` | `.lnet .lscn .ltrace`, `v2_kinds.slgc` | oráculo (03 §4) | los 15 kinds y todas las ediciones sobre los nuevos: `rep c` del `Random` 13 en `τ = 3` (su `s` vuelve al de la fila 0), `rep c` del `Edge` 10 en `τ = 4` (vuelve a `0/2`), `add c` y `add w` de un `Bit` (19), `del w` y `add w` del `DLatch` 14, `del c` del segundo `Counter` (18) y `add c` del `Edge` 20 en `τ = 10`. El blob, `formatVersion = 2`, `hostStepMicros = 100000` y `tick = 10` (el del lote que crea el `Edge` 20, `0/2`), lleva el `Pulse(300)` 11 con `c = 295` (bytes `27 01`), el `Counter` 12 con `3/1/0` (`a ≠ b`) y el `Random` 13 tras siete avances; `nextId = 21` con 19 componentes |

## Formatos del oráculo fuera de 03 §4

G11 y G12 no caben en `lnet/lscn/ltrace` (Level/Pulse, `changes` y el acumulador son del anfitrión), así
que el oráculo define dos formatos de texto mínimos. Las líneas después de `|` son lo esperado y las
regenera el oráculo.

```
lburst 1
net burst3.lnet
sensor 1 level                 # level | pulse
sensor 2 pulse
call 3 offer 1=15 2=15 | changes 3:0>15      # call <pasos> offer <id>=<lectura> … | changes <id>:<confirmado>><final> …
end tick 3 h=6C3AEAE8B44B71F0                # tick final y stateHash

lpacer 1
step 100000 max 4
call 250000 0 | steps 2 dropped 0 paused 0 acc 50000     # call <dt> <en pausa 0|1> | acumulados tras la llamada
```

En `lburst` el anfitrión confirma todos los cambios al terminar cada llamada; un `Level` sin lectura en una
llamada conserva la última, un `Pulse` sin lectura vale 0. El modelo no cubre sensores sin resolver, la
guarda de asentamiento, `resync` ni el blob del `FrameDriver`.
