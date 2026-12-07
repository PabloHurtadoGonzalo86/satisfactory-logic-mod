#include "spec_rules.hpp"

namespace slg::internal {
namespace {

bool isNibbleMask(std::uint8_t v) noexcept { return v == 0 || v == 15; }

}  // namespace

bool validKindByte(std::uint8_t raw) noexcept {
  return raw >= static_cast<std::uint8_t>(Kind::Const) && raw <= static_cast<std::uint8_t>(Kind::Bit);
}

bool isCoreV2Kind(Kind kind) noexcept { return static_cast<std::uint8_t>(kind) > static_cast<std::uint8_t>(Kind::Clock); }

bool kindInFormat(Kind kind, std::uint16_t formatVersion) noexcept { return formatVersion != 1 || !isCoreV2Kind(kind); }

std::uint8_t inputCount(const Spec& spec) noexcept {
  switch (spec.kind) {
    case Kind::Const:
    case Kind::Sensor:
    case Kind::Clock:
      return 0;
    case Kind::Actuator:
    case Kind::Delay:
    case Kind::Toggle:
    case Kind::Edge:
    case Kind::Pulse:
    case Kind::Random:
    case Kind::Bit:
      return 1;
    case Kind::Compare:
    case Kind::Latch:
    case Kind::DLatch:
      return 2;
    case Kind::Counter:
      return 3;
    case Kind::Gate:
      return static_cast<std::uint8_t>(spec.p2);
  }
  return 0;
}

bool hasOutput(Kind kind) noexcept { return kind != Kind::Actuator; }

bool pinExists(const Spec& spec, std::uint8_t index) noexcept {
  if (index == kOut) return hasOutput(spec.kind);
  return index < inputCount(spec);
}

Status validateParams(const Spec& spec, const Limits& limits) noexcept {
  switch (spec.kind) {
    case Kind::Const:
      if (spec.p1 != 0 || spec.p2 != 0 || spec.p0 > 15) return Status::BadSpec;
      return Status::Ok;
    case Kind::Sensor:
    case Kind::Actuator:
    case Kind::Random:
    case Kind::DLatch:
    case Kind::Latch:
    case Kind::Toggle:
      return (spec.p0 == 0 && spec.p1 == 0 && spec.p2 == 0) ? Status::Ok : Status::BadSpec;
    case Kind::Gate:
      if (spec.p0 > static_cast<std::uint16_t>(GateOp::Xor) || spec.p1 > 1 || spec.p2 == 0) return Status::BadSpec;
      return spec.p2 > limits.maxArity ? Status::LimitExceeded : Status::Ok;
    case Kind::Delay:
      if (spec.p1 != 0 || spec.p2 != 0 || spec.p0 == 0) return Status::BadSpec;
      return spec.p0 > limits.maxDelay ? Status::LimitExceeded : Status::Ok;
    case Kind::Compare:
      if (spec.p1 != 0 || spec.p2 != 0 || spec.p0 > static_cast<std::uint16_t>(CompareMode::Subtract)) {
        return Status::BadSpec;
      }
      return Status::Ok;
    case Kind::Edge:
      return (spec.p1 == 0 && spec.p2 == 0 && spec.p0 <= static_cast<std::uint16_t>(EdgeMode::Both)) ? Status::Ok
                                                                                                    : Status::BadSpec;
    case Kind::Pulse:
      // 01 section 7: n = 0 or an unused parameter is malformed before the length is held to its cap.
      if (spec.p1 != 0 || spec.p2 != 0 || spec.p0 == 0) return Status::BadSpec;
      return spec.p0 > limits.maxPulse ? Status::LimitExceeded : Status::Ok;
    case Kind::Counter:
      // M in 1..15 is the catalog domain (the count is a nibble), not a cap: no Limits field, so BadSpec above it.
      if (spec.p2 != 0 || spec.p0 == 0 || spec.p0 > 15) return Status::BadSpec;
      return spec.p1 <= static_cast<std::uint16_t>(CounterMode::Wrap) ? Status::Ok : Status::BadSpec;
    case Kind::Bit:
      return (spec.p1 == 0 && spec.p2 == 0 && spec.p0 <= 3) ? Status::Ok : Status::BadSpec;
    case Kind::Clock:
      // 01 section 7: over its cap the period is LimitExceeded even when the high width is invalid as well.
      if (spec.p0 < 2 || spec.p2 != 0) return Status::BadSpec;
      if (spec.p0 > limits.maxClockPeriod) return Status::LimitExceeded;
      return (spec.p1 < 1 || spec.p1 >= spec.p0) ? Status::BadSpec : Status::Ok;
  }
  return Status::BadSpec;
}

bool seedInDomain(const Spec& spec, std::uint16_t seed) noexcept {
  switch (spec.kind) {
    case Kind::Const:
    case Kind::Sensor:
      return seed == 0;
    case Kind::Gate:
    case Kind::Latch:
    case Kind::Toggle:
    case Kind::Edge:
    case Kind::Bit:
      return seed == 0 || seed == 15;
    case Kind::Delay:
    case Kind::Compare:
    case Kind::Actuator:
    case Kind::DLatch:
      return seed <= 15;
    case Kind::Clock:
      return seed < spec.p0;
    case Kind::Pulse:
    case Kind::Counter:
      return seed <= spec.p0;  // ticks left high (Pulse) or the count (Counter)
    case Kind::Random:
      return true;  // any u16; the state is derived from it and the id
  }
  return false;
}

std::uint32_t stateSize(const Spec& spec) noexcept {
  switch (spec.kind) {
    case Kind::Const:
    case Kind::Sensor:
      return 0;
    case Kind::Actuator:
    case Kind::Gate:
    case Kind::Compare:
    case Kind::Latch:
    case Kind::DLatch:
    case Kind::Bit:
      return 1;
    case Kind::Toggle:
    case Kind::Clock:
    case Kind::Edge:
      return 2;
    case Kind::Pulse:
    case Kind::Counter:
      return 3;
    case Kind::Random:
      return 8;
    case Kind::Delay:
      return spec.p0;
  }
  return 0;
}

void writeInitialState(const Spec& spec, ComponentId id, std::uint16_t seed, std::span<std::uint8_t> dst) noexcept {
  const auto value = static_cast<std::uint8_t>(seed & 0xFFu);
  switch (spec.kind) {
    case Kind::Const:
    case Kind::Sensor:
      break;
    case Kind::Actuator:
    case Kind::Gate:
    case Kind::Compare:
    case Kind::Latch:
      dst[0] = value;
      break;
    case Kind::Toggle:
      dst[0] = value;
      dst[1] = 1;  // the first tick must not see an edge (01 section 6.2)
      break;
    case Kind::Clock:
      dst[0] = static_cast<std::uint8_t>(seed & 0xFFu);
      dst[1] = static_cast<std::uint8_t>((seed >> 8) & 0xFFu);
      break;
    case Kind::Delay:
      for (std::uint8_t& cell : dst) cell = value;
      break;
    case Kind::Edge:
      dst[0] = value;
      dst[1] = 2;  // no previous sample: the first tick sees no edge in any mode (01 section 6.2)
      break;
    case Kind::Pulse:
      dst[0] = static_cast<std::uint8_t>(seed & 0xFFu);
      dst[1] = static_cast<std::uint8_t>((seed >> 8) & 0xFFu);
      dst[2] = 1;  // like the Toggle: no rising edge on the first tick
      break;
    case Kind::Counter:
      dst[0] = value;
      dst[1] = 1;  // up and down pins, like the Toggle
      dst[2] = 1;
      break;
    case Kind::Random: {
      const std::uint64_t start = randomStart(id, seed);
      for (unsigned k = 0; k < 8; ++k) dst[k] = static_cast<std::uint8_t>((start >> (8 * k)) & 0xFFu);
      break;
    }
    case Kind::DLatch:
    case Kind::Bit:
      dst[0] = value;
      break;
  }
}

bool stateInDomain(const Spec& spec, std::span<const std::uint8_t> state) noexcept {
  switch (spec.kind) {
    case Kind::Const:
    case Kind::Sensor:
      return true;
    case Kind::Actuator:
    case Kind::Compare:
      return state[0] <= 15;
    case Kind::Gate:
    case Kind::Latch:
      return isNibbleMask(state[0]);
    case Kind::Toggle:
      return isNibbleMask(state[0]) && state[1] <= 1;
    case Kind::Clock: {
      const unsigned phase = static_cast<unsigned>(state[0]) | (static_cast<unsigned>(state[1]) << 8);
      return phase < spec.p0;
    }
    case Kind::Delay:
      for (const std::uint8_t cell : state) {
        if (cell > 15) return false;
      }
      return true;
    case Kind::Edge:
      return isNibbleMask(state[0]) && state[1] <= 2;
    case Kind::Pulse: {
      const unsigned left = static_cast<unsigned>(state[0]) | (static_cast<unsigned>(state[1]) << 8);
      return left <= spec.p0 && state[2] <= 1;
    }
    case Kind::Counter:
      return state[0] <= spec.p0 && state[1] <= 1 && state[2] <= 1;
    case Kind::Random:
      return true;
    case Kind::DLatch:
      return state[0] <= 15;
    case Kind::Bit:
      return isNibbleMask(state[0]);
  }
  return false;
}

}  // namespace slg::internal
