// T12, exact statuses of decode: which of FormatCorrupt and LimitExceeded a blob that breaks more than one rule gets.
// Every expected value is the oracle's (ambiguities.md B2, B7, B8; decisions D28 to D30) and nothing accepts "either":
//  - a parameter above its cap (arity, Delay length, Clock period) is LimitExceeded, any other invalid parameter is
//    FormatCorrupt, and the Clock period is judged before its high width;
//  - the header counts are held to the limits first (LimitExceeded) and then, each on its own and not their sum, to the
//    bytes that are left (FormatCorrupt); a blob that fails later for another reason keeps that reason;
//  - the limits of the whole netlist (total Delay cells, then pins per net) are judged last, after ids, nextId, wires and
//    "no byte left over", so a blob that is corrupt anywhere is FormatCorrupt even when it also exceeds one of them;
//  - the first component whose record fails decides, in id order, and the object decode was called on is never touched;
//  - formatVersion 2 (02 section 6.5): a kind 10..15 in a v1 blob is FormatCorrupt when its record is read (before its
//    parameters), a v2 blob without one is FormatCorrupt after the last component (before nextId and the totals).
// Both engines run them: the reference decoder checks the table, the core is checked against the table.
// Not claimed: anything with several corrupt fields in which the spec does not order the checks (the earlier field wins).
#include <string>
#include <utility>
#include <vector>

#include "blob.hpp"
#include "engine.hpp"
#include "fnv.hpp"
#include "testkit.hpp"

namespace slgt {

namespace {

struct Probe {
  std::string what;
  Limits lim;
  std::vector<std::uint8_t> bytes;
  Status want = Status::Ok;
};

BlobComp comp(ComponentId id, const Spec& spec, unsigned seed = 0) { return BlobComp{id, spec, initialStateBytes(spec, seed, id)}; }

std::vector<std::uint8_t> blobOf(std::vector<BlobComp> comps, std::vector<Wire> wires, std::uint32_t nextId,
                                 std::uint16_t formatVersion = 0) {
  BlobData d;
  d.formatVersion = formatVersion;   // 0: the lowest that holds comps, as encode writes it
  d.nextId = nextId;
  d.comps = std::move(comps);
  d.wires = std::move(wires);
  return encodeBlob(d);
}

// header + body + tail with counts that need not match the body
std::vector<std::uint8_t> rawBlob(std::uint32_t nextId, std::uint32_t componentCount, std::uint32_t wireCount, const std::vector<std::uint8_t>& body) {
  ByteWriter w;
  for (const std::uint8_t m : {std::uint8_t{0x53}, std::uint8_t{0x4C}, std::uint8_t{0x47}, std::uint8_t{0x43}}) w.u8(m);
  w.u16(1);
  w.u16(1);
  w.u32(0);
  w.u64(0);
  w.u32(nextId);
  w.u32(componentCount);
  w.u32(wireCount);
  std::vector<std::uint8_t> out = w.bytes();
  out.insert(out.end(), body.begin(), body.end());
  out.resize(out.size() + kBlobTailBytes, 0);
  refreshTail(out);
  return out;
}

std::vector<std::uint8_t> recordOf(ComponentId id, const Spec& s) {
  ByteWriter w;
  w.u32(id);
  w.u8(static_cast<std::uint8_t>(s.kind));
  w.u16(s.p0);
  w.u16(s.p1);
  w.u16(s.p2);
  return w.bytes();
}

// one byte more than the blob holds, with the tail recomputed
std::vector<std::uint8_t> withTrailingByte(const std::vector<std::uint8_t>& blob) {
  std::vector<std::uint8_t> out(blob.begin(), blob.end() - static_cast<std::ptrdiff_t>(kBlobTailBytes));
  out.push_back(0x5A);
  out.resize(out.size() + kBlobTailBytes, 0);
  refreshTail(out);
  return out;
}

// the last wire record cut out and the tail recomputed, with the header still declaring it
std::vector<std::uint8_t> withoutLastWire(const std::vector<std::uint8_t>& blob) {
  std::vector<std::uint8_t> out(blob.begin(), blob.end() - static_cast<std::ptrdiff_t>(kBlobTailBytes + kBlobWireBytes));
  out.resize(out.size() + kBlobTailBytes, 0);
  refreshTail(out);
  return out;
}

Limits limitsWith(unsigned arity, unsigned delay, unsigned period) {
  Limits l;
  l.maxArity = u8(arity);
  l.maxDelay = u16(delay);
  l.maxClockPeriod = u16(period);
  return l;
}

// a blob of one component of the given spec, state at its seed 0
Probe oneComp(const std::string& what, const Limits& lim, const Spec& spec, Status want) {
  return Probe{what, lim, blobOf({comp(1, spec)}, {}, 2), want};
}

void run(Ctx& ctx, const EngineFactory& f, const std::vector<Probe>& probes) {
  BlobData victimData;
  victimData.nextId = 3;
  victimData.comps = {comp(1, specSensor()), comp(2, specNot(), 15)};
  victimData.wires = {makeWire(outPin(1), inPin(2, 0))};
  const std::vector<std::uint8_t> victimBytes = encodeBlob(victimData);
  for (const Probe& p : probes) {
    auto e = f.make(Limits{}, 0);
    if (e->loadBlob(victimBytes) != Status::Ok) {
      SLG_FAIL(ctx, "cannot load the victim blob");
      return;
    }
    const Status got = e->decodeDirect(p.bytes, p.lim);
    SLG_CHECK_MSG(ctx, got == p.want, cat(p.what, ": decode answered ", statusName(got), ", the spec says ", statusName(p.want), " (", p.bytes.size(), " bytes)"));
    if (got != Status::Ok) {
      SLG_CHECK_MSG(ctx, e->encode() == victimBytes, cat(p.what, ": a refused blob changed the object decode was called on"));
    } else {
      SLG_CHECK_MSG(ctx, e->encode() == p.bytes, cat(p.what, ": encode(decode(b)) != b"));
    }
  }
}

}  // namespace

SLG_PROPERTY(T12_decode_param_caps, 12,
             "a blob parameter above its cap is LimitExceeded, any other invalid parameter FormatCorrupt, the Clock period before its high width (ambiguities B2, B8)",
             RunOn::Both) {
  std::vector<Probe> probes;
  const Limits dflt;
  const Limits small = limitsWith(3, 4, 6);
  const Limits raised = limitsWith(12, 300, 5000);
  for (unsigned d : {256U, 257U, 300U, 65535U}) probes.push_back(oneComp(cat("Delay(", d, ") at the default cap"), dflt, specDelay(d), Status::LimitExceeded));
  for (unsigned k : {9U, 10U, 255U, 256U, 65535U}) probes.push_back(oneComp(cat("Gate k=", k, " at the default cap"), dflt, specGate(GateOp::Or, false, k), Status::LimitExceeded));
  const std::pair<unsigned, unsigned> clocks[] = {{4097, 1}, {4097, 4097}, {4097, 0}, {5000, 6000}, {65535, 1}, {65535, 65535}};
  for (const auto& [p, h] : clocks) {
    probes.push_back(oneComp(cat("Clock(", p, ",", h, ") at the default cap"), dflt, specClock(p, h), Status::LimitExceeded));
  }
  probes.push_back(oneComp("Delay(255) at the default cap", dflt, specDelay(255), Status::Ok));
  probes.push_back(oneComp("Gate k=8 at the default cap", dflt, specGate(GateOp::Xor, true, 8), Status::Ok));
  probes.push_back(oneComp("Clock(4096,2048) at the default cap", dflt, specClock(4096, 2048), Status::Ok));
  for (unsigned d : {5U, 255U, 256U, 300U}) probes.push_back(oneComp(cat("Delay(", d, ") with maxDelay 4"), small, specDelay(d), Status::LimitExceeded));
  for (unsigned k : {4U, 8U, 9U, 255U}) probes.push_back(oneComp(cat("Gate k=", k, " with maxArity 3"), small, specGate(GateOp::And, false, k), Status::LimitExceeded));
  for (unsigned h : {0U, 3U, 7U, 8U}) probes.push_back(oneComp(cat("Clock(7,", h, ") with maxClockPeriod 6"), small, specClock(7, h), Status::LimitExceeded));
  probes.push_back(oneComp("Clock(6,6) with maxClockPeriod 6: the period is allowed, the high width is not", small, specClock(6, 6), Status::FormatCorrupt));
  probes.push_back(oneComp("Clock(6,3) with maxClockPeriod 6", small, specClock(6, 3), Status::Ok));
  probes.push_back(oneComp("Delay(300) with maxDelay 300", raised, specDelay(300), Status::Ok));
  probes.push_back(oneComp("Delay(301) with maxDelay 300", raised, specDelay(301), Status::LimitExceeded));
  probes.push_back(oneComp("Gate k=12 with maxArity 12", raised, specGate(GateOp::Or, false, 12), Status::Ok));
  probes.push_back(oneComp("Gate k=13 with maxArity 12", raised, specGate(GateOp::Or, false, 13), Status::LimitExceeded));
  probes.push_back(oneComp("Clock(5000,2500) with maxClockPeriod 5000", raised, specClock(5000, 2500), Status::Ok));
  probes.push_back(oneComp("Clock(5001,6000) with maxClockPeriod 5000", raised, specClock(5001, 6000), Status::LimitExceeded));
  probes.push_back(oneComp("Clock(5000,5000) with maxClockPeriod 5000", raised, specClock(5000, 5000), Status::FormatCorrupt));
  // malformed parameters are FormatCorrupt even when a cap is exceeded too
  Spec s = specGate(GateOp::Or, false, 300);
  s.p0 = 3;
  probes.push_back(oneComp("Gate op 3 with k=300", dflt, s, Status::FormatCorrupt));
  s = specGate(GateOp::Xor, true, 9);
  s.p1 = 2;
  probes.push_back(oneComp("Gate inv 2 with k=9", dflt, s, Status::FormatCorrupt));
  s = specDelay(300);
  s.p1 = 1;
  probes.push_back(oneComp("Delay(300) with an unused parameter", dflt, s, Status::FormatCorrupt));
  s = specClock(5000, 2);
  s.p2 = 1;
  probes.push_back(oneComp("Clock(5000,2) with an unused parameter", dflt, s, Status::FormatCorrupt));
  probes.push_back(oneComp("Clock(1,1): period below 2", dflt, specClock(1, 1), Status::FormatCorrupt));
  probes.push_back(oneComp("Gate k=0", dflt, specGate(GateOp::And, false, 0), Status::FormatCorrupt));
  // the first record that fails decides, and a record is judged by its parameters before its state
  probes.push_back(Probe{"a corrupt record, then a parameter above its cap", dflt,
                         blobOf({BlobComp{1, specGate(GateOp::Or, false, 1), {7}}, comp(2, specDelay(300))}, {}, 3), Status::FormatCorrupt});
  probes.push_back(Probe{"a parameter above its cap, then a corrupt record", dflt,
                         blobOf({comp(1, specDelay(300)), BlobComp{2, specGate(GateOp::Or, false, 1), {7}}}, {}, 3), Status::LimitExceeded});
  probes.push_back(Probe{"a parameter above its cap with no state after it", dflt, rawBlob(2, 1, 0, recordOf(1, specDelay(300))), Status::LimitExceeded});
  probes.push_back(Probe{"a parameter above its cap with a corrupt state after it", dflt,
                         blobOf({BlobComp{1, specClock(5000, 2), {0xFF, 0xFF}}}, {}, 2), Status::LimitExceeded});
  run(ctx, factory, probes);
}

SLG_PROPERTY(T12_decode_check_order, 12,
             "decode judges the total Delay cells and the pins per net after every other check of the blob; each header count is held to the bytes left on its own (ambiguities B8)",
             RunOn::Both) {
  std::vector<Probe> probes;
  const Spec delay8 = specDelay(8);
  const auto cellsBlob = [&](std::vector<BlobComp> late, std::vector<Wire> wires, std::uint32_t nextId) {
    std::vector<BlobComp> comps = {comp(1, delay8), comp(2, delay8)};
    for (BlobComp& c : late) comps.push_back(std::move(c));
    return blobOf(std::move(comps), std::move(wires), nextId);
  };
  Limits cells;   // two Delay(8) exceed 10 cells
  cells.maxDelayCells = 10;
  Limits cellsExact;
  cellsExact.maxDelayCells = 16;
  const std::vector<Wire> oneWire = {makeWire(outPin(2), inPin(4, 0))};
  const std::vector<BlobComp> tail = {comp(3, specGate(GateOp::Or, false, 1)), comp(4, specActuator())};
  probes.push_back(Probe{"Delay cells over the total, nothing else wrong", cells, cellsBlob(tail, oneWire, 5), Status::LimitExceeded});
  probes.push_back(Probe{"Delay cells exactly at the total", cellsExact, cellsBlob(tail, oneWire, 5), Status::Ok});
  {
    BlobComp bad = comp(2, delay8);
    bad.state[0] = 16;
    probes.push_back(Probe{"the Delay that passes the total has a slot of 16", cells,
                           blobOf({comp(1, delay8), bad, tail[0], tail[1]}, oneWire, 5), Status::FormatCorrupt});
  }
  probes.push_back(Probe{"Delay cells over the total, then a Gate with state 7", cells,
                         cellsBlob({BlobComp{3, specGate(GateOp::Or, false, 1), {7}}, comp(4, specActuator())}, oneWire, 5), Status::FormatCorrupt});
  probes.push_back(Probe{"Delay cells over the total, then an Actuator with state 16", cells,
                         cellsBlob({comp(3, specGate(GateOp::Or, false, 1)), BlobComp{4, specActuator(), {16}}}, oneWire, 5), Status::FormatCorrupt});
  {
    BlobComp unknown = comp(4, specActuator());
    unknown.spec.kind = static_cast<Kind>(16);   // 10..15 exist from formatVersion 2 on; 16 in none
    unknown.state.clear();
    probes.push_back(Probe{"Delay cells over the total, then a kind that does not exist", cells, cellsBlob({tail[0], unknown}, {}, 5), Status::FormatCorrupt});
  }
  probes.push_back(Probe{"Delay cells over the total, then a parameter above its cap", cells,
                         cellsBlob({tail[0], comp(4, specDelay(300))}, {}, 5), Status::LimitExceeded});
  probes.push_back(Probe{"Delay cells over the total, then a malformed parameter", cells,
                         cellsBlob({tail[0], comp(4, [] { Spec g = specGate(GateOp::Or, false, 1); g.p0 = 3; return g; }())}, {}, 5), Status::FormatCorrupt});
  probes.push_back(Probe{"Delay cells over the total, then nextId at the highest id", cells, cellsBlob(tail, oneWire, 4), Status::FormatCorrupt});
  probes.push_back(Probe{"Delay cells over the total, then nextId 0", cells, cellsBlob(tail, oneWire, 0), Status::FormatCorrupt});
  probes.push_back(Probe{"Delay cells over the total, then an unnormalized wire", cells,
                         cellsBlob(tail, {Wire{inPin(4, 0), outPin(2)}}, 5), Status::FormatCorrupt});
  probes.push_back(Probe{"Delay cells over the total, then a wire to a pin that does not exist", cells,
                         cellsBlob(tail, {makeWire(outPin(2), inPin(3, 9))}, 5), Status::FormatCorrupt});
  probes.push_back(Probe{"Delay cells over the total, then a wire to a component that does not exist", cells,
                         cellsBlob(tail, {Wire{inPin(4, 0), outPin(77)}}, 5), Status::FormatCorrupt});
  probes.push_back(Probe{"Delay cells over the total, then a byte too many", cells, withTrailingByte(cellsBlob(tail, oneWire, 5)), Status::FormatCorrupt});
  probes.push_back(Probe{"Delay cells over the total, a wire declared and its bytes missing", cells, withoutLastWire(cellsBlob(tail, oneWire, 5)), Status::FormatCorrupt});

  // pins per net, the other total
  Limits pins;
  pins.maxNetPins = 3;
  const std::vector<BlobComp> fanout = {comp(1, specConst(5)), comp(2, specActuator()), comp(3, specActuator()), comp(4, specActuator())};
  const std::vector<Wire> star = {makeWire(outPin(1), inPin(2, 0)), makeWire(outPin(1), inPin(3, 0)), makeWire(outPin(1), inPin(4, 0))};
  probes.push_back(Probe{"a net of four pins with maxNetPins 3", pins, blobOf(fanout, star, 5), Status::LimitExceeded});
  probes.push_back(Probe{"a net of four pins, then a byte too many", pins, withTrailingByte(blobOf(fanout, star, 5)), Status::FormatCorrupt});
  probes.push_back(Probe{"a net of four pins, then nextId at the highest id", pins, blobOf(fanout, star, 4), Status::FormatCorrupt});
  probes.push_back(Probe{"a net of four pins, then an unnormalized wire", pins,
                         blobOf(fanout, {makeWire(outPin(1), inPin(2, 0)), makeWire(outPin(1), inPin(3, 0)), Wire{inPin(4, 0), outPin(1)}}, 5), Status::FormatCorrupt});
  probes.push_back(Probe{"a net of three pins with maxNetPins 3", pins, blobOf(fanout, {makeWire(outPin(1), inPin(2, 0)), makeWire(outPin(1), inPin(3, 0))}, 5), Status::Ok});
  Limits both = pins;
  both.maxDelayCells = 1;
  probes.push_back(Probe{"both totals exceeded", both, blobOf({comp(1, specConst(5)), comp(2, specActuator()), comp(3, specActuator()), comp(4, specActuator()), comp(5, specDelay(2))}, star, 6), Status::LimitExceeded});

  // each count against the bytes left, on its own and not their sum
  Limits maxDelay100;
  maxDelay100.maxDelay = 100;
  probes.push_back(Probe{"one component and one wire declared, one record of a Delay above maxDelay and nothing else", maxDelay100,
                         rawBlob(2, 1, 1, recordOf(1, specDelay(200))), Status::LimitExceeded});
  probes.push_back(Probe{"the same with no wire declared", maxDelay100, rawBlob(2, 1, 0, recordOf(1, specDelay(200))), Status::LimitExceeded});
  probes.push_back(Probe{"one component and one wire declared, one Delay(256) record and nothing else", Limits{}, rawBlob(2, 1, 1, recordOf(1, specDelay(256))), Status::LimitExceeded});
  probes.push_back(Probe{"one component and one wire declared, one valid Delay record without its state", Limits{}, rawBlob(2, 1, 1, recordOf(1, specDelay(2))), Status::FormatCorrupt});
  probes.push_back(Probe{"two components declared, bytes for one", Limits{}, rawBlob(3, 2, 0, recordOf(1, specSensor())), Status::FormatCorrupt});
  probes.push_back(Probe{"two wires declared, bytes for one", Limits{}, rawBlob(1, 0, 2, std::vector<std::uint8_t>(10, 0)), Status::FormatCorrupt});
  Limits few;
  few.maxComponents = 3;
  few.maxWires = 3;
  probes.push_back(Probe{"more components than the limit, and than the bytes", few, rawBlob(1, 4, 0, {}), Status::LimitExceeded});
  probes.push_back(Probe{"more wires than the limit, and than the bytes", few, rawBlob(1, 0, 4, {}), Status::LimitExceeded});
  probes.push_back(Probe{"components within the limit but not within the bytes", few, rawBlob(1, 3, 0, {}), Status::FormatCorrupt});
  run(ctx, factory, probes);
}

SLG_PROPERTY(T12_decode_core_v2, 12,
             "formatVersion 2: kinds 10..15 only in v2, v2 only with one of them, their parameters (Pulse length capped) and states judged like the rest (02 sections 6.3 and 6.5)",
             RunOn::Both) {
  std::vector<Probe> probes;
  const Limits dflt;
  const Spec v2Specs[] = {specEdge(EdgeMode::Rising), specEdge(EdgeMode::Falling), specEdge(EdgeMode::Both), specPulse(1), specPulse(4096),
                          specCounter(1, CounterMode::Clamp), specCounter(15, CounterMode::Wrap), specRandom(), specDLatch(),
                          specBit(0), specBit(3)};
  for (const Spec& sp : v2Specs) {
    probes.push_back(Probe{cat(kindToken(sp.kind), " p0=", sp.p0, " in a v2 blob"), dflt, blobOf({comp(1, sp)}, {}, 2, 2), Status::Ok});
    probes.push_back(Probe{cat(kindToken(sp.kind), " p0=", sp.p0, " in a v1 blob"), dflt, blobOf({comp(1, sp)}, {}, 2, 1), Status::FormatCorrupt});
  }
  // the version check of a kind comes before its parameters: in v1 a Pulse above its cap is corrupt, in v2 over the cap
  probes.push_back(Probe{"Pulse(4097) in a v2 blob", dflt, blobOf({comp(1, specPulse(4097))}, {}, 2, 2), Status::LimitExceeded});
  probes.push_back(Probe{"Pulse(4097) in a v1 blob", dflt, blobOf({comp(1, specPulse(4097))}, {}, 2, 1), Status::FormatCorrupt});
  probes.push_back(Probe{"Pulse(65535) with no state after it", dflt,
                         [] { std::vector<std::uint8_t> b = rawBlob(2, 1, 0, recordOf(1, specPulse(65535))); b[4] = 2; refreshTail(b); return b; }(),
                         Status::LimitExceeded});
  Limits pulse10;
  pulse10.maxPulse = 10;
  probes.push_back(Probe{"Pulse(10) with maxPulse 10", pulse10, blobOf({comp(1, specPulse(10))}, {}, 2), Status::Ok});
  probes.push_back(Probe{"Pulse(11) with maxPulse 10", pulse10, blobOf({comp(1, specPulse(11))}, {}, 2), Status::LimitExceeded});
  // malformed parameters: FormatCorrupt, ahead of the Pulse cap too
  const auto withParams = [](Spec sp, unsigned p0, unsigned p1, unsigned p2) {
    sp.p0 = u16(p0);
    sp.p1 = u16(p1);
    sp.p2 = u16(p2);
    return sp;
  };
  const std::pair<const char*, Spec> malformed[] = {
      {"Pulse(0)", withParams(specPulse(1), 0, 0, 0)},
      {"Pulse(5000) with an unused parameter", withParams(specPulse(1), 5000, 1, 0)},
      {"Edge mode 3", withParams(specEdge(EdgeMode::Rising), 3, 0, 0)},
      {"Edge with p1 = 1", withParams(specEdge(EdgeMode::Rising), 0, 1, 0)},
      {"Counter M = 0", withParams(specCounter(1, CounterMode::Clamp), 0, 0, 0)},
      {"Counter M = 16 (M is a nibble, not a cap)", withParams(specCounter(1, CounterMode::Clamp), 16, 0, 0)},
      {"Counter mode 2", withParams(specCounter(3, CounterMode::Clamp), 3, 2, 0)},
      {"Counter with p2 = 1", withParams(specCounter(3, CounterMode::Clamp), 3, 0, 1)},
      {"Random with p0 = 1", withParams(specRandom(), 1, 0, 0)},
      {"DLatch with p1 = 1", withParams(specDLatch(), 0, 1, 0)},
      {"Bit(4)", withParams(specBit(0), 4, 0, 0)},
      {"Bit with p2 = 1", withParams(specBit(0), 1, 0, 1)}};
  for (const auto& [what, sp] : malformed) {
    probes.push_back(Probe{what, dflt, blobOf({BlobComp{1, sp, initialStateBytes(sp, 0, 1)}}, {}, 2, 2), Status::FormatCorrupt});
  }
  // states out of their domain
  const std::pair<const char*, BlobComp> states[] = {
      {"Edge p = 3", BlobComp{1, specEdge(EdgeMode::Both), {0, 3}}},
      {"Edge q = 7", BlobComp{1, specEdge(EdgeMode::Both), {7, 0}}},
      {"Pulse(300) c = 301", BlobComp{1, specPulse(300), {45, 1, 0}}},
      {"Pulse(3) p = 2", BlobComp{1, specPulse(3), {0, 0, 2}}},
      {"Counter(5) c = 6", BlobComp{1, specCounter(5, CounterMode::Wrap), {6, 0, 0}}},
      {"Counter(5) b = 2", BlobComp{1, specCounter(5, CounterMode::Wrap), {0, 0, 2}}},
      {"DLatch 16", BlobComp{1, specDLatch(), {16}}},
      {"Bit 7", BlobComp{1, specBit(1), {7}}}};
  for (const auto& [what, c] : states) probes.push_back(Probe{what, dflt, blobOf({c}, {}, 2, 2), Status::FormatCorrupt});
  probes.push_back(Probe{"Edge 0/2 (no previous sample)", dflt, blobOf({BlobComp{1, specEdge(EdgeMode::Falling), {15, 2}}}, {}, 2, 2), Status::Ok});
  probes.push_back(Probe{"Pulse(300) c = 300", dflt, blobOf({BlobComp{1, specPulse(300), {44, 1, 1}}}, {}, 2, 2), Status::Ok});
  probes.push_back(Probe{"Random with every byte 0xFF", dflt,
                         blobOf({BlobComp{1, specRandom(), std::vector<std::uint8_t>(8, 0xFF)}}, {}, 2, 2), Status::Ok});
  // v2 without a core v2 kind: corrupt right after the last component, before nextId and the totals of the netlist
  probes.push_back(Probe{"a v1 netlist written as v2", dflt, blobOf({comp(1, specSensor()), comp(2, specNot(), 15)}, {}, 3, 2), Status::FormatCorrupt});
  probes.push_back(Probe{"an empty netlist written as v2", dflt, blobOf({}, {}, 1, 2), Status::FormatCorrupt});
  Limits cells;
  cells.maxDelayCells = 10;
  probes.push_back(Probe{"a v1 netlist written as v2, over the Delay cells as well", cells,
                         blobOf({comp(1, specDelay(8)), comp(2, specDelay(8))}, {}, 3, 2), Status::FormatCorrupt});
  probes.push_back(Probe{"a v1 netlist written as v2 with a parameter above its cap", dflt,
                         blobOf({comp(1, specDelay(300))}, {}, 2, 2), Status::LimitExceeded});
  probes.push_back(Probe{"core v2 kinds in v2, over the Delay cells", cells,
                         blobOf({comp(1, specDelay(8)), comp(2, specDelay(8)), comp(3, specBit(0))}, {}, 4, 2), Status::LimitExceeded});
  // a kind 10..15 in v1 is judged when its record is read: an earlier corrupt record decides, a later one does not
  probes.push_back(Probe{"a Gate with state 7, then an Edge, in v1", dflt,
                         blobOf({BlobComp{1, specGate(GateOp::Or, false, 1), {7}}, comp(2, specEdge(EdgeMode::Rising))}, {}, 3, 1), Status::FormatCorrupt});
  probes.push_back(Probe{"a Delay above its cap, then an Edge, in v1", dflt,
                         blobOf({comp(1, specDelay(300)), comp(2, specEdge(EdgeMode::Rising))}, {}, 3, 1), Status::LimitExceeded});
  // the versions themselves
  probes.push_back(Probe{"formatVersion 3", dflt, blobOf({comp(1, specBit(0))}, {}, 2, 3), Status::FormatTooNew});
  probes.push_back(Probe{"formatVersion 65535", dflt, blobOf({comp(1, specBit(0))}, {}, 2, 0xFFFF), Status::FormatTooNew});
  probes.push_back(Probe{"formatVersion 0", dflt,
                         [&] { std::vector<std::uint8_t> b = blobOf({comp(1, specBit(0))}, {}, 2, 2); b[4] = 0; refreshTail(b); return b; }(),
                         Status::FormatCorrupt});
  run(ctx, factory, probes);
}

}  // namespace slgt
