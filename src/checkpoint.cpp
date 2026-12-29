#include "kern/checkpoint.h"
#include "kern/durable_io.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <string_view>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace kern {

namespace {

// FNV-1a fingerprint of the checkpoint's WAL prefix.
// Detects accidental replacement; not a cryptographic signature.
std::uint64_t wal_fingerprint(
    const std::filesystem::path& path,
    std::uint64_t offset) {
  std::uint64_t hash = 14695981039346656037ULL;

  if (offset == 0) {
    return hash;
  }

  std::ifstream in(path, std::ios::binary);
  if (!in) {
    throw std::runtime_error("checkpoint WAL is missing");
  }

  for (std::uint64_t i = 0; i < offset; ++i) {
    char byte = 0;
    if (!in.get(byte)) {
      throw std::runtime_error("checkpoint WAL is too short");
    }

    hash ^= static_cast<unsigned char>(byte);
    hash *= 1099511628211ULL;
  }

  return hash;
}

std::filesystem::path fingerprint_path(
    const std::filesystem::path& snapshot) {
  auto result = snapshot;
  result += ".walhash";
  return result;
}

void save_fingerprint(
    const std::filesystem::path& snapshot,
    std::uint64_t fingerprint) {
  const auto path = fingerprint_path(snapshot);
  auto temporary = path;
  temporary += ".tmp";

  {
    std::ofstream out(temporary, std::ios::trunc);
    if (!out) {
      throw std::runtime_error("cannot write WAL fingerprint");
    }

    out << fingerprint << '\n';
    out.close();

    if (!out) {
      throw std::runtime_error("WAL fingerprint write failed");
    }
  }

  // Persist metadata before publishing its directory entry.
  durable_io::sync_path(temporary);
  std::filesystem::rename(temporary, path);
  durable_io::sync_parent(path);
}

bool matches_fingerprint(
    const std::filesystem::path& snapshot,
    const std::filesystem::path& wal,
    std::uint64_t offset) {
  std::ifstream in(fingerprint_path(snapshot));
  if (!in) {
    return false;
  }

  std::string recorded;
  if (!std::getline(in, recorded)) {
    return false;
  }

  if (in.peek() != std::char_traits<char>::eof()) {
    return false;
  }

  return recorded ==
      std::to_string(wal_fingerprint(wal, offset));
}

}  // namespace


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

      if (!matches_fingerprint(
              path, base_.string() + ".wal", offset)) {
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

  const auto fingerprint =
      wal_fingerprint(base_.string() + ".wal", offset);

  index_.save(path);
  save_fingerprint(path, fingerprint);
}

}  // namespace kern
