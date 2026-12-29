#include "kern/vector_index.h"
#include "kern/durable_io.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <vector>

namespace kern {
namespace {

using Bytes = std::vector<std::uint8_t>;

constexpr char kMagic[] = "KERNIDX1";
constexpr std::uint32_t kVersion = 1;
constexpr std::size_t kHeaderSize = 28;
constexpr std::size_t kChecksumSize = 8;
constexpr std::uint64_t kMaxFileSize = 512ULL * 1024 * 1024;

void put(Bytes& out, std::uint64_t value, int count) {
  for (int i = 0; i < count; ++i) {
    out.push_back(static_cast<std::uint8_t>(value & 255));
    value >>= 8;
  }
}

std::uint64_t get(const Bytes& in, std::size_t& pos, int count) {
  if (pos > in.size() || in.size() - pos <
      static_cast<std::size_t>(count)) {
    throw std::runtime_error("truncated Kern snapshot");
  }

  std::uint64_t value = 0;
  for (int i = 0; i < count; ++i) {
    value |= std::uint64_t(in[pos++]) << (8 * i);
  }
  return value;
}

std::uint64_t checksum(const Bytes& bytes,
                       std::size_t count) {
  std::uint64_t hash = 14695981039346656037ULL;
  for (std::size_t i = 0; i < count; ++i) {
    hash ^= bytes[i];
    hash *= 1099511628211ULL;
  }
  return hash;
}

}  // namespace

void VectorIndex::save(const std::filesystem::path& path) const {
  if (path.empty()) {
    throw std::invalid_argument("snapshot path is empty");
  }
  if (dimensions_ > std::numeric_limits<std::uint32_t>::max()) {
    throw std::runtime_error("dimensions exceed snapshot format");
  }

  Bytes bytes;
  for (char ch : kMagic) {
    if (ch != '\0') {
      bytes.push_back(static_cast<std::uint8_t>(ch));
    }
  }

  put(bytes, kVersion, 4);
  put(bytes, dimensions_, 4);
  put(bytes, static_cast<std::uint32_t>(metric_), 4);
  put(bytes, vectors_.size(), 8);

  // Sorted IDs make identical indexes produce identical snapshots.
  std::vector<VectorId> ids;
  ids.reserve(vectors_.size());

  for (const auto& entry : vectors_) {
    ids.push_back(entry.first);
  }
  std::sort(ids.begin(), ids.end());

  for (VectorId id : ids) {
    put(bytes, id, 8);
    for (float value : vectors_.at(id)) {
      put(bytes, std::bit_cast<std::uint32_t>(value), 4);
    }
  }

  const auto hash = checksum(bytes, bytes.size());
  put(bytes, hash, 8);

  if (bytes.size() > kMaxFileSize) {
    throw std::runtime_error("snapshot exceeds 512 MiB limit");
  }

  auto temp = path;
  temp += ".tmp";

  // One writer at a time: this version does not support
  // concurrent snapshot writers.
  try {
    {
      std::ofstream out(temp, std::ios::binary | std::ios::trunc);
      if (!out) {
        throw std::runtime_error("cannot open snapshot for writing");
      }

      out.write(
          reinterpret_cast<const char*>(bytes.data()),
          static_cast<std::streamsize>(bytes.size()));
      out.flush();

      if (!out) {
        throw std::runtime_error("snapshot write failed");
      }
      out.close();
      if (!out) {
        throw std::runtime_error("snapshot close failed");
      }
    }

    // Ensure the temporary snapshot is synchronized before
    // making it visible at the final path.
    durable_io::sync_path(temp);
    std::filesystem::rename(temp, path);
    durable_io::sync_parent(path);
  } catch (...) {
    std::error_code ignored;
    std::filesystem::remove(temp, ignored);
    throw;
  }
}

VectorIndex VectorIndex::load(const std::filesystem::path& path) {
  if (std::filesystem::file_size(path) > kMaxFileSize) {
    throw std::runtime_error("snapshot exceeds 512 MiB limit");
  }

  std::ifstream in(path, std::ios::binary);
  if (!in) {
    throw std::runtime_error("cannot open Kern snapshot");
  }

  Bytes bytes{
      std::istreambuf_iterator<char>(in),
      std::istreambuf_iterator<char>()};

  if (in.bad()) {
    throw std::runtime_error("snapshot read failed");
  }

  if (bytes.size() < kHeaderSize + kChecksumSize) {
    throw std::runtime_error("snapshot is too short");
  }

  std::size_t pos = 0;
  for (char ch : kMagic) {
    if (ch == '\0') {
      break;
    }
    if (bytes[pos++] != static_cast<std::uint8_t>(ch)) {
      throw std::runtime_error("invalid Kern snapshot header");
    }
  }

  const auto version = get(bytes, pos, 4);
  if (version != kVersion) {
    throw std::runtime_error("unsupported snapshot version");
  }

  const auto dimensions = get(bytes, pos, 4);
  const auto metric_value = get(bytes, pos, 4);
  const auto count = get(bytes, pos, 8);

  if (dimensions == 0 || metric_value > 2) {
    throw std::runtime_error("invalid snapshot metadata");
  }

  const std::uint64_t entry_size =
      8ULL + 4ULL * dimensions;
  const std::uint64_t payload_size =
      bytes.size() - kHeaderSize - kChecksumSize;

  if (count != payload_size / entry_size ||
      payload_size % entry_size != 0) {
    throw std::runtime_error("invalid snapshot length");
  }

  const auto actual_hash =
      checksum(bytes, bytes.size() - kChecksumSize);

  std::size_t checksum_pos = bytes.size() - kChecksumSize;
  const auto stored_hash = get(bytes, checksum_pos, 8);

  if (actual_hash != stored_hash) {
    throw std::runtime_error("snapshot checksum mismatch");
  }

  VectorIndex index(dimensions, static_cast<Metric>(metric_value));

  for (std::uint64_t i = 0; i < count; ++i) {
    const VectorId id = get(bytes, pos, 8);

    std::vector<float> values;
    values.reserve(dimensions);

    for (std::uint32_t j = 0; j < dimensions; ++j) {
      const auto bits = static_cast<std::uint32_t>(
          get(bytes, pos, 4));
      values.push_back(std::bit_cast<float>(bits));
    }

    index.insert(id, values);

    if (index.size() != i + 1) {
      throw std::runtime_error("duplicate ID in snapshot");
    }
  }

  return index;
}

}  // namespace kern
