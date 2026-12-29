#pragma once

#include "kern/types.h"

#include <cstddef>
#include <filesystem>
#include <unordered_map>
#include <vector>

namespace kern {

struct SearchResult {
  VectorId id;
  float distance;
};

class VectorIndex {
 public:
  explicit VectorIndex(std::size_t dimensions,
                       Metric metric = Metric::kL2);

  // Insert a vector, or replace one with the same ID.
  void insert(VectorId id, VectorView values);

  // Returns true if an existing vector was removed.
  bool remove(VectorId id);

  // Find up to k closest vectors, ordered by distance.
  std::vector<SearchResult> search(VectorView query,
                                   std::size_t k) const;

  // Save a versioned snapshot to disk.
  void save(const std::filesystem::path& path) const;

  // Load a saved snapshot into a new index.
  static VectorIndex load(const std::filesystem::path& path);

  std::size_t size() const noexcept;
  std::size_t dimensions() const noexcept;
  Metric metric() const noexcept;

 private:
  void validate_input(VectorView values) const;

  std::size_t dimensions_;
  Metric metric_;
  std::unordered_map<VectorId, std::vector<float>> vectors_;
};

}  // namespace kern
