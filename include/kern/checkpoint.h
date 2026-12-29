#pragma once

#include "kern/vector_index.h"
#include "kern/wal.h"

#include <cstddef>
#include <filesystem>
#include <vector>

namespace kern {

// Single-writer index with snapshot-assisted WAL recovery.
// Checkpointing does not truncate the WAL in this version.
class CheckpointedVectorIndex {
 public:
  CheckpointedVectorIndex(
      std::size_t dimensions,
      Metric metric,
      std::filesystem::path base_path);

  void insert(VectorId id, VectorView values);
  bool remove(VectorId id);

  std::vector<SearchResult> search(
      VectorView query, std::size_t k) const;

  std::size_t size() const noexcept;

  void checkpoint() const;

 private:
  std::filesystem::path base_;
  Metric metric_;
  VectorIndex index_;
  WriteAheadLog wal_;
};

}  // namespace kern
