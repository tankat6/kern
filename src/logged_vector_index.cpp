#include "kern/logged_vector_index.h"

namespace kern {

LoggedVectorIndex::LoggedVectorIndex(std::size_t dimensions, Metric metric,
                                     const std::filesystem::path& wal_path)
    : metric_(metric), index_(dimensions, metric), wal_(wal_path) {
  wal_.replay(index_);
}

void LoggedVectorIndex::insert(VectorId id, VectorView values) {
  // Reuse VectorIndex's validation before appending.
  VectorIndex validator(index_.dimensions(), metric_);
  validator.insert(id, values);

  // Log first, then apply the mutation.
  wal_.append_insert(id, values);
  index_.insert(id, values);
}

bool LoggedVectorIndex::remove(VectorId id) {
  // A missing ID does not require an additional log entry.
  // This wrapper is intended for single-threaded access.
  if (index_.size() == 0) {
    return false;
  }

  // Logging a deletion of an absent ID is harmless on replay.
  wal_.append_remove(id);
  return index_.remove(id);
}

std::vector<SearchResult> LoggedVectorIndex::search(VectorView query, std::size_t k) const {
  return index_.search(query, k);
}

std::size_t LoggedVectorIndex::size() const noexcept {
  return index_.size();
}

}  // namespace kern
