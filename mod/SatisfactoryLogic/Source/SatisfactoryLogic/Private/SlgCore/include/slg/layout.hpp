#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "slg/types.hpp"

namespace slg {

// Where to draw each part of a circuit. It works on plain ids and edges, not on a Netlist, because a client draws from
// a snapshot and has no simulator.
struct LayoutEdge {
  ComponentId from, to;  // from the part that drives to the part that reads
};
struct LayoutCell {
  ComponentId id;
  std::uint32_t column, row;
};

// One cell per distinct id, in ascending id; no two share a place. Column = signal depth: the longest path from a part
// that reads nothing, leaving out the edges that close a loop. Rows keep each connected circuit in a band of its own,
// in order of its smallest id. The result does not depend on the order or the repetition of ids and edges; an edge
// with an end outside `ids`, or from a part to itself, is ignored.
std::vector<LayoutCell> layoutCircuit(std::span<const ComponentId> ids, std::span<const LayoutEdge> edges);

}  // namespace slg
