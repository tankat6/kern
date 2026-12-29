#include "kern/checkpoint.h"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace kern {

CheckpointedVectorIndex::CheckpointedVectorIndex(
    std::size_t dimensions,
    Metric metric,
    std::filesystem::path base_path)
    : base_(std::move(base_path)),
      metric_(metric),
      index_(dimensions, metric),
      wal_(base_.string() + ".wal") {
  if (base_.empty()) {
    throw std::invalid_argument("checkpoint base path is empty");
  }

  // Find completed checkpoint snapshots for this index.
  auto parent = base_.parent_path();
  if (parent.empty()) {
    parent = ".";
  }

  const std::string prefix =
      base_.filename().string() + ".checkpoint.";
  const std::string suffix = ".kern";

  using Candidate =
      std::pair<std::uint64_t, std::filesystem::path>;
  std::vector<Candidate> candidates;

  for (const auto& entry :
       std::filesystem::directory_iterator(parent)) {
    if (!entry.is_regular_file()) {
      continue;
    }

    const std::string name =
        entry.path().filename().string();

    if (name.starts_with(prefix) &&
        name.ends_with(suffix)) {
      const std::string number = name.substr(
          prefix.size(),
          name.size() - prefix.size() - suffix.size());

      if (number.empty() ||
          !std::all_of(number.begin(), number.end(),
                       [](char c) { return c >= '0' && c <= '9'; })) {
        continue;
      }

      try {
        candidates.emplace_back(
            std::stoull(number), entry.path());
      } catch (const std::out_of_range&) {
        continue;
      }
    }
  }

  std::sort(candidates.begin(), candidates.end(),
            [](const Candidate& a, const Candidate& b) {
              return a.first > b.first;
            });

  // Prefer the newest usable checkpoint. Older ones remain
  // available if a newer snapshot is damaged or incomplete.
  for (const auto& [offset, path] : candidates) {
    try {
      auto restored = VectorIndex::load(path);

      if (restored.dimensions() != dimensions ||
          restored.metric() != metric) {
        continue;
      }

      wal_.replay_from(restored, offset);
      index_ = std::move(restored);
      return;
    } catch (const std::exception&) {
      // Try an earlier checkpoint.
    }
  }

  if (!candidates.empty()) {
    throw std::runtime_error(
        "no usable checkpoint; recovery stopped");
  }

  // First run, or a log without any checkpoints.
  wal_.replay(index_);
}

void CheckpointedVectorIndex::insert(
    VectorId id, VectorView values) {
  // Validate before writing the log.
  VectorIndex validator(index_.dimensions(), metric_);
  validator.insert(id, values);

  wal_.append_insert(id, values);
  index_.insert(id, values);
}

bool CheckpointedVectorIndex::remove(VectorId id) {
  wal_.append_remove(id);
  return index_.remove(id);
}

std::vector<SearchResult> CheckpointedVectorIndex::search(
    VectorView query, std::size_t k) const {
  return index_.search(query, k);
}

std::size_t CheckpointedVectorIndex::size() const noexcept {
  return index_.size();
}

void CheckpointedVectorIndex::checkpoint() const {
  const auto offset = wal_.end_offset();

  const std::filesystem::path path =
      base_.string() + ".checkpoint." +
      std::to_string(offset) + ".kern";

  index_.save(path);
}

}  // namespace kern
