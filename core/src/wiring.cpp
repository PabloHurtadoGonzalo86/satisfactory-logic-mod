#include "slg/wiring.hpp"

#include <cstddef>

#include "internal/nets.hpp"
#include "internal/spec_rules.hpp"

namespace slg {

CableVerdict judgeCable(const Netlist& netlist, Pin a, Pin b) noexcept {
  const auto comps = netlist.components();
  const std::size_t slotA = internal::findSlot(comps, a.component);
  const std::size_t slotB = internal::findSlot(comps, b.component);
  if (slotA == internal::kNoSlot || slotB == internal::kNoSlot) return CableVerdict::UnknownPart;
  if (!internal::pinExists(comps[slotA].second, a.index) || !internal::pinExists(comps[slotB].second, b.index)) {
    return CableVerdict::BadPin;
  }
  if (a.component == b.component) return CableVerdict::SamePart;
  if ((a.index == kOut) == (b.index == kOut)) return CableVerdict::NotOutputToInput;

  const Pin output = a.index == kOut ? a : b;
  const Pin input = a.index == kOut ? b : a;
  // The whole list is read before answering "taken": commands may leave other wires on the input next to this very one,
  // and a wire between two inputs also occupies both.
  bool taken = false;
  for (const Wire& wire : netlist.wires()) {
    if (wire.a != input && wire.b != input) continue;
    if (wire.a == output || wire.b == output) return CableVerdict::AlreadyThere;
    taken = true;
  }
  return taken ? CableVerdict::InputTaken : CableVerdict::Ok;
}

}  // namespace slg
