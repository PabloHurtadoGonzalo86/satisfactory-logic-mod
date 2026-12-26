// T15: what the 1.1 building tools ask of the core.
//  judgeCable: every verdict, on the netlist as it is now (command wires, removed parts), both ways round, against the
//  rule written out over the model and against what connect() answers.
//  outputOf: every kind, on every tick, right after an edit and after a decode; what it says is what a wire carries.
//  FrameDriver::reading and resync(ComponentId): only the retained value, only the chosen actuator.
//  layoutCircuit: columns, bands, loops, independence of the order of the input, 500 parts.
//  The coal circuit of docs/design/v1.1-easy-circuits.md, cabled one cable at a time.
#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "bridge.hpp"
#include "engine.hpp"
#include "gen.hpp"
#include "testkit.hpp"

namespace slgt {

namespace {

using bridge::CableVerdict;
using bridge::LayoutCell;
using bridge::LayoutEdge;
using Changes = std::vector<bridge::DriverChange>;

const char* verdictName(CableVerdict v) {
  switch (v) {
    case CableVerdict::Ok: return "Ok";
    case CableVerdict::AlreadyThere: return "AlreadyThere";
    case CableVerdict::NotOutputToInput: return "NotOutputToInput";
    case CableVerdict::InputTaken: return "InputTaken";
    case CableVerdict::SamePart: return "SamePart";
    case CableVerdict::UnknownPart: return "UnknownPart";
    case CableVerdict::BadPin: return "BadPin";
  }
  return "?";
}

std::string pinText(Pin p) { return p.index == kOut ? cat(p.component, ".out") : cat(p.component, ".", static_cast<unsigned>(p.index)); }

std::string signalText(std::optional<Signal> v) { return v.has_value() ? cat(static_cast<unsigned>(*v)) : std::string("none"); }

std::string changesText(const Changes& c) {
  std::string s;
  for (const bridge::DriverChange& x : c) s += cat(x.id, ":", static_cast<unsigned>(x.previous), ">", static_cast<unsigned>(x.value), " ");
  return s.empty() ? std::string("(none)") : s;
}

// One host call: offers, steps, and (unless told otherwise) every change accepted by the world.
Changes call(bridge::Driver& d, std::uint32_t steps, const std::vector<std::pair<ComponentId, Signal>>& offers, bool ack = true) {
  for (const auto& [id, value] : offers) d.offer(id, value);
  d.runCall(steps, steps * 100000U);
  const Changes changes = d.changes();
  for (const bridge::DriverChange& c : changes) {
    if (ack) d.acknowledge(c.id);
  }
  d.endCall();
  return changes;
}

// ---- judgeCable ----------------------------------------------------------------------------------------------

void expectVerdict(Ctx& ctx, const bridge::Driver& d, Pin a, Pin b, CableVerdict want, const char* why) {
  const CableVerdict one = d.judgeCable(a, b);
  const CableVerdict other = d.judgeCable(b, a);
  SLG_CHECK_MSG(ctx, one == want, cat(why, ": ", pinText(a), " to ", pinText(b), " is ", verdictName(one), ", want ", verdictName(want)));
  SLG_CHECK_MSG(ctx, other == want, cat(why, ", ends reversed: ", verdictName(other), ", want ", verdictName(want)));
}

void checkCableVerdicts(Ctx& ctx) {
  auto d = bridge::makeDriver(Limits{}, 0, bridge::DriverOptions{});
  const Spec two = specGate(GateOp::And, false, 2);
  // 1, 2 sensors; 3, 4 gates of two inputs; 5 actuator
  Status s = d->apply({opAdd(1, specSensor(), 0), opAdd(2, specSensor(), 0), opAdd(3, two, 0), opAdd(4, two, 0), opAdd(5, specActuator(), 0)});
  SLG_CHECK(ctx, s == Status::Ok);
  expectVerdict(ctx, *d, outPin(1), inPin(3, 0), CableVerdict::Ok, "a free input");
  expectVerdict(ctx, *d, outPin(1), outPin(2), CableVerdict::NotOutputToInput, "two outputs");
  expectVerdict(ctx, *d, inPin(3, 0), inPin(4, 0), CableVerdict::NotOutputToInput, "two inputs");
  expectVerdict(ctx, *d, outPin(3), inPin(3, 1), CableVerdict::SamePart, "its own input");
  expectVerdict(ctx, *d, inPin(3, 0), inPin(3, 1), CableVerdict::SamePart, "two inputs of one part");
  expectVerdict(ctx, *d, outPin(3), outPin(3), CableVerdict::SamePart, "one pin twice");
  expectVerdict(ctx, *d, outPin(1), inPin(6, 0), CableVerdict::UnknownPart, "an id nobody has");
  expectVerdict(ctx, *d, outPin(0), inPin(3, 0), CableVerdict::UnknownPart, "id 0, a piece without a part");
  expectVerdict(ctx, *d, outPin(1), inPin(3, 2), CableVerdict::BadPin, "an input past the arity");
  expectVerdict(ctx, *d, outPin(5), inPin(3, 0), CableVerdict::BadPin, "an actuator has no output");
  expectVerdict(ctx, *d, inPin(6, 0), inPin(3, 9), CableVerdict::UnknownPart, "unknown part before bad pin");
  expectVerdict(ctx, *d, outPin(3), inPin(3, 7), CableVerdict::BadPin, "bad pin before same part");

  // wires laid by a command, one normalized with the input first (3 < 4) and one with the output first
  s = d->apply({opConnect(outPin(1), inPin(3, 0)), opConnect(outPin(4), inPin(3, 1)), opConnect(inPin(4, 0), inPin(5, 0))});
  SLG_CHECK(ctx, s == Status::Ok);
  expectVerdict(ctx, *d, outPin(1), inPin(3, 0), CableVerdict::AlreadyThere, "the wire of a command");
  expectVerdict(ctx, *d, outPin(4), inPin(3, 1), CableVerdict::AlreadyThere, "the wire of a command, input stored first");
  expectVerdict(ctx, *d, outPin(2), inPin(3, 0), CableVerdict::InputTaken, "an input a command wired");
  expectVerdict(ctx, *d, outPin(2), inPin(3, 1), CableVerdict::InputTaken, "an input a command wired, input stored first");
  expectVerdict(ctx, *d, outPin(2), inPin(4, 0), CableVerdict::InputTaken, "an input tied to another input");
  expectVerdict(ctx, *d, outPin(2), inPin(5, 0), CableVerdict::InputTaken, "the other input of that tie");
  expectVerdict(ctx, *d, outPin(1), inPin(4, 1), CableVerdict::Ok, "an output may feed many inputs");
  // a command may put a second output on the input: a cable for either wire finds its own
  s = d->apply({opConnect(outPin(2), inPin(3, 0))});
  SLG_CHECK(ctx, s == Status::Ok);
  expectVerdict(ctx, *d, outPin(1), inPin(3, 0), CableVerdict::AlreadyThere, "one of two outputs on the input");
  expectVerdict(ctx, *d, outPin(2), inPin(3, 0), CableVerdict::AlreadyThere, "the other of the two");
  expectVerdict(ctx, *d, outPin(4), inPin(3, 0), CableVerdict::InputTaken, "a third output");

  s = d->apply({opRemove(4)});
  SLG_CHECK(ctx, s == Status::Ok);
  expectVerdict(ctx, *d, outPin(4), inPin(3, 1), CableVerdict::UnknownPart, "a removed part");
  expectVerdict(ctx, *d, outPin(2), inPin(3, 1), CableVerdict::Ok, "the input the removed part left free");
  expectVerdict(ctx, *d, outPin(2), inPin(5, 0), CableVerdict::Ok, "the input it was tied to");
}

// The rule spelled out over the model, and the netlist's own answer to connect() for the same two pins.
void checkCableRandom(Ctx& ctx, std::uint64_t cases) {
  forEachCase(ctx, cases, [&](std::uint64_t, SplitMix64& rng) {
    const Model m = genAnyModel(rng);
    auto d = bridge::makeDriver(Limits{}, 0, bridge::DriverOptions{});
    if (d->apply(opsForModel(m)) != Status::Ok) {
      SLG_FAIL(ctx, "the generated model does not load");
      return;
    }
    std::vector<Pin> pins{Pin{0, 0}, Pin{m.nextIdHint(), 0}, Pin{m.nextIdHint(), kOut}};
    for (const CompDef& c : m.comps) {
      pins.push_back(outPin(c.id));
      for (unsigned i = 0; i <= inputCount(c.spec); ++i) pins.push_back(inPin(c.id, i));
    }
    for (unsigned k = 0; k < 40; ++k) {
      Pin a = pins[rng.pick(u32(pins.size()))];
      Pin b = pins[rng.pick(u32(pins.size()))];
      if (!m.wires.empty() && rng.chance(1, 4)) {
        const Wire& w = m.wires[rng.pick(u32(m.wires.size()))];
        a = w.a;
        b = w.b;
      }
      const CompDef* ca = m.find(a.component);
      const CompDef* cb = m.find(b.component);
      CableVerdict want = CableVerdict::Ok;
      if (ca == nullptr || cb == nullptr) want = CableVerdict::UnknownPart;
      else if (!pinValid(ca->spec, a.index) || !pinValid(cb->spec, b.index)) want = CableVerdict::BadPin;
      else if (a.component == b.component) want = CableVerdict::SamePart;
      else if ((a.index == kOut) == (b.index == kOut)) want = CableVerdict::NotOutputToInput;
      else {
        const Pin input = a.index == kOut ? b : a;
        const auto touches = [&input](const Wire& w) { return w.a == input || w.b == input; };
        if (std::count(m.wires.begin(), m.wires.end(), makeWire(a, b)) != 0) want = CableVerdict::AlreadyThere;
        else if (std::any_of(m.wires.begin(), m.wires.end(), touches)) want = CableVerdict::InputTaken;
      }
      const CableVerdict got = d->judgeCable(a, b);
      SLG_CHECK_MSG(ctx, got == want, cat(pinText(a), " to ", pinText(b), " is ", verdictName(got), ", want ", verdictName(want), "\n    ", formatLnet(m)));
      if (want == CableVerdict::Ok || want == CableVerdict::AlreadyThere) {
        auto probe = bridge::makeDriver(Limits{}, 0, bridge::DriverOptions{});
        probe->apply(opsForModel(m));
        const Status laid = probe->apply({opConnect(a, b)});
        const Status expected = want == CableVerdict::Ok ? Status::Ok : Status::DuplicateWire;
        SLG_CHECK_MSG(ctx, laid == expected, cat("connect() after ", verdictName(want), " answers ", statusName(laid)));
      }
    }
  });
}

// ---- outputOf ------------------------------------------------------------------------------------------------

// Every component of the engine, plus ids it does not have. "" when outputOf agrees with the state.
std::string outputDiff(const Engine& e) {
  const Obs o = observe(e);
  if (!o.parsed) return "the blob does not parse";
  for (const BlobComp& c : o.data.comps) {
    const std::optional<Signal> got = e.outputOf(c.id);
    const std::optional<Signal> want = outputFromState(c);
    if (got != want) return cat("outputOf(", describeComp(c), ") = ", signalText(got), ", its state says ", signalText(want));
  }
  for (const ComponentId id : {ComponentId{0}, e.nextId(), ComponentId{0xFFFFFFFFU}}) {
    if (e.outputOf(id).has_value()) return cat("outputOf(", id, ") has a value and there is no such part");
  }
  return "";
}

// A part of each kind with a sensor on every input and an actuator on its output: what outputOf says at a tick is what
// the wire carries in that step, so it is the actuator's command one tick later.
void checkOutputReachesTheWire(Ctx& ctx, const EngineFactory& factory, std::uint64_t cases) {
  forEachCase(ctx, cases, [&](std::uint64_t, SplitMix64& rng) {
    for (unsigned k = 1; k <= 15; ++k) {
      const Kind kind = static_cast<Kind>(k);
      if (kind == Kind::Sensor || kind == Kind::Actuator) continue;
      const Spec spec = genSpecOfKind(rng, kind);
      std::vector<EditOp> ops{opAdd(1, spec, genSeed(rng, spec)), opAdd(2, specActuator(), 0), opConnect(outPin(1), inPin(2, 0))};
      const unsigned inputs = inputCount(spec);
      for (unsigned i = 0; i < inputs; ++i) {
        ops.push_back(opAdd(3 + i, specSensor(), 0));
        ops.push_back(opConnect(outPin(3 + i), inPin(1, i)));
      }
      auto e = factory.make(Limits{}, 0);
      if (e->apply(ops) != Status::Ok) {
        SLG_FAIL(ctx, cat("the bench of ", kindToken(kind), " does not load"));
        return;
      }
      for (unsigned t = 0; t < 24; ++t) {
        const std::string diff = outputDiff(*e);
        SLG_CHECK_MSG(ctx, diff.empty(), cat("tick ", t, ": ", diff));
        const std::optional<Signal> before = e->outputOf(1);
        std::vector<Signal> samples;
        for (unsigned i = 0; i < inputs; ++i) samples.push_back(rng.coin() ? u8(rng.pick(16)) : Signal{0});
        e->step(samples);
        SLG_CHECK_MSG(ctx, before.has_value() && e->outputOf(2) == before,
                      cat(kindToken(kind), " tick ", t, ": outputOf said ", signalText(before), " and the actuator got ", signalText(e->outputOf(2))));
      }
    }
  });
}

void checkOutputAcrossEdits(Ctx& ctx, const EngineFactory& factory, std::uint64_t cases) {
  forEachCase(ctx, cases, [&](std::uint64_t, SplitMix64& rng) {
    const Model m = genAnyModel(rng);
    std::string err;
    auto e = makeEngine(factory, m, err);
    if (e == nullptr) {
      SLG_FAIL(ctx, err);
      return;
    }
    GenState live = GenState::fromModel(m);
    for (unsigned t = 0; t < 12; ++t) {
      if (rng.chance(1, 3)) {
        std::map<ComponentId, std::optional<Signal>> before;
        for (const BlobComp& c : observe(*e).data.comps) before[c.id] = e->outputOf(c.id);
        const std::vector<EditOp> ops = genBatch(rng, live, 4);
        const Status s = e->apply(ops);
        SLG_CHECK_MSG(ctx, s == Status::Ok, cat("a valid batch answers ", statusName(s)));
        // no flicker: a part the batch did not make or replace shows what it showed before
        for (const EditOp& op : ops) {
          if (op.kind == EditKind::Add || op.kind == EditKind::Replace || op.kind == EditKind::Remove) before.erase(op.id);
        }
        for (const auto& [id, value] : before) {
          SLG_CHECK_MSG(ctx, e->outputOf(id) == value, cat("the edit changed outputOf(", id, ") from ", signalText(value), " to ", signalText(e->outputOf(id))));
        }
      }
      std::string diff = outputDiff(*e);
      SLG_CHECK_MSG(ctx, diff.empty(), cat("tick ", t, ": ", diff));
      if (rng.chance(1, 4)) {
        SLG_CHECK(ctx, e->loadBlob(e->encode()) == Status::Ok);
        diff = outputDiff(*e);
        SLG_CHECK_MSG(ctx, diff.empty(), cat("tick ", t, ", after a decode: ", diff));
      }
      std::vector<Signal> samples(e->sensorIds().size());
      for (Signal& v : samples) v = u8(rng.pick(16));
      e->step(samples);
    }
  });
}

// ---- reading and resync ----------------------------------------------------------------------------------------

void expectReading(Ctx& ctx, const bridge::Driver& d, ComponentId id, std::optional<Signal> want, const char* when) {
  const std::optional<Signal> got = d.reading(id);
  SLG_CHECK_MSG(ctx, got == want, cat(when, ": reading(", id, ") = ", signalText(got), ", want ", signalText(want)));
}

void checkReading(Ctx& ctx) {
  auto d = bridge::makeDriver(Limits{}, 0, bridge::DriverOptions{});
  SLG_CHECK(ctx, d->apply({opAdd(1, specSensor(), 0), opAdd(2, specActuator(), 0), opAdd(3, specSensor(), 0), opConnect(outPin(1), inPin(2, 0))}) == Status::Ok);
  expectReading(ctx, *d, 1, Signal{0}, "before the first offer");
  expectReading(ctx, *d, 2, std::nullopt, "an actuator");
  expectReading(ctx, *d, 9, std::nullopt, "an unknown id");
  d->offer(1, 9);
  expectReading(ctx, *d, 1, Signal{0}, "offered, but no call took it yet");
  call(*d, 1, {});
  expectReading(ctx, *d, 1, Signal{9}, "after the call");
  expectReading(ctx, *d, 3, Signal{0}, "the sensor next to it");
  call(*d, 3, {});
  expectReading(ctx, *d, 1, Signal{9}, "a call without an offer");
  call(*d, 1, {{1, 200}});
  expectReading(ctx, *d, 1, Signal{15}, "an offer above 15");
  call(*d, 0, {{1, 7}});
  expectReading(ctx, *d, 1, Signal{7}, "a call of no steps");

  SLG_CHECK(ctx, d->apply({opAdd(4, specSensor(), 0), opRemove(3)}) == Status::Ok);
  expectReading(ctx, *d, 1, Signal{7}, "after an edit elsewhere");
  expectReading(ctx, *d, 3, std::nullopt, "a removed sensor");
  expectReading(ctx, *d, 4, Signal{0}, "a new sensor");
  call(*d, 1, {{4, 5}});

  // a save and a load: the value is there before the world is read again
  const std::vector<std::uint8_t> simBlob = d->simEncode();
  const std::vector<std::uint8_t> driverBlob = d->encode();
  SLG_CHECK(ctx, d->adopt(simBlob) == Status::Ok);
  expectReading(ctx, *d, 1, Signal{0}, "a new driver without its blob");
  SLG_CHECK(ctx, d->decode(driverBlob) == Status::Ok);
  expectReading(ctx, *d, 1, Signal{7}, "after a decode");
  expectReading(ctx, *d, 4, Signal{5}, "after a decode");

  d->setSensorMode(1, true);
  expectReading(ctx, *d, 1, Signal{0}, "a change of mode");
  call(*d, 1, {{1, 12}});
  expectReading(ctx, *d, 1, Signal{0}, "a Pulse keeps nothing");

  // edits made behind the driver, which it has not noticed yet
  SLG_CHECK(ctx, d->simApply({opRemove(4), opAdd(5, specSensor(), 0)}) == Status::Ok);
  expectReading(ctx, *d, 4, std::nullopt, "removed behind the driver");
  expectReading(ctx, *d, 5, Signal{0}, "added behind the driver");
}

void checkResyncOne(Ctx& ctx) {
  bridge::DriverOptions opt;
  opt.settleGuard = false;
  auto d = bridge::makeDriver(Limits{}, 0, opt);
  // two outputs that share nothing: 1 -> 3 and 2 -> 4
  SLG_CHECK(ctx, d->apply({opAdd(1, specSensor(), 0), opAdd(2, specSensor(), 0), opAdd(3, specActuator(), 0), opAdd(4, specActuator(), 0),
                           opConnect(outPin(1), inPin(3, 0)), opConnect(outPin(2), inPin(4, 0))}) == Status::Ok);
  Changes c = call(*d, 2, {{1, 15}, {2, 9}});
  SLG_CHECK_MSG(ctx, c == Changes({{3, 0, 15}, {4, 0, 9}}), cat("first delivery: ", changesText(c)));
  c = call(*d, 2, {});
  SLG_CHECK_MSG(ctx, c.empty(), cat("both acknowledged: ", changesText(c)));

  for (const auto& [id, value] : {std::pair<ComponentId, Signal>{3, 15}, std::pair<ComponentId, Signal>{4, 9}}) {
    d->resyncOne(id);
    c = call(*d, 1, {});
    SLG_CHECK_MSG(ctx, c == Changes({{id, 255, value}}), cat("resync of ", id, " writes only that one again: ", changesText(c)));
    c = call(*d, 1, {});
    SLG_CHECK_MSG(ctx, c.empty(), cat("and only once: ", changesText(c)));
  }
  for (const ComponentId other : {ComponentId{0}, ComponentId{1}, ComponentId{5}, ComponentId{0xFFFFFFFFU}}) {
    d->resyncOne(other);
    c = call(*d, 1, {});
    SLG_CHECK_MSG(ctx, c.empty(), cat("resync of ", other, ", not an actuator, writes nothing: ", changesText(c)));
  }
  // an actuator made behind the driver starts confirmed at its seed: only the resync makes the driver write it
  SLG_CHECK(ctx, d->simApply({opAdd(5, specActuator(), 0)}) == Status::Ok);
  d->resyncOne(5);
  c = call(*d, 1, {});
  SLG_CHECK_MSG(ctx, c == Changes({{5, 255, 0}}), cat("resync of an actuator the driver had not seen: ", changesText(c)));
  // the version without an argument still means all of them
  d->resync();
  c = call(*d, 1, {});
  SLG_CHECK_MSG(ctx, c == Changes({{3, 255, 15}, {4, 255, 9}, {5, 255, 0}}), cat("resync(): ", changesText(c)));
}

// ---- layoutCircuit -------------------------------------------------------------------------------------------

std::string cellsText(const std::vector<LayoutCell>& cells) {
  std::string s;
  for (const LayoutCell& c : cells) s += cat(c.id, "@", c.column, ",", c.row, " ");
  return s;
}

void expectLayout(Ctx& ctx, const char* what, const std::vector<ComponentId>& ids, const std::vector<LayoutEdge>& edges,
                  const std::vector<LayoutCell>& want) {
  const std::vector<LayoutCell> got = bridge::layoutCircuit(ids, edges);
  SLG_CHECK_MSG(ctx, got == want, cat(what, ": ", cellsText(got), "\n      want ", cellsText(want)));
}

void checkLayoutExamples(Ctx& ctx) {
  expectLayout(ctx, "nothing", {}, {}, {});
  expectLayout(ctx, "a chain against the ids", {1, 2, 3}, {{3, 2}, {2, 1}}, {{1, 2, 0}, {2, 1, 0}, {3, 0, 0}});
  expectLayout(ctx, "a diamond with a short side", {1, 2, 3, 4}, {{1, 2}, {2, 3}, {3, 4}, {1, 4}},
               {{1, 0, 0}, {2, 1, 0}, {3, 2, 0}, {4, 3, 0}});
  expectLayout(ctx, "a diamond", {1, 2, 3, 4}, {{1, 2}, {1, 3}, {2, 4}, {3, 4}}, {{1, 0, 0}, {2, 1, 0}, {3, 1, 1}, {4, 2, 0}});
  expectLayout(ctx, "rows follow the drivers", {1, 2, 3, 4}, {{2, 3}, {1, 4}, {1, 3}, {2, 3}, {4, 2}},
               {{1, 0, 0}, {2, 2, 0}, {3, 3, 0}, {4, 1, 0}});
  expectLayout(ctx, "wires that would cross", {1, 2, 3, 4, 5}, {{2, 3}, {1, 4}, {3, 5}, {4, 5}},
               {{1, 0, 0}, {2, 0, 1}, {3, 1, 1}, {4, 1, 0}, {5, 2, 0}});
  // the signal enters the loop 1 <-> 2 at 1 from the sensor 9: the edge back into 1 is the one left out
  expectLayout(ctx, "a loop fed by a higher id", {1, 2, 3, 9}, {{9, 1}, {1, 2}, {2, 1}, {2, 3}}, {{1, 1, 0}, {2, 2, 0}, {3, 3, 0}, {9, 0, 0}});
  expectLayout(ctx, "a loop entered at its higher id", {1, 2, 9}, {{9, 2}, {1, 2}, {2, 1}}, {{1, 2, 0}, {2, 1, 0}, {9, 0, 0}});
  expectLayout(ctx, "a loop alone", {4, 5, 6}, {{4, 5}, {5, 6}, {6, 4}}, {{4, 0, 0}, {5, 1, 0}, {6, 2, 0}});
  expectLayout(ctx, "a part that reads itself", {4}, {{4, 4}}, {{4, 0, 0}});
  // three circuits: {1, 5, 6} two rows high, {2, 4}, and 3 with no wire
  expectLayout(ctx, "separate circuits", {1, 2, 3, 4, 5, 6}, {{5, 1}, {6, 1}, {2, 4}},
               {{1, 1, 0}, {2, 0, 2}, {3, 0, 3}, {4, 1, 2}, {5, 0, 0}, {6, 0, 1}});
  expectLayout(ctx, "edges to parts outside the list, and repeats", {2, 1, 2}, {{1, 2}, {1, 7}, {7, 2}, {1, 2}}, {{1, 0, 0}, {2, 1, 0}});
}

struct Drawing {
  std::vector<ComponentId> ids;
  std::vector<LayoutEdge> edges;
};

// `loops` in 100 edges ignore the hidden order of the parts, so with 0 the drawing has no loop.
Drawing genDrawing(SplitMix64& rng, unsigned parts, unsigned edges, unsigned loops) {
  Drawing g;
  ComponentId id = 0;
  for (unsigned i = 0; i < parts; ++i) g.ids.push_back(id += 1 + rng.pick(3));
  for (unsigned i = parts; i > 1; --i) std::swap(g.ids[i - 1], g.ids[rng.pick(i)]);
  for (unsigned k = 0; k < edges && parts > 1; ++k) {
    unsigned x = rng.pick(parts);
    unsigned y = rng.pick(parts);
    if (x == y) continue;
    if (x > y && !rng.chance(loops, 100)) std::swap(x, y);
    g.edges.push_back(LayoutEdge{g.ids[x], g.ids[y]});
  }
  return g;
}

using Successors = std::map<ComponentId, std::set<ComponentId>>;

bool reaches(const Successors& next, ComponentId from, ComponentId to) {
  std::set<ComponentId> seen{from};
  std::vector<ComponentId> todo{from};
  while (!todo.empty()) {
    const ComponentId at = todo.back();
    todo.pop_back();
    if (at == to) return true;
    const auto it = next.find(at);
    if (it == next.end()) continue;
    for (const ComponentId n : it->second) {
      if (seen.insert(n).second) todo.push_back(n);
    }
  }
  return false;
}

// What any layout must hold, whatever its order inside a column. "" when it does.
std::string layoutFault(const Drawing& g, const std::vector<LayoutCell>& cells) {
  std::map<ComponentId, LayoutCell> at;
  std::set<std::pair<std::uint32_t, std::uint32_t>> places;
  ComponentId last = 0;
  for (const LayoutCell& c : cells) {
    if (c.id <= last) return cat("cell ", c.id, " is not in ascending order");
    last = c.id;
    at[c.id] = c;
    if (!places.emplace(c.column, c.row).second) return cat("two parts at ", c.column, ",", c.row);
  }
  if (at.size() != g.ids.size()) return cat(at.size(), " cells for ", g.ids.size(), " parts");
  Successors next;
  Successors touching;
  std::set<ComponentId> supported;
  for (const LayoutEdge& e : g.edges) {
    next[e.from].insert(e.to);
    touching[e.from].insert(e.to);
    touching[e.to].insert(e.from);
    if (at[e.to].column == at[e.from].column + 1) supported.insert(e.to);
  }
  for (const auto& [from, tos] : next) {
    for (const ComponentId to : tos) {
      if (at[to].column <= at[from].column && !reaches(next, to, from)) return cat("the edge ", from, " to ", to, " goes back and closes no loop");
    }
  }
  std::map<std::pair<ComponentId, std::uint32_t>, std::vector<std::uint32_t>> rowsOf;   // by circuit and column
  std::uint32_t top = 0;
  std::set<ComponentId> placed;
  for (const LayoutCell& c : cells) {
    if (c.column > 0 && supported.count(c.id) == 0) return cat(c.id, " is at column ", c.column, " and nothing one column before drives it");
    if (placed.count(c.id) != 0) continue;
    // c.id is the smallest id of a circuit not seen yet: its band starts where the one before ended
    std::map<std::uint32_t, std::set<std::uint32_t>> rows;
    std::vector<ComponentId> todo{c.id};
    placed.insert(c.id);
    std::size_t tallest = 0;
    while (!todo.empty()) {
      const LayoutCell& cell = at[todo.back()];
      todo.pop_back();
      rows[cell.column].insert(cell.row);
      tallest = std::max(tallest, rows[cell.column].size());
      for (const ComponentId n : touching[cell.id]) {
        if (placed.insert(n).second) todo.push_back(n);
      }
    }
    for (const auto& [column, used] : rows) {
      if (*used.begin() != top || *used.rbegin() != top + used.size() - 1) return cat("column ", column, " of the circuit of ", c.id, " has gaps or leaves its band");
    }
    top += u32(tallest);
  }
  return "";
}

// Longest path by relaxing every edge as often as there are parts: slow, and nothing like the code under test.
std::map<ComponentId, std::uint32_t> longestPaths(const Drawing& g) {
  std::map<ComponentId, std::uint32_t> depth;
  for (const ComponentId id : g.ids) depth[id] = 0;
  bool moved = true;
  for (std::size_t round = 0; moved && round <= g.ids.size(); ++round) {
    moved = false;
    for (const LayoutEdge& e : g.edges) {
      if (depth[e.to] >= depth[e.from] + 1) continue;
      depth[e.to] = depth[e.from] + 1;
      moved = true;
    }
  }
  return depth;
}

void checkOneDrawing(Ctx& ctx, SplitMix64& rng, const Drawing& g, bool acyclic) {
  const std::vector<LayoutCell> cells = bridge::layoutCircuit(g.ids, g.edges);
  const std::string fault = layoutFault(g, cells);
  SLG_CHECK_MSG(ctx, fault.empty(), cat(g.ids.size(), " parts, ", g.edges.size(), " edges: ", fault));
  if (acyclic) {
    std::map<ComponentId, std::uint32_t> depth = longestPaths(g);
    for (const LayoutCell& c : cells) {
      SLG_CHECK_MSG(ctx, c.column == depth[c.id], cat("part ", c.id, " is at column ", c.column, ", its longest path is ", depth[c.id]));
    }
  }
  Drawing other = g;
  for (unsigned i = u32(g.ids.size()); i > 1; --i) std::swap(other.ids[i - 1], other.ids[rng.pick(i)]);
  for (unsigned i = u32(g.edges.size()); i > 1; --i) std::swap(other.edges[i - 1], other.edges[rng.pick(i)]);
  if (!other.ids.empty()) other.ids.push_back(other.ids[0]);
  if (!other.edges.empty()) other.edges.push_back(other.edges[0]);
  SLG_CHECK_MSG(ctx, bridge::layoutCircuit(other.ids, other.edges) == cells, "the same circuit given in another order is drawn differently");
}

void checkLayoutRandom(Ctx& ctx, std::uint64_t cases) {
  forEachCase(ctx, cases, [&](std::uint64_t i, SplitMix64& rng) {
    const bool acyclic = i % 2 == 0;
    const unsigned parts = rng.pick(24);
    checkOneDrawing(ctx, rng, genDrawing(rng, parts, rng.pick(2 * parts + 1), acyclic ? 0 : 30), acyclic);
  });
  SplitMix64 rng(ctx.caseSeed(500));
  checkOneDrawing(ctx, rng, genDrawing(rng, 500, 700, 0), true);
  checkOneDrawing(ctx, rng, genDrawing(rng, 500, 700, 10), false);
}

// As long as a netlist can be, and longer: the walk must not use the call stack.
void checkLayoutLongChain(Ctx& ctx) {
  const std::uint32_t length = 100000;
  std::vector<ComponentId> ids;
  std::vector<LayoutEdge> edges;
  for (std::uint32_t i = 1; i <= length; ++i) {
    ids.push_back(i);
    if (i < length) edges.push_back(LayoutEdge{i, i + 1});
  }
  std::string why;
  const bool ok = runIsolated([&]() {
    const std::vector<LayoutCell> cells = bridge::layoutCircuit(ids, edges);
    for (std::uint32_t i = 0; i < length; ++i) {
      if (cells[i] != LayoutCell{i + 1, i, 0}) return false;
    }
    return cells.size() == length;
  }, 256U * 1024U, why);
  SLG_CHECK_MSG(ctx, ok, cat("a chain of ", length, " parts with a small stack: ", why));
}

// ---- the coal circuit ------------------------------------------------------------------------------------------

// 1, 2: generator 1, 2 holds at least 80. 3, 4: generator 1, 2 holds less than 60. AND of the first two turns the Latch
// on, OR of the others turns it off, and the Latch drives the splitter.
void checkCoalCircuit(Ctx& ctx) {
  constexpr ComponentId kAnd = 5, kOr = 6, kLatch = 7, kSplitter = 8;
  auto d = bridge::makeDriver(Limits{}, 0, bridge::DriverOptions{});
  SLG_CHECK(ctx, d->apply({opAdd(1, specSensor(), 0), opAdd(2, specSensor(), 0), opAdd(3, specSensor(), 0), opAdd(4, specSensor(), 0),
                           opAdd(kAnd, specGate(GateOp::And, false, 2), 0), opAdd(kOr, specGate(GateOp::Or, false, 2), 0),
                           opAdd(kLatch, specLatch(), 0), opAdd(kSplitter, specActuator(), 0)}) == Status::Ok);
  const std::vector<std::pair<Pin, Pin>> cables{
      {outPin(1), inPin(kAnd, 0)}, {outPin(2), inPin(kAnd, 1)}, {outPin(3), inPin(kOr, 0)}, {outPin(4), inPin(kOr, 1)},
      {outPin(kAnd), inPin(kLatch, 0)}, {inPin(kLatch, 1), outPin(kOr)}, {outPin(kLatch), inPin(kSplitter, 0)}};
  for (const auto& [a, b] : cables) {
    expectVerdict(ctx, *d, a, b, CableVerdict::Ok, "a coal cable");
    SLG_CHECK(ctx, d->apply({opConnect(a, b)}) == Status::Ok);
    expectVerdict(ctx, *d, a, b, CableVerdict::AlreadyThere, "the same cable again");
  }

  Signal splitter = 0;
  const auto world = [&](const std::vector<std::pair<ComponentId, Signal>>& offers) {
    for (const bridge::DriverChange& c : call(*d, 10, offers)) {
      if (c.id == kSplitter) splitter = c.value;
    }
  };
  const auto fills = [&](unsigned gen1, unsigned gen2, Signal want, const char* what) {
    const auto on = [](bool b) { return b ? kMaxSignal : Signal{0}; };
    world({{1, on(gen1 >= 80)}, {2, on(gen2 >= 80)}, {3, on(gen1 < 60)}, {4, on(gen2 < 60)}});
    SLG_CHECK_MSG(ctx, splitter == want, cat("(", gen1, ", ", gen2, ") ", what, ": the splitter reads ", static_cast<unsigned>(splitter)));
  };
  fills(82, 75, 0, "holds off");
  fills(82, 81, 15, "turns on");
  fills(65, 81, 15, "stays on");
  fills(82, 75, 15, "holds on");
  // a cable cut and laid again between two calls leaves the memory alone
  SLG_CHECK(ctx, d->apply({opDisconnect(outPin(1), inPin(kAnd, 0))}) == Status::Ok);
  SLG_CHECK(ctx, d->apply({opConnect(outPin(1), inPin(kAnd, 0))}) == Status::Ok);
  fills(65, 81, 15, "stays on after an edit");
  fills(59, 81, 0, "turns off");
  fills(65, 81, 0, "stays off");
  // no fill gives both, but a sensor set to other numbers does: off wins
  fills(82, 81, 15, "turns on again");
  world({{1, 15}, {2, 15}, {3, 15}, {4, 0}});
  SLG_CHECK_MSG(ctx, splitter == 0, "both sides true must give off");
}

}  // namespace

SLG_PROPERTY(T15_cable_rule, 15, "judgeCable: every verdict on hand-made and random netlists, both ways round, and against connect()", RunOn::SimOnly) {
  checkCableVerdicts(ctx);
  checkCableRandom(ctx, ctx.cases(1, 2));
}

SLG_PROPERTY(T15_output_of, 15, "outputOf: every kind on every tick, after edits and decodes, and one tick later at the end of a wire", RunOn::Both) {
  checkOutputReachesTheWire(ctx, factory, ctx.cases(1, 10));
  checkOutputAcrossEdits(ctx, factory, ctx.cases(1, 2));
}

SLG_PROPERTY(T15_driver_one_part, 15, "FrameDriver::reading (offers, edits, decode, Pulse) and resync(ComponentId) with two unrelated outputs", RunOn::SimOnly) {
  checkReading(ctx);
  checkResyncOne(ctx);
}

SLG_PROPERTY(T15_layout, 15, "layoutCircuit: chain, diamond, loop, separate circuits, 500 parts, a long chain, any order of the input", RunOn::SimOnly) {
  checkLayoutExamples(ctx);
  checkLayoutRandom(ctx, ctx.cases());
  checkLayoutLongChain(ctx);
}

SLG_PROPERTY(T15_coal_circuit, 15, "the coal circuit of 1.1, cabled one cable at a time: hold, on, stay on, off, and off wins", RunOn::SimOnly) {
  checkCoalCircuit(ctx);
}

}  // namespace slgt
