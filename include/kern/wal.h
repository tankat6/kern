#pragma once

#include "kern/vector_index.h"

#include <filesystem>

namespace kern {

class WriteAheadLog {
 public:
  explicit WriteAheadLog(std::filesystem::path path);

  // Append a vector insertion or replacement.
  void append_insert(VectorId id, VectorView values);

  // Append a deletion.
  void append_remove(VectorId id);

  // Replay logged operations into an existing index.
  // Corrupted or incomplete records raise an exception.
  void replay(VectorIndex& index) const;

  // Remove an incomplete final record, preserving valid earlier records.
  // Corrupted complete records are rejected.
  bool repair_truncated_tail() const;

 private:
  std::filesystem::path path_;
};

}  // namespace kern
