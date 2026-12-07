#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "slg/types.hpp"

namespace slg::internal {

inline constexpr ComponentId kIdSentinel = 0xFFFFFFFF;  // never a valid id; nextId may reach it

bool validKindByte(std::uint8_t raw) noexcept;  // any kind of the catalog, 1..15
// Kinds 10..15 (core v2, 01 section 3.1) only exist from blob formatVersion 2 on (02 section 6.5).
bool isCoreV2Kind(Kind) noexcept;
bool kindInFormat(Kind, std::uint16_t formatVersion) noexcept;
std::uint8_t inputCount(const Spec&) noexcept;
bool hasOutput(Kind) noexcept;
bool pinExists(const Spec&, std::uint8_t index) noexcept;

// Parameters only (no seed): BadSpec when malformed, LimitExceeded when arity, Delay length, Clock period or Pulse length
// is over its `Limits` cap (whatever the catalog range says; 01 section 7).
Status validateParams(const Spec&, const Limits&) noexcept;
bool seedInDomain(const Spec&, std::uint16_t seed) noexcept;

// Canonical state bytes (02 section 6.1). Creation reads the id only for a Random (01 section 6.1); step never does.
std::uint32_t stateSize(const Spec&) noexcept;
void writeInitialState(const Spec&, ComponentId id, std::uint16_t seed, std::span<std::uint8_t> dst) noexcept;
bool stateInDomain(const Spec&, std::span<const std::uint8_t> state) noexcept;

// Random (01 section 3.1): the SplitMix64 increment and finalizer, all arithmetic modulo 2^64.
inline constexpr std::uint64_t kRandomGamma = 0x9E3779B97F4A7C15u;

constexpr std::uint64_t randomMix(std::uint64_t z) noexcept {
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
  return z ^ (z >> 31);
}

// State of a Random created with this id and seed: mix(id * 65536 + seed).
constexpr std::uint64_t randomStart(ComponentId id, std::uint16_t seed) noexcept {
  return randomMix((std::uint64_t{id} << 16) | std::uint64_t{seed});
}

// The output nibble of a Random state: the top four bits of mix(s).
constexpr std::uint8_t randomOutput(std::uint64_t state) noexcept {
  return static_cast<std::uint8_t>(randomMix(state) >> 60);
}

}  // namespace slg::internal
