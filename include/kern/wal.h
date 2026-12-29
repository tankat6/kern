#pragma once

#include "kern/vector_index.h"

#include <cstdint>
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

  // Validated end position of the log, or zero if absent.
  std::uint64_t end_offset() const;

  // Replay operations after a checkpoint boundary.
  void replay_from(VectorIndex& index,
                   std::uint64_t offset) const;

  // Remove an incomplete final record, preserving valid earlier records.
  // Corrupted complete records are rejected.
  bool repair_truncated_tail() const;

 private:
  std::filesystem::path path_;
};

}  // namespace kern
