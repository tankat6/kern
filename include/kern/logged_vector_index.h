#pragma once

#include "kern/vector_index.h"
#include "kern/wal.h"

#include <cstddef>
#include <filesystem>
#include <vector>

namespace kern {

// An in-memory vector index backed by an append-only operation log.
// Reopens by replaying its log from the beginning.
class LoggedVectorIndex {
 public:
  LoggedVectorIndex(std::size_t dimensions,
                    Metric metric,
                    const std::filesystem::path& wal_path);

  void insert(VectorId id, VectorView values);
  bool remove(VectorId id);

  std::vector<SearchResult> search(VectorView query,
                                   std::size_t k) const;

  std::size_t size() const noexcept;

 private:
  Metric metric_;
  VectorIndex index_;
  WriteAheadLog wal_;
};

}  // namespace kern
