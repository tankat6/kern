#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace kern {

// Identifier assigned by the caller to each stored vector.
using VectorId = std::uint64_t;

// Read-only, non-owning view over a vector's components.
using VectorView = std::span<const float>;

// Distance metric used to compare vectors.
//
// Convention (see docs/adr/0001-distance-conventions.md): every metric is
// expressed as a *distance*, so for all metrics a smaller value means
// "more similar". Search code never needs to know which metric it is using.
enum class Metric : std::uint8_t {
  kL2 = 0,            // squared Euclidean distance, range [0, +inf)
  kInnerProduct = 1,  // negated dot product, range (-inf, +inf)
  kCosine = 2,        // 1 - cosine similarity, range [0, 2]
};

// Human-readable metric name, e.g. for logs and benchmark reports.
std::string_view to_string(Metric metric) noexcept;

}  // namespace kern
