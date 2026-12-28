#include "kern/distance.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>

namespace kern {

std::string_view to_string(Metric metric) noexcept {
  switch (metric) {
    case Metric::kL2:
      return "l2";
    case Metric::kInnerProduct:
      return "inner_product";
    case Metric::kCosine:
      return "cosine";
  }
  return "unknown";
}

void validate_vector(VectorView v) {
  if (v.empty()) {
    throw std::invalid_argument("vector must have at least one dimension");
  }
  const auto bad = std::find_if(v.begin(), v.end(), [](float x) { return !std::isfinite(x); });
  if (bad != v.end()) {
    const auto index = static_cast<std::size_t>(bad - v.begin());
    throw std::invalid_argument("vector component " + std::to_string(index) + " is not finite");
  }
}

void validate_same_dimension(VectorView a, VectorView b) {
  if (a.empty() || b.empty()) {
    throw std::invalid_argument("vectors must have at least one dimension");
  }
  if (a.size() != b.size()) {
    throw std::invalid_argument("dimension mismatch: " + std::to_string(a.size()) + " vs " +
                                std::to_string(b.size()));
  }
}

namespace {

// Full validation for the public two-vector functions. Dimensions are checked
// first so a mismatch is reported even if a vector also contains NaN.
void validate_pair(VectorView a, VectorView b) {
  validate_same_dimension(a, b);
  validate_vector(a);
  validate_vector(b);
}

// Unchecked kernels. Simple indexed loops so the compiler can auto-vectorize.
float l2_squared_unchecked(const float* a, const float* b, std::size_t n) {
  float sum = 0.0F;
  for (std::size_t i = 0; i < n; ++i) {
    const float d = a[i] - b[i];
    sum += d * d;
  }
  return sum;
}

float dot_unchecked(const float* a, const float* b, std::size_t n) {
  float sum = 0.0F;
  for (std::size_t i = 0; i < n; ++i) {
    sum += a[i] * b[i];
  }
  return sum;
}

}  // namespace

float l2_squared(VectorView a, VectorView b) {
  validate_pair(a, b);
  return l2_squared_unchecked(a.data(), b.data(), a.size());
}

float dot(VectorView a, VectorView b) {
  validate_pair(a, b);
  return dot_unchecked(a.data(), b.data(), a.size());
}

float norm(VectorView v) {
  validate_vector(v);
  return std::sqrt(dot_unchecked(v.data(), v.data(), v.size()));
}

float cosine_distance(VectorView a, VectorView b) {
  validate_pair(a, b);
  const float na = std::sqrt(dot_unchecked(a.data(), a.data(), a.size()));
  const float nb = std::sqrt(dot_unchecked(b.data(), b.data(), b.size()));
  if (na == 0.0F || nb == 0.0F) {
    throw std::invalid_argument("cosine distance is undefined for zero vectors");
  }
  float similarity = dot_unchecked(a.data(), b.data(), a.size()) / (na * nb);
  // Rounding can push |similarity| slightly above 1; clamp so the result
  // stays inside the documented [0, 2] range.
  similarity = std::clamp(similarity, -1.0F, 1.0F);
  return 1.0F - similarity;
}

float distance(Metric metric, VectorView a, VectorView b) {
  switch (metric) {
    case Metric::kL2:
      return l2_squared(a, b);
    case Metric::kInnerProduct:
      return -dot(a, b);
    case Metric::kCosine:
      return cosine_distance(a, b);
  }
  throw std::invalid_argument("unknown metric");
}

}  // namespace kern
