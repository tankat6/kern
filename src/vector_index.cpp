#include "kern/vector_index.h"

#include "kern/distance.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace kern {

VectorIndex::VectorIndex(std::size_t dimensions, Metric metric)
    : dimensions_(dimensions), metric_(metric) {
  if (dimensions == 0) {
    throw std::invalid_argument("dimensions must be positive");
  }

  if (metric != Metric::kL2 &&
      metric != Metric::kInnerProduct &&
      metric != Metric::kCosine) {
    throw std::invalid_argument("unsupported metric");
  }
}

void VectorIndex::validate_input(VectorView values) const {
  if (values.size() != dimensions_) {
    throw std::invalid_argument("vector dimension mismatch");
  }

  validate_vector(values);

  if (metric_ == Metric::kCosine && norm(values) == 0.0f) {
    throw std::invalid_argument(
        "cosine distance requires a nonzero vector");
  }
}

void VectorIndex::insert(VectorId id, VectorView values) {
  validate_input(values);

  // Own a copy so the caller can release its original data.
  std::vector<float> stored(values.begin(), values.end());
  vectors_.insert_or_assign(id, std::move(stored));
}

bool VectorIndex::remove(VectorId id) {
  return vectors_.erase(id) != 0;
}

std::vector<SearchResult> VectorIndex::search(
    VectorView query, std::size_t k) const {
  validate_input(query);

  std::vector<SearchResult> results;

  if (k == 0 || vectors_.empty()) {
    return results;
  }

  results.reserve(vectors_.size());

  for (const auto& [id, values] : vectors_) {
    const float score = distance(metric_, query, values);
    results.push_back({id, score});
  }

  // Lower distance wins. IDs break ties deterministically.
  const auto closer = [](const SearchResult& a,
                         const SearchResult& b) {
    if (a.distance != b.distance) {
      return a.distance < b.distance;
    }
    return a.id < b.id;
  };

  const std::size_t count = std::min(k, results.size());

  std::partial_sort(results.begin(),
                    results.begin() + count,
                    results.end(),
                    closer);

  results.resize(count);
  return results;
}

std::size_t VectorIndex::size() const noexcept {
  return vectors_.size();
}

std::size_t VectorIndex::dimensions() const noexcept {
  return dimensions_;
}

Metric VectorIndex::metric() const noexcept {
  return metric_;
}

}  // namespace kern
