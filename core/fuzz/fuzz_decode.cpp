// libFuzzer target (make fuzz, clang only): decode must accept or reject any byte string without a sanitizer report,
// every accepted blob must round-trip (I6: encode(decode(b)) == b, 02 section 6), and the decoded world must step with
// its sensors at 0 and at 15 and still encode to a blob that decodes.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <vector>

#include "slg/simulator.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const std::span<const std::uint8_t> bytes(data, size);
  slg::Simulator sim;
  if (slg::Simulator::decode(bytes, slg::Limits{}, sim) != slg::Status::Ok) return 0;

  const std::vector<std::uint8_t> again = sim.encode();
  if (!std::equal(again.begin(), again.end(), bytes.begin(), bytes.end())) std::abort();

  std::vector<slg::Signal> samples(sim.sensorIds().size(), slg::Signal{0});
  for (int i = 0; i < 4; ++i) {
    if (sim.step(samples) != slg::Status::Ok) std::abort();
    std::fill(samples.begin(), samples.end(), static_cast<slg::Signal>(i % 2 == 0 ? 15 : 0));
  }

  const std::vector<std::uint8_t> after = sim.encode();
  slg::Simulator back;
  if (slg::Simulator::decode(after, slg::Limits{}, back) != slg::Status::Ok) std::abort();
  if (back.encode() != after) std::abort();
  return 0;
}
