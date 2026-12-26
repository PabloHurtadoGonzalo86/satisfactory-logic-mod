#pragma once

#include <cstdint>

#include "slg/netlist.hpp"
#include "slg/types.hpp"

namespace slg {

// What a cable a player strings between two pins would be. The core itself allows more (01 section 2.2: any two pins,
// a net reads the max of its drivers); a cable is one output into one free input, so two outputs never merge.
enum class CableVerdict : std::uint8_t {
  Ok,
  AlreadyThere,      // this very wire is in the netlist: a success for a cable that a save or a command got ahead of
  NotOutputToInput,  // two outputs or two inputs
  InputTaken,        // the input has any other wire in the netlist, whether or not a cable shows it
  SamePart,
  UnknownPart,
  BadPin
};

// The order of the ends does not matter. When several refusals apply the first of these is given: UnknownPart, BadPin,
// SamePart, NotOutputToInput, InputTaken. Ok says nothing about Limits: Netlist::apply still judges those.
CableVerdict judgeCable(const Netlist&, Pin a, Pin b) noexcept;

}  // namespace slg
