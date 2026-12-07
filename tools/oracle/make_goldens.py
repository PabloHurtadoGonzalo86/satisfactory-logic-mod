#!/usr/bin/env python3
"""Genera core/golden/ con el oraculo (G1..G21 y los extra). `--check` solo compara con lo que hay en disco.

    python3 -I tools/oracle/make_goldens.py [--check]

Los textos de entrada (lnet, lscn) estan aqui, a mano; las trazas, el blob y los ficheros
de anfitrion los emite el oraculo y se revisan contra el texto de la spec en test_oracle.py.
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import oracle  # noqa: E402

GOLDEN_DIR = os.path.normpath(os.path.join(HERE, "..", "..", "core", "golden"))
NOT_SEED_15 = "gate op=or inv=1 k=1 seed=15"
NOT_SEED_0 = "gate op=or inv=1 k=1 seed=0"

LAT_NOT_NET = f"""lnet 1
c 1 sensor
c 2 {NOT_SEED_15}
c 3 actuator
w 1.o 2.0
w 2.o 3.0
"""

RING3_NET = f"""lnet 1
c 1 {NOT_SEED_15}
c 2 {NOT_SEED_0}
c 3 {NOT_SEED_15}
w 3.o 1.0
w 1.o 2.0
w 2.o 3.0
"""

RING3_ZERO_NET = f"""lnet 1
c 1 {NOT_SEED_0}
c 2 {NOT_SEED_0}
c 3 {NOT_SEED_0}
w 3.o 1.0
w 1.o 2.0
w 2.o 3.0
"""

LATCH_NET = f"""lnet 1
c 1 sensor
c 2 sensor
c 3 gate op=or inv=1 k=2 seed=0
c 4 gate op=or inv=1 k=2 seed=15
c 5 latch seed=0
w 2.o 3.0
w 4.o 3.1
w 1.o 4.0
w 3.o 4.1
w 1.o 5.0
w 2.o 5.1
"""

MERGELOOP_NET = f"""lnet 1
c 1 sensor
c 2 {NOT_SEED_15}
c 3 actuator
w 1.o 2.0
w 3.0 1.o
w 3.0 2.o
"""

BURST_NET = """lnet 1
c 1 sensor
c 2 sensor
c 3 actuator
c 4 actuator
w 1.o 3.0
w 2.o 4.0
"""

ALL_KINDS_NET = f"""lnet 1
c 1 sensor
c 2 sensor
c 3 const v=5
c 4 gate op=xor inv=0 k=3
c 5 gate op=and inv=1 k=2 seed=15
c 6 delay d=3
c 7 cmp m=compare
c 8 cmp m=subtract
c 9 latch
c 10 toggle seed=0
c 11 clock p=7 h=3 seed=2
c 12 actuator
c 13 actuator
w 1.o 4.0
w 2.o 4.1
w 3.o 4.2
w 1.o 5.0
w 2.o 5.1
w 4.o 6.0
w 1.o 7.0
w 3.o 7.1
w 1.o 8.0
w 2.o 8.1
w 7.o 9.0
w 2.o 9.1
w 2.o 10.0
w 6.o 12.0
w 8.o 13.0
w 11.o 13.0
"""

ALL_KINDS_SCN = """lscn 1
ticks 12
i 0 1=0 2=0
i 1 1=9 2=3
i 3 1=15
i 4 2=0
i 6 2=15
i 8 1=5 2=1
e 5 add c 14 actuator
e 5 add w 9.o 14.0
e 6 add c 15 const v=3
e 7 del c 15
e 7 rep c 5 gate op=or inv=0 k=2 seed=0
e 9 del w 11.o 13.0
e 10 del c 12
"""

# ---- core v2 catalog (03 section 4, G15..G21 and the extra v2_kinds)

# G15: e = 0,0,15,15,0,0,9,0,15,15,15,0,0 in rows 0..12.
EDGE_MODES_NET = """lnet 1
c 1 sensor
c 2 edge m=rising
c 3 edge m=falling
c 4 edge m=both
c 5 actuator
w 1.o 2.0
w 1.o 3.0
w 1.o 4.0
w 4.o 5.0
"""

EDGE_MODES_SCN = """lscn 1
ticks 12
i 0 1=0
i 2 1=15
i 4 1=0
i 6 1=9
i 7 1=0
i 8 1=15
i 11 1=0
"""

# G16: one batch at tau 1 creates 3..5 on the high net, 6..8 on the low net and 9..11 unwired
# (Rising, Falling, Both in each group); 9..11 are wired to the high net at tau 3.
EDGE_FIRST_TICK_SCN = """lscn 1
ticks 6
e 1 add c 3 edge m=rising
e 1 add c 4 edge m=falling
e 1 add c 5 edge m=both
e 1 add c 6 edge m=rising
e 1 add c 7 edge m=falling
e 1 add c 8 edge m=both
e 1 add c 9 edge m=rising
e 1 add c 10 edge m=falling
e 1 add c 11 edge m=both
e 1 add w 1.o 3.0
e 1 add w 1.o 4.0
e 1 add w 1.o 5.0
e 1 add w 2.o 6.0
e 1 add w 2.o 7.0
e 1 add w 2.o 8.0
e 3 add w 1.o 9.0
e 3 add w 1.o 10.0
e 3 add w 1.o 11.0
"""

# G17: a one-row input pulse (tau 1), a sustained high input (tau 7..12) and a retrigger (tau 15 and 17).
PULSE3_SCN = """lscn 1
ticks 22
i 0 1=0
i 1 1=15
i 2 1=0
i 7 1=15
i 13 1=0
i 15 1=15
i 16 1=0
i 17 1=15
i 18 1=0
"""

COUNTER_MODES_NET = """lnet 1
c 1 sensor
c 2 sensor
c 3 sensor
c 4 counter n=3 m=clamp
c 5 counter n=3 m=wrap
w 1.o 4.0
w 2.o 4.1
w 3.o 4.2
w 1.o 5.0
w 2.o 5.1
w 3.o 5.2
"""

# G18: down from 0 (tau 1), up x3 to M (3, 5, 9; simultaneous up and down at 7), past M (11, 13, 15),
# reset high from tau 17 to 19 with an up edge at 18 that is lost, released at 20 with up still high
# (does not count), then a normal up at 23.
COUNTER_MODES_SCN = """lscn 1
ticks 25
i 0 1=0 2=0 3=0
i 1 2=15
i 2 2=0
i 3 1=15
i 4 1=0
i 5 1=15
i 6 1=0
i 7 1=15 2=15
i 8 1=0 2=0
i 9 1=15
i 10 1=0
i 11 1=15
i 12 1=0
i 13 1=15
i 14 1=0
i 15 1=15
i 16 1=0
i 17 3=15
i 18 1=15
i 20 3=0
i 22 1=0
i 23 1=15
i 24 1=0
"""

RANDOM_SEQ_NET = """lnet 1
c 1 random seed=0
c 2 const v=15
c 3 random seed=0
c 4 actuator
c 5 sensor
c 6 random seed=0
w 2.o 1.0
w 1.o 4.0
w 5.o 6.0
"""

# G19: sensor 5 is truthy in tau 3, 4, 8 (value 1), 9 (value 9) and 13.
RANDOM_SEQ_SCN = """lscn 1
ticks 16
i 0 5=0
i 3 5=15
i 5 5=0
i 8 5=1
i 9 5=9
i 10 5=0
i 13 5=15
i 14 5=0
"""

DLATCH_REG_NET = """lnet 1
c 1 sensor
c 2 sensor
c 3 dlatch
c 4 actuator
w 1.o 3.0
w 2.o 3.1
w 3.o 4.0
"""

# G20: D (1) and E (2). E opens at tau 1, D = 9 at 2 and 4 at 3, E closes at 4, D moves while closed,
# then D and E change in the same row: opening at 7 (takes D = 3) and closing at 8 (keeps 3, not 11).
DLATCH_REG_SCN = """lscn 1
ticks 11
i 0 1=5 2=0
i 1 2=15
i 2 1=9
i 3 1=4
i 4 2=0
i 5 1=12
i 6 1=7
i 7 1=3 2=15
i 8 1=11 2=0
"""

BIT_SPLIT_NET = """lnet 1
c 1 sensor
c 2 bit n=0
c 3 bit n=1
c 4 bit n=2
c 5 bit n=3
w 1.o 2.0
w 1.o 3.0
w 1.o 4.0
w 1.o 5.0
"""

BIT_SPLIT_SCN = "lscn 1\nticks 16\n" + "".join("i %d 1=%d\n" % (tau, tau) for tau in range(16))

# Extra v2_kinds: the 15 kinds (18 is a second Counter, deleted at tau 7) and every edit on the new
# kinds. Its blob is taken at tick 10, the tau of the batch that creates Edge 20 (0/2).
V2_KINDS_NET = """lnet 1
c 1 sensor
c 2 sensor
c 3 const v=15
c 4 gate op=and inv=0 k=2
c 5 delay d=2
c 6 cmp m=subtract
c 7 latch
c 8 toggle
c 9 clock p=5 h=2 seed=1
c 10 edge m=rising
c 11 pulse n=300
c 12 counter n=5 m=wrap seed=3
c 13 random seed=7
c 14 dlatch
c 15 bit n=2
c 16 actuator
c 17 actuator
c 18 counter n=2 m=clamp seed=1
w 1.o 4.0
w 2.o 4.1
w 4.o 5.0
w 1.o 6.0
w 2.o 6.1
w 1.o 7.0
w 2.o 7.1
w 2.o 8.0
w 1.o 10.0
w 1.o 11.0
w 1.o 12.0
w 2.o 12.1
w 3.o 13.0
w 1.o 14.0
w 2.o 14.1
w 1.o 15.0
w 13.o 16.0
w 11.o 17.0
w 15.o 17.0
w 10.o 18.0
"""

V2_KINDS_SCN = """lscn 1
ticks 14
i 0 1=0 2=0
i 1 1=9
i 2 2=6
i 3 1=0
i 4 1=13 2=0
i 6 2=15
i 7 2=0
i 11 1=0 2=4
i 12 2=0
i 13 1=15
e 3 rep c 13 random seed=7
e 4 rep c 10 edge m=both
e 5 add c 19 bit n=0
e 5 add w 12.o 19.0
e 6 del w 1.o 14.0
e 6 add w 3.o 14.0
e 7 del c 18
e 10 add c 20 edge m=falling
e 10 add w 2.o 20.0
"""

# (nombre, texto lnet, texto lscn)
TRACE_GOLDENS = [
    ("lat_not", LAT_NOT_NET, "lscn 1\nticks 4\ni 0 1=0\ni 2 1=15\n"),
    ("ring3", RING3_NET, "lscn 1\nticks 6\n"),
    ("ring3_zero", RING3_ZERO_NET, "lscn 1\nticks 4\n"),
    ("and_delay2", """lnet 1
c 1 sensor
c 2 sensor
c 3 gate op=and inv=0 k=2
c 4 delay d=2
c 5 actuator
w 1.o 3.0
w 2.o 3.1
w 3.o 4.0
w 4.o 5.0
""", "lscn 1\nticks 8\ni 0 1=0 2=0\ni 1 1=9\ni 2 2=5\ni 4 1=0\ni 5 2=0\n"),
    ("latch_both", LATCH_NET, "lscn 1\nticks 9\ni 0 1=15 2=15\ni 3 1=0 2=0\n"),
    ("latch_pulse", LATCH_NET, "lscn 1\nticks 7\ni 1 1=15\ni 2 1=0\n"),
    ("ring2", f"""lnet 1
c 1 {NOT_SEED_0}
c 2 {NOT_SEED_0}
w 2.o 1.0
w 1.o 2.0
""", "lscn 1\nticks 4\n"),
    ("wired9", """lnet 1
c 1 const v=9
c 2 const v=9
c 3 actuator
w 1.o 3.0
w 2.o 3.0
""", "lscn 1\nticks 2\n"),
    ("toggle_new_high", "lnet 1\nc 1 const v=15\n",
     "lscn 1\nticks 4\ne 1 add c 2 toggle seed=0\ne 1 add w 1.o 2.0\n"),
    ("toggle_edit_connect", "lnet 1\nc 1 const v=15\n",
     "lscn 1\nticks 6\ne 1 add c 2 toggle seed=0\ne 3 add w 1.o 2.0\n"),
    ("clock6_3", "lnet 1\nc 1 clock p=6 h=3\nc 2 actuator\nw 1.o 2.0\n", "lscn 1\nticks 12\n"),
    ("burst3", BURST_NET, "lscn 1\nticks 3\ni 0 1=15 2=15\ni 1 2=0\n"),
    ("chain3", f"""lnet 1
c 1 sensor
c 2 {NOT_SEED_0}
c 3 {NOT_SEED_0}
c 4 {NOT_SEED_0}
w 1.o 2.0
w 2.o 3.0
w 3.o 4.0
""", "lscn 1\nticks 5\n"),
    ("mergeloop", MERGELOOP_NET, "lscn 1\nticks 6\n"),
    ("mergeloop_e9", MERGELOOP_NET, "lscn 1\nticks 6\ni 0 1=9\n"),
    ("all_kinds", ALL_KINDS_NET, ALL_KINDS_SCN),
    ("edge_modes", EDGE_MODES_NET, EDGE_MODES_SCN),
    ("edge_first_tick", "lnet 1\nc 1 const v=15\nc 2 const v=0\n", EDGE_FIRST_TICK_SCN),
    ("pulse3", "lnet 1\nc 1 sensor\nc 2 pulse n=3\nc 3 actuator\nw 1.o 2.0\nw 2.o 3.0\n", PULSE3_SCN),
    ("counter_modes", COUNTER_MODES_NET, COUNTER_MODES_SCN),
    ("random_seq", RANDOM_SEQ_NET, RANDOM_SEQ_SCN),
    ("dlatch_reg", DLATCH_REG_NET, DLATCH_REG_SCN),
    ("bit_split", BIT_SPLIT_NET, BIT_SPLIT_SCN),
    ("v2_kinds", V2_KINDS_NET, V2_KINDS_SCN),
]

# (golden de origen, fichero, hostStepMicros, tick del blob)
BLOB_GOLDENS = [("lat_not", "lat_not.slgc", 100000, 0), ("all_kinds", "all_kinds.slgc", 100000, 8),
                ("v2_kinds", "v2_kinds.slgc", 100000, 10)]

BURST_SKELETONS = [
    ("burst3", "lburst 1\nnet burst3.lnet\nsensor 1 level\nsensor 2 pulse\n"
               "call 3 offer 1=15 2=15\n"),
    ("burst3_single", "lburst 1\nnet burst3.lnet\nsensor 1 level\nsensor 2 pulse\n"
                      "call 1 offer 1=15 2=15\ncall 1 offer\ncall 1 offer\n"),
]

PACER_SKELETON = ("lpacer 1\nstep 100000 max 4\ncall 250000 0\ncall 30000 0\ncall 530000 0\n")


def generate():
    files = {}
    for name, net, scn in TRACE_GOLDENS:
        files[name + ".lnet"] = net.encode("ascii")
        files[name + ".lscn"] = scn.encode("ascii")
        files[name + ".ltrace"] = oracle.run_texts(net, scn).encode("ascii")
    sources = {n: (net, scn) for n, net, scn in TRACE_GOLDENS}
    for name, filename, step_micros, tick in BLOB_GOLDENS:
        net, scn = sources[name]
        sim = oracle.build_simulator(oracle.parse_lnet(net), host_step_micros=step_micros)
        oracle.run_scenario(sim, oracle.parse_lscn(scn), until=tick)
        files[filename] = sim.encode()
    nets = {n + ".lnet": t for n, t, _ in TRACE_GOLDENS}
    for name, skeleton in BURST_SKELETONS:
        files[name + ".lburst"] = oracle.regenerate_lburst(skeleton, nets.__getitem__).encode("ascii")
    files["pacer.lpacer"] = oracle.regenerate_lpacer(PACER_SKELETON).encode("ascii")
    return files


def main(argv):
    files = generate()
    if "--check" in argv:
        stale = []
        for name, data in sorted(files.items()):
            path = os.path.join(GOLDEN_DIR, name)
            try:
                with open(path, "rb") as handle:
                    current = handle.read()
            except OSError:
                current = None
            if current != data:
                stale.append(name)
        print("stale: %s" % (", ".join(stale) if stale else "none"))
        return 1 if stale else 0
    os.makedirs(GOLDEN_DIR, exist_ok=True)
    for name, data in sorted(files.items()):
        with open(os.path.join(GOLDEN_DIR, name), "wb") as handle:
            handle.write(data)
        print("wrote %s (%d bytes)" % (name, len(data)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
