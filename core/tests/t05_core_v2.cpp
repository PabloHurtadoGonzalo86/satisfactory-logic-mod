// T5, T10 and T12 for the core v2 catalog (01 section 3.1; 02 sections 6.1 and 6.5), on both engines:
//  - every new kind against a closed form written apart from the interpreters, over every state of the small domains
//    and the inputs 0, 1, 9 and 15: Edge in its three modes, Pulse(n) for n <= 6 (one step and whole input
//    sequences), Counter(M, w) for M <= 4 in both modes, DLatch (16^2), Bit(n) (16 x 4);
//  - Random: the fixed vector of 01 section 3.1 (state and outputs), that it holds while u0 is 0, that two ids give two
//    sequences, that replacing it restarts the sequence of its id, and that saving and loading replays it exactly;
//  - formatVersion: a netlist is written as v1 until it holds a core v2 kind and goes back to v1 when the last one leaves;
//    a v1 blob (G7) is read and written back byte for byte.
// Not claimed: statistical quality of the Random; Pulse(n) beyond 6 or Counter(M) beyond 4 outside the random properties.
#include <string>
#include <vector>

#include "blob.hpp"
#include "engine.hpp"
#include "spec_examples.hpp"
#include "testkit.hpp"

namespace slgt {

namespace {

constexpr unsigned kInputs[4] = {0, 1, 9, 15};

std::vector<std::uint8_t> stateOf(const Engine& e, ComponentId id) {
  BlobData d;
  if (!parseBlob(e.encode(), d)) return {0xDE, 0xAD, 0xBE, 0xEF};
  for (const BlobComp& c : d.comps) {
    if (c.id == id) return c.state;
  }
  return {0xDE, 0xAD};
}

std::string bytesText(const std::vector<std::uint8_t>& v) {
  std::string s = "[";
  for (std::size_t i = 0; i < v.size(); ++i) s += cat(i == 0 ? "" : ",", static_cast<unsigned>(v[i]));
  return s + "]";
}

// One component under test (id 10) with its input j fed by sensor j + 1 and its output read by actuator 11.
struct Rig {
  std::unique_ptr<Engine> e;
  BlobData base;
};

bool makeRig(const EngineFactory& f, const Spec& s, Rig& rig, std::string& err) {
  Model m;
  const unsigned n = inputCount(s);
  for (unsigned j = 0; j < n; ++j) m.comps.push_back(CompDef{j + 1, specSensor(), 0});
  m.comps.push_back(CompDef{10, s, 0});
  m.comps.push_back(CompDef{11, specActuator(), 0});
  for (unsigned j = 0; j < n; ++j) m.wires.push_back(makeWire(outPin(j + 1), inPin(10, j)));
  m.wires.push_back(makeWire(outPin(10), inPin(11, 0)));
  m.sortAndNormalize();
  rig.e = makeEngine(f, m, err);
  if (rig.e == nullptr) return false;
  if (!parseBlob(rig.e->encode(), rig.base)) {
    err = "the engine's own blob does not parse";
    return false;
  }
  return true;
}

// From state `st` with the given inputs, one step: the actuator then holds the output of `st` (the kind is Moore) and
// the component holds its next state. "" when both match.
std::string stepFrom(Rig& rig, const std::vector<std::uint8_t>& st, const std::vector<Signal>& in, unsigned wantOut,
                     const std::vector<std::uint8_t>& wantNext) {
  BlobData d = rig.base;
  for (BlobComp& c : d.comps) {
    if (c.id == 10) c.state = st;
  }
  if (injectState(*rig.e, d) != Status::Ok) return cat("the legal state ", bytesText(st), " was rejected by decode");
  if (rig.e->step(in) != Status::Ok) return "step rejected a well-formed frame";
  const std::vector<std::uint8_t> next = stateOf(*rig.e, 10);
  const std::vector<std::uint8_t> out = stateOf(*rig.e, 11);
  std::string inText;
  for (Signal v : in) inText += cat(" ", static_cast<unsigned>(v));
  if (out.size() != 1 || out[0] != wantOut) {
    return cat("from ", bytesText(st), " the output is ", bytesText(out), ", want ", wantOut);
  }
  if (next != wantNext) return cat("from ", bytesText(st), " with inputs", inText, " the next state is ", bytesText(next), ", want ", bytesText(wantNext));
  return "";
}

// ---- Edge -----------------------------------------------------------------------------------------------------------

void checkEdge(Ctx& ctx, const EngineFactory& f) {
  for (unsigned mode = 0; mode < 3; ++mode) {
    Rig rig;
    std::string err;
    if (!makeRig(f, specEdge(static_cast<EdgeMode>(mode)), rig, err)) {
      SLG_FAIL(ctx, err);
      return;
    }
    const bool seesRise = mode != 1;
    const bool seesFall = mode != 0;
    for (unsigned q : {0U, 15U}) {
      for (unsigned p = 0; p < 3; ++p) {
        for (unsigned in : kInputs) {
          const unsigned level = in > 0 ? 1U : 0U;
          // a rise is a sample of 0 followed by a high one, a fall the converse; p = 2 is no sample at all
          const bool rise = p == 0 && level == 1;
          const bool fall = p == 1 && level == 0;
          const bool pulse = (seesRise && rise) || (seesFall && fall);
          const std::string why = stepFrom(rig, {u8(q), u8(p)}, {u8(in)}, q, {u8(pulse ? 15U : 0U), u8(level)});
          if (!why.empty()) {
            SLG_FAIL(ctx, cat("Edge mode ", mode, ": ", why));
            return;
          }
        }
      }
    }
  }
}

// ---- Pulse ----------------------------------------------------------------------------------------------------------

void checkPulse(Ctx& ctx, const EngineFactory& f) {
  for (unsigned n = 1; n <= 6; ++n) {
    Rig rig;
    std::string err;
    if (!makeRig(f, specPulse(n), rig, err)) {
      SLG_FAIL(ctx, err);
      return;
    }
    for (unsigned c = 0; c <= n; ++c) {
      for (unsigned p = 0; p < 2; ++p) {
        for (unsigned in : kInputs) {
          const bool high = in > 0;
          unsigned want = c == 0 ? 0U : c - 1;
          if (high && p == 0) want = n;   // a rise rearms the whole length, also while active
          const std::string why = stepFrom(rig, {u8(c), 0, u8(p)}, {u8(in)}, c > 0 ? 15U : 0U, {u8(want), 0, u8(high ? 1U : 0U)});
          if (!why.empty()) {
            SLG_FAIL(ctx, cat("Pulse(", n, "): ", why));
            return;
          }
        }
      }
    }
    // whole sequences from creation: row t + 1 is high iff a rise was seen at some tau <= t with t - tau < n, a rise
    // at tau being a high sample whose previous sample (none at tau = 0: p starts at 1) was low
    for (unsigned code = 0; code < 256; ++code) {
      std::string e2;
      Rig fresh;
      if (!makeRig(f, specPulse(n), fresh, e2)) {
        SLG_FAIL(ctx, e2);
        return;
      }
      for (unsigned t = 0; t < 8; ++t) {
        const bool high = ((code >> t) & 1U) != 0;
        fresh.e->step({u8(high ? 9U : 0U)});
        bool active = false;
        for (unsigned tau = 0; tau <= t; ++tau) {
          const bool riseAt = ((code >> tau) & 1U) != 0 && tau > 0 && ((code >> (tau - 1)) & 1U) == 0;
          if (riseAt && t - tau < n) active = true;
        }
        const std::vector<std::uint8_t> st = stateOf(*fresh.e, 10);
        const unsigned left = st.size() == 3 ? st[0] + 256U * st[1] : 9999U;
        if ((left > 0) != active) {
          SLG_FAIL(ctx, cat("Pulse(", n, ") inputs ", code, " (bit t = row t): row ", t + 1, " is ", left > 0 ? "high" : "low", ", want ",
                            active ? "high" : "low"));
          return;
        }
      }
    }
  }
}

// ---- Counter --------------------------------------------------------------------------------------------------------

void checkCounter(Ctx& ctx, const EngineFactory& f) {
  for (unsigned top = 1; top <= 4; ++top) {
    for (unsigned mode = 0; mode < 2; ++mode) {
      Rig rig;
      std::string err;
      if (!makeRig(f, specCounter(top, static_cast<CounterMode>(mode)), rig, err)) {
        SLG_FAIL(ctx, err);
        return;
      }
      for (unsigned c = 0; c <= top; ++c) {
        for (unsigned ab = 0; ab < 4; ++ab) {
          const unsigned a = ab & 1U;
          const unsigned b = ab >> 1;
          for (unsigned up : kInputs) {
            for (unsigned down : kInputs) {
              for (unsigned reset : kInputs) {
                const int delta = ((up > 0 && a == 0) ? 1 : 0) - ((down > 0 && b == 0) ? 1 : 0);
                const int span = static_cast<int>(top) + 1;
                int want = static_cast<int>(c) + delta;
                if (mode == 0) want = want < 0 ? 0 : want > static_cast<int>(top) ? static_cast<int>(top) : want;
                else want = ((want % span) + span) % span;
                if (reset > 0) want = 0;   // level reset, dominant: the edges of the step are lost
                const std::string why = stepFrom(rig, {u8(c), u8(a), u8(b)}, {u8(up), u8(down), u8(reset)}, c,
                                                 {u8(static_cast<unsigned>(want)), u8(up > 0 ? 1U : 0U), u8(down > 0 ? 1U : 0U)});
                if (!why.empty()) {
                  SLG_FAIL(ctx, cat("Counter(", top, mode == 0 ? ", Clamp): " : ", Wrap): ", why));
                  return;
                }
              }
            }
          }
        }
      }
    }
  }
}

// ---- DLatch and Bit -------------------------------------------------------------------------------------------------

void checkDLatch(Ctx& ctx, const EngineFactory& f) {
  Rig rig;
  std::string err;
  if (!makeRig(f, specDLatch(), rig, err)) {
    SLG_FAIL(ctx, err);
    return;
  }
  for (unsigned q = 0; q < 16; ++q) {
    for (unsigned d = 0; d < 16; ++d) {
      for (unsigned en : {0U, 1U, 15U}) {
        const std::string why = stepFrom(rig, {u8(q)}, {u8(d), u8(en)}, q, {u8(en == 0 ? q : d)});
        if (!why.empty()) {
          SLG_FAIL(ctx, cat("DLatch: ", why));
          return;
        }
      }
    }
  }
}

void checkBit(Ctx& ctx, const EngineFactory& f) {
  for (unsigned n = 0; n < 4; ++n) {
    Rig rig;
    std::string err;
    if (!makeRig(f, specBit(n), rig, err)) {
      SLG_FAIL(ctx, err);
      return;
    }
    for (unsigned s : {0U, 15U}) {
      for (unsigned in = 0; in < 16; ++in) {
        const bool set = (in / (1U << n)) % 2 == 1;
        const std::string why = stepFrom(rig, {u8(s)}, {u8(in)}, s, {u8(set ? 15U : 0U)});
        if (!why.empty()) {
          SLG_FAIL(ctx, cat("Bit(", n, "): ", why));
          return;
        }
      }
    }
  }
}

// ---- Random ---------------------------------------------------------------------------------------------------------

std::uint64_t u64Of(const std::vector<std::uint8_t>& st) {
  std::uint64_t v = 0;
  for (std::size_t k = 0; k < 8 && k < st.size(); ++k) v |= std::uint64_t{st[k]} << (8U * k);
  return v;
}

// The commands of an actuator reading a Random of the given id, advanced every step by a Const(15): rows 1..rows.
std::vector<unsigned> randomRows(const EngineFactory& f, ComponentId id, unsigned seed, unsigned rows, std::uint64_t& start, std::string& err) {
  Model m;
  m.comps = {CompDef{id, specRandom(), u16(seed)}, CompDef{id + 1, specConst(15), 0}, CompDef{id + 2, specActuator(), 0}};
  m.wires = {makeWire(outPin(id + 1), inPin(id, 0)), makeWire(outPin(id), inPin(id + 2, 0))};
  m.sortAndNormalize();
  std::vector<unsigned> out;
  auto e = makeEngine(f, m, err);
  if (e == nullptr) return out;
  start = u64Of(stateOf(*e, id));
  for (unsigned t = 0; t < rows; ++t) {
    e->step({});
    out.push_back(e->commands().empty() ? 99U : e->commands()[0]);
  }
  return out;
}

void checkRandom(Ctx& ctx, const EngineFactory& f) {
  std::string err;
  std::uint64_t start = 0;
  const std::vector<unsigned> one = randomRows(f, 1, 0, 16, start, err);
  const std::vector<unsigned> wantOne = {14, 5, 4, 13, 9, 1, 6, 12, 0, 3, 10, 7, 15, 2, 8, 13};
  SLG_CHECK_MSG(ctx, err.empty(), err);
  SLG_CHECK_MSG(ctx, start == 0xCEB5A1E15FDB5CF5ULL, cat("Random id 1 seed 0 starts at s = ", hex(start), ", want CEB5A1E15FDB5CF5"));
  SLG_CHECK_MSG(ctx, start == randomStart(1, 0), "randomStart of the test model disagrees with the fixed vector");
  SLG_CHECK_MSG(ctx, one == wantOne, "Random id 1 seed 0: the outputs of rows 0..15 are not the vector of 01 section 3.1");
  const std::vector<unsigned> two = randomRows(f, 2, 0, 8, start, err);
  SLG_CHECK_MSG(ctx, two == std::vector<unsigned>({11, 14, 13, 1, 2, 4, 2, 6}), "Random id 2 seed 0: rows 0..7 are not 11, 14, 13, 1, 2, 4, 2, 6");
  // the closed form for other ids and seeds: row t + 1 is the top nibble of mix(start + t * gamma)
  for (ComponentId id : {ComponentId{5}, ComponentId{77}, ComponentId{0xFFFFFFF0U}}) {
    for (unsigned seed : {0U, 1U, 4242U, 65535U}) {
      const std::vector<unsigned> rows = randomRows(f, id, seed, 12, start, err);
      SLG_CHECK_MSG(ctx, start == randomStart(id, seed), cat("Random id ", id, " seed ", seed, ": s at creation is not mix(id * 65536 + seed)"));
      for (unsigned t = 0; t < rows.size(); ++t) {
        if (rows[t] != randomNibble(start + kRandomGamma * t)) {
          SLG_FAIL(ctx, cat("Random id ", id, " seed ", seed, ": row ", t + 1, " is ", rows[t], ", want ", static_cast<unsigned>(randomNibble(start + kRandomGamma * t))));
          return;
        }
      }
    }
  }
  // u0 = 0 holds s; truthiness, not the value, advances it by exactly one gamma
  Rig rig;
  if (!makeRig(f, specRandom(), rig, err)) {
    SLG_FAIL(ctx, err);
    return;
  }
  const std::uint64_t s0 = u64Of(stateOf(*rig.e, 10));
  SLG_CHECK_MSG(ctx, s0 == randomStart(10, 0), "Random id 10 seed 0 does not start at mix(10 * 65536)");
  std::uint64_t want = s0;
  const unsigned inputs[] = {0, 0, 1, 15, 0, 9, 9, 0, 0, 2};
  for (unsigned in : inputs) {
    const unsigned outBefore = randomNibble(want);
    rig.e->step({u8(in)});
    if (in > 0) want += kRandomGamma;
    const std::uint64_t got = u64Of(stateOf(*rig.e, 10));
    const std::vector<Signal> cmd = rig.e->commands();
    if (got != want || cmd.size() != 1 || cmd[0] != outBefore) {
      SLG_FAIL(ctx, cat("Random with u0 = ", in, ": s = ", hex(got), " (want ", hex(want), "), command ", cmd.empty() ? 99U : cmd[0], " (want ", outBefore, ")"));
      return;
    }
  }
}

// Saving at any row and loading into a fresh engine continues the same sequence (T10), and replacing a Random restarts
// the sequence of its id (02 section 5): replace re-derives s from the id and the new seed.
void checkRandomReplay(Ctx& ctx, const EngineFactory& f) {
  Model m;
  m.comps = {CompDef{3, specSensor(), 0}, CompDef{4, specRandom(), 9}, CompDef{5, specRandom(), 9}, CompDef{6, specActuator(), 0},
             CompDef{7, specActuator(), 0}, CompDef{8, specEdge(EdgeMode::Rising), 0}};
  m.wires = {makeWire(outPin(3), inPin(4, 0)), makeWire(outPin(3), inPin(8, 0)), makeWire(outPin(8), inPin(5, 0)),
             makeWire(outPin(4), inPin(6, 0)), makeWire(outPin(5), inPin(7, 0))};
  m.sortAndNormalize();
  const unsigned inputs[] = {0, 15, 15, 0, 9, 0, 15, 15, 15, 0, 1, 0, 0, 15, 0, 15, 15, 0, 9, 9, 0, 15, 0, 0};
  constexpr unsigned kRows = sizeof(inputs) / sizeof(inputs[0]);
  for (unsigned saveAt = 0; saveAt <= kRows; saveAt += 3) {
    std::string err;
    auto a = makeEngine(f, m, err);
    if (a == nullptr) {
      SLG_FAIL(ctx, err);
      return;
    }
    std::unique_ptr<Engine> b;
    for (unsigned t = 0; t < kRows; ++t) {
      if (t == saveAt) {
        b = f.make(Limits{}, 0);
        const std::vector<std::uint8_t> blob = a->encode();
        if (blob.size() < 6 || blob[4] != 2 || b->loadBlob(blob) != Status::Ok) {
          SLG_FAIL(ctx, cat("row ", t, ": the v2 blob of two Randoms was not written as v2 or not read back"));
          return;
        }
      }
      a->step({u8(inputs[t])});
      if (b != nullptr) {
        b->step({u8(inputs[t])});
        if (a->encode() != b->encode() || a->commands() != b->commands()) {
          SLG_FAIL(ctx, cat("saved at row ", saveAt, ": the loaded engine leaves the sequence at row ", t + 1));
          return;
        }
      }
    }
  }
  // replace restarts: after rep c 4 random seed=9, s is mix(4 * 65536 + 9) again, whatever it had advanced to
  std::string err;
  auto e = makeEngine(f, m, err);
  if (e == nullptr) {
    SLG_FAIL(ctx, err);
    return;
  }
  for (unsigned t = 0; t < 5; ++t) e->step({15});
  SLG_CHECK_MSG(ctx, u64Of(stateOf(*e, 4)) == randomStart(4, 9) + 5 * kRandomGamma, "Random 4 did not advance once per truthy step");
  SLG_CHECK_MSG(ctx, e->apply({opReplace(4, specRandom(), 9)}) == Status::Ok, "replace of a Random was rejected");
  SLG_CHECK_MSG(ctx, u64Of(stateOf(*e, 4)) == randomStart(4, 9), "replace must restart the Random at mix(id * 65536 + seed)");
  SLG_CHECK_MSG(ctx, e->apply({opReplace(8, specEdge(EdgeMode::Both), 0)}) == Status::Ok && stateOf(*e, 8) == std::vector<std::uint8_t>({0, 2}),
                "replace of an Edge must give q = 0 and p = 2 (no previous sample)");
}

// ---- format version ---------------------------------------------------------------------------------------------------

void checkFormatVersion(Ctx& ctx, const EngineFactory& f) {
  auto e = f.make(Limits{}, 0);
  SLG_CHECK_MSG(ctx, e->loadBlob(g7Blob()) == Status::Ok && e->encode() == g7Blob(), "G7 (a v1 blob) must be read and written back byte for byte");
  const auto version = [&] {
    const std::vector<std::uint8_t> b = e->encode();
    return b.size() > 6 ? b[4] + 256U * b[5] : 0U;
  };
  SLG_CHECK_MSG(ctx, version() == 1, "G7 must be written as formatVersion 1");
  const Kind kinds[] = {Kind::Edge, Kind::Pulse, Kind::Counter, Kind::Random, Kind::DLatch, Kind::Bit};
  ComponentId id = 100;
  for (const Kind k : kinds) {
    Spec s{k, 0, 0, 0};
    if (k == Kind::Pulse) s = specPulse(2);
    if (k == Kind::Counter) s = specCounter(3, CounterMode::Wrap);
    if (k == Kind::Bit) s = specBit(1);
    SLG_CHECK_MSG(ctx, e->apply({opAdd(id, s, 0)}) == Status::Ok, cat("adding a ", kindToken(k), " to G7 was rejected"));
    SLG_CHECK_MSG(ctx, version() == 2, cat("with a ", kindToken(k), " the blob must be formatVersion 2"));
    auto back = f.make(Limits{}, 0);
    SLG_CHECK_MSG(ctx, back->loadBlob(e->encode()) == Status::Ok && back->encode() == e->encode(), cat("the v2 blob with a ", kindToken(k), " does not round-trip"));
    SLG_CHECK_MSG(ctx, e->apply({opRemove(id)}) == Status::Ok, "removing it was rejected");
    SLG_CHECK_MSG(ctx, version() == 1, cat("without the ", kindToken(k), " the blob must be formatVersion 1 again"));
    ++id;
  }
}

}  // namespace

SLG_PROPERTY(T05_core_v2_tables, 5,
             "core v2 catalog: Edge, Pulse(n <= 6), Counter(M <= 4), DLatch, Bit against closed forms; the Random vector and hold",
             RunOn::Both) {
  checkEdge(ctx, factory);
  if (ctx.tooManyFailures()) return;
  checkPulse(ctx, factory);
  if (ctx.tooManyFailures()) return;
  checkCounter(ctx, factory);
  if (ctx.tooManyFailures()) return;
  checkDLatch(ctx, factory);
  checkBit(ctx, factory);
  if (ctx.tooManyFailures()) return;
  checkRandom(ctx, factory);
}

SLG_PROPERTY(T10_core_v2_replay, 10, "a Random saved at any row and loaded continues the same sequence; replace restarts a Random and an Edge",
             RunOn::Both) {
  checkRandomReplay(ctx, factory);
}

SLG_PROPERTY(T12_core_v2_versions, 12, "a netlist is formatVersion 1 until it holds a core v2 kind and again when the last one leaves; G7 reads and writes back",
             RunOn::Both) {
  checkFormatVersion(ctx, factory);
}

}  // namespace slgt
