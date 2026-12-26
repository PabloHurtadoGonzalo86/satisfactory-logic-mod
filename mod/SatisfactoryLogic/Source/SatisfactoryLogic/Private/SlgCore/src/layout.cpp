#include "slg/layout.hpp"

#include <algorithm>
#include <cstddef>

namespace slg {
namespace layout_detail {
namespace {

// Everything below works on positions in the ascending list of distinct ids, so the caller's order cannot leak in.
struct Link {
  std::size_t from = 0;
  std::size_t to = 0;
  bool feedback = false;  // closes a loop: drawn, but no part of the depth
};

struct Graph {
  std::vector<ComponentId> ids;
  std::vector<Link> links;         // by (from, to), unique
  std::vector<std::size_t> first;  // links of node i are first[i] .. first[i + 1]
};

Graph buildGraph(std::span<const ComponentId> ids, std::span<const LayoutEdge> edges) {
  Graph graph;
  graph.ids.assign(ids.begin(), ids.end());
  std::stable_sort(graph.ids.begin(), graph.ids.end());
  graph.ids.erase(std::unique(graph.ids.begin(), graph.ids.end()), graph.ids.end());

  const std::size_t count = graph.ids.size();
  const auto indexOf = [&graph, count](ComponentId id) noexcept {
    const auto it = std::lower_bound(graph.ids.begin(), graph.ids.end(), id);
    return it != graph.ids.end() && *it == id ? static_cast<std::size_t>(it - graph.ids.begin()) : count;
  };
  graph.links.reserve(edges.size());
  for (const LayoutEdge& edge : edges) {
    const std::size_t from = indexOf(edge.from);
    const std::size_t to = indexOf(edge.to);
    if (from == count || to == count || from == to) continue;
    graph.links.push_back(Link{from, to, false});
  }
  std::stable_sort(graph.links.begin(), graph.links.end(), [](const Link& x, const Link& y) {
    return x.from != y.from ? x.from < y.from : x.to < y.to;
  });
  graph.links.erase(std::unique(graph.links.begin(), graph.links.end(),
                                [](const Link& x, const Link& y) { return x.from == y.from && x.to == y.to; }),
                    graph.links.end());

  graph.first.assign(count + 1, 0);
  for (const Link& link : graph.links) ++graph.first[link.from + 1];
  for (std::size_t i = 0; i < count; ++i) graph.first[i + 1] += graph.first[i];
  return graph;
}

// Marks the links that close a loop and returns the nodes in an order where every other link goes forward. A stack of
// its own instead of recursion: a chain can be as long as the circuit.
std::vector<std::size_t> cutLoops(Graph& graph) {
  enum class Visit : std::uint8_t { New, Open, Done };
  const std::size_t count = graph.ids.size();
  std::vector<Visit> visits(count, Visit::New);
  std::vector<std::size_t> cursor(graph.first.begin(), graph.first.end() - 1);
  std::vector<std::size_t> open;
  std::vector<std::size_t> finished;
  finished.reserve(count);

  const auto walkFrom = [&](std::size_t root) {
    if (visits[root] != Visit::New) return;
    visits[root] = Visit::Open;
    open.push_back(root);
    while (!open.empty()) {
      const std::size_t node = open.back();
      if (cursor[node] == graph.first[node + 1]) {
        visits[node] = Visit::Done;
        finished.push_back(node);
        open.pop_back();
        continue;
      }
      Link& link = graph.links[cursor[node]++];
      if (visits[link.to] == Visit::New) {
        visits[link.to] = Visit::Open;
        open.push_back(link.to);
      } else if (visits[link.to] == Visit::Open) {
        link.feedback = true;
      }
    }
  };

  // From the parts nothing drives first: a loop is then cut where it returns to the part the signal enters by, and not
  // wherever its smallest id happens to be.
  std::vector<std::uint8_t> driven(count, 0);
  for (const Link& link : graph.links) driven[link.to] = 1;
  for (std::size_t i = 0; i < count; ++i) {
    if (driven[i] == 0) walkFrom(i);
  }
  for (std::size_t i = 0; i < count; ++i) walkFrom(i);

  std::reverse(finished.begin(), finished.end());
  return finished;
}

// The smallest node of the connected circuit each node belongs to, whatever the direction of the links.
std::vector<std::size_t> bandsOf(const Graph& graph) {
  std::vector<std::size_t> parent(graph.ids.size());
  for (std::size_t i = 0; i < parent.size(); ++i) parent[i] = i;
  const auto rootOf = [&parent](std::size_t node) noexcept {
    while (parent[node] != node) {
      parent[node] = parent[parent[node]];
      node = parent[node];
    }
    return node;
  };
  for (const Link& link : graph.links) {
    const std::size_t x = rootOf(link.from);
    const std::size_t y = rootOf(link.to);
    parent[std::max(x, y)] = std::min(x, y);
  }
  for (std::size_t i = 0; i < parent.size(); ++i) parent[i] = rootOf(i);
  return parent;
}

}  // namespace
}  // namespace layout_detail

std::vector<LayoutCell> layoutCircuit(std::span<const ComponentId> ids, std::span<const LayoutEdge> edges) {
  layout_detail::Graph graph = layout_detail::buildGraph(ids, edges);
  const std::size_t count = graph.ids.size();
  const std::vector<std::size_t> forward = layout_detail::cutLoops(graph);
  const std::vector<std::size_t> band = layout_detail::bandsOf(graph);

  std::vector<LayoutCell> cells(count);
  for (std::size_t i = 0; i < count; ++i) cells[i] = LayoutCell{graph.ids[i], 0, 0};
  for (const std::size_t node : forward) {
    for (std::size_t k = graph.first[node]; k < graph.first[node + 1]; ++k) {
      const layout_detail::Link& link = graph.links[k];
      if (!link.feedback) cells[link.to].column = std::max(cells[link.to].column, cells[node].column + 1);
    }
  }

  // Band by band and column by column. Inside a column the parts follow the mean row of what drives them, which keeps
  // most wires from crossing; ties go by id.
  std::vector<std::size_t> order(count);
  for (std::size_t i = 0; i < count; ++i) order[i] = i;
  std::stable_sort(order.begin(), order.end(), [&band, &cells](std::size_t x, std::size_t y) {
    return band[x] != band[y] ? band[x] < band[y] : cells[x].column < cells[y].column;
  });
  std::vector<std::uint64_t> rowSum(count, 0);
  std::vector<std::uint64_t> rowCount(count, 0);
  std::uint32_t bandTop = 0;
  std::uint32_t nextTop = 0;
  std::size_t begin = 0;
  while (begin < count) {
    const std::size_t head = order[begin];
    if (begin == 0 || band[order[begin - 1]] != band[head]) bandTop = nextTop;
    std::size_t end = begin;
    while (end < count && band[order[end]] == band[head] && cells[order[end]].column == cells[head].column) ++end;
    std::stable_sort(order.begin() + static_cast<std::ptrdiff_t>(begin), order.begin() + static_cast<std::ptrdiff_t>(end),
                     [&rowSum, &rowCount](std::size_t x, std::size_t y) {
                       return rowSum[x] * rowCount[y] < rowSum[y] * rowCount[x];
                     });
    for (std::size_t i = begin; i < end; ++i) {
      const std::size_t node = order[i];
      cells[node].row = bandTop + static_cast<std::uint32_t>(i - begin);
      nextTop = std::max(nextTop, cells[node].row + 1);
      for (std::size_t k = graph.first[node]; k < graph.first[node + 1]; ++k) {
        const layout_detail::Link& link = graph.links[k];
        if (link.feedback) continue;
        rowSum[link.to] += cells[node].row;
        ++rowCount[link.to];
      }
    }
    begin = end;
  }
  return cells;
}

}  // namespace slg
