#include "kern/wal.h"

#include "kern/distance.h"

#include <bit>
#include <cerrno>
#include <fcntl.h>
#include <system_error>
#include <unistd.h>
#include <cstdint>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace kern {
namespace {

using Bytes = std::vector<std::uint8_t>;

constexpr char kMagic[] = "KERNWAL1";
constexpr std::uint32_t kMaxRecord = 4 * 1024 * 1024;

void put(Bytes& bytes, std::uint64_t value, int count) {
  for (int i = 0; i < count; ++i) {
    bytes.push_back(static_cast<std::uint8_t>(value & 255));
    value >>= 8;
  }
}

std::uint64_t get(const Bytes& bytes,
                  std::size_t& pos, int count) {
  if (pos > bytes.size() ||
      bytes.size() - pos < static_cast<std::size_t>(count)) {
    throw std::runtime_error("truncated WAL record");
  }

  std::uint64_t value = 0;
  for (int i = 0; i < count; ++i) {
    value |= std::uint64_t(bytes[pos++]) << (8 * i);
  }
  return value;
}

std::uint64_t checksum(const Bytes& bytes) {
  std::uint64_t hash = 14695981039346656037ULL;
  for (auto byte : bytes) {
    hash ^= byte;
    hash *= 1099511628211ULL;
  }
  return hash;
}


void write_all(int fd, const std::uint8_t* data,
               std::size_t count) {
  while (count > 0) {
    const auto written = ::write(fd, data, count);

    if (written < 0 && errno == EINTR) {
      continue;
    }
    if (written <= 0) {
      throw std::runtime_error("WAL write failed");
    }

    const auto size = static_cast<std::size_t>(written);
    data += size;
    count -= size;
  }
}

void sync_parent_directory(
    const std::filesystem::path& path) {
  auto parent = path.parent_path();
  if (parent.empty()) {
    parent = ".";
  }

  const int fd = ::open(
      parent.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);

  if (fd < 0) {
    throw std::system_error(
        errno, std::generic_category(),
        "cannot open WAL directory");
  }

  const int result = ::fsync(fd);
  const int saved_errno = errno;
  ::close(fd);

  if (result != 0) {
    throw std::system_error(
        saved_errno, std::generic_category(),
        "WAL directory sync failed");
  }
}

Bytes read_all(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    throw std::runtime_error("cannot open WAL");
  }

  return Bytes(
      std::istreambuf_iterator<char>(in),
      std::istreambuf_iterator<char>());
}

struct Record {
  std::uint8_t operation;
  VectorId id;
  std::vector<float> values;
};

std::vector<Record> parse(const Bytes& bytes) {
  if (bytes.size() < 8) {
    throw std::runtime_error("invalid WAL header");
  }

  for (std::size_t i = 0; i < 8; ++i) {
    if (bytes[i] != static_cast<std::uint8_t>(kMagic[i])) {
      throw std::runtime_error("invalid WAL magic");
    }
  }

  std::vector<Record> records;
  std::size_t pos = 8;

  while (pos < bytes.size()) {
    const auto length = get(bytes, pos, 4);

    if (length < 13 || length > kMaxRecord) {
      throw std::runtime_error("invalid WAL record length");
    }

    if (bytes.size() - pos < length + 8) {
      throw std::runtime_error("incomplete WAL record");
    }

    Bytes payload(bytes.begin() + static_cast<std::ptrdiff_t>(pos),
                  bytes.begin() + static_cast<std::ptrdiff_t>(pos + length));
    pos += static_cast<std::size_t>(length);

    const auto stored_checksum = get(bytes, pos, 8);
    if (checksum(payload) != stored_checksum) {
      throw std::runtime_error("WAL checksum mismatch");
    }

    std::size_t offset = 0;
    const auto operation =
        static_cast<std::uint8_t>(get(payload, offset, 1));
    const auto id = get(payload, offset, 8);
    const auto dimensions = get(payload, offset, 4);

    if (operation != 1 && operation != 2) {
      throw std::runtime_error("unknown WAL operation");
    }

    if ((operation == 2 && dimensions != 0) ||
        (operation == 1 &&
         (dimensions == 0 ||
          dimensions > (length - 13) / 4 ||
          length != 13 + 4ULL * dimensions))) {
      throw std::runtime_error("invalid WAL dimensions");
    }

    Record record{operation, id, {}};

    for (std::uint32_t i = 0; i < dimensions; ++i) {
      const auto bits =
          static_cast<std::uint32_t>(get(payload, offset, 4));
      record.values.push_back(std::bit_cast<float>(bits));
    }

    records.push_back(std::move(record));
  }

  return records;
}


void append_record(const std::filesystem::path& path,
                   const Bytes& payload) {
  if (payload.size() > kMaxRecord) {
    throw std::invalid_argument("WAL record too large");
  }

  const bool exists = std::filesystem::exists(path);

  if (exists) {
    // Reject existing corruption before appending.
    parse(read_all(path));
  }

  Bytes record;

  if (!exists) {
    for (int i = 0; i < 8; ++i) {
      record.push_back(
          static_cast<std::uint8_t>(kMagic[i]));
    }
  }

  put(record, payload.size(), 4);
  record.insert(record.end(),
                payload.begin(), payload.end());
  put(record, checksum(payload), 8);

  const int fd = ::open(
      path.c_str(),
      O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC,
      0644);

  if (fd < 0) {
    throw std::system_error(
        errno, std::generic_category(),
        "cannot open WAL");
  }

  try {
    write_all(fd, record.data(), record.size());

    // Wait for WAL data to reach the filesystem's
    // synchronization boundary before acknowledging it.
    if (::fdatasync(fd) != 0) {
      throw std::system_error(
          errno, std::generic_category(),
          "WAL fdatasync failed");
    }

    // Close exactly once, including when close reports an error.
  } catch (...) {
    ::close(fd);
    throw;
  }

  if (::close(fd) != 0) {
    throw std::system_error(
        errno, std::generic_category(),
        "WAL close failed");
  }

  // A newly created WAL also needs its directory entry synced.
  if (!exists) {
    sync_parent_directory(path);
  }
}


}  // namespace

WriteAheadLog::WriteAheadLog(std::filesystem::path path)
    : path_(std::move(path)) {
  if (path_.empty()) {
    throw std::invalid_argument("WAL path is empty");
  }
}

void WriteAheadLog::append_insert(VectorId id,
                                  VectorView values) {
  validate_vector(values);

  if (values.size() > (kMaxRecord - 13) / 4) {
    throw std::invalid_argument("vector too large for WAL");
  }

  Bytes payload;
  put(payload, 1, 1);
  put(payload, id, 8);
  put(payload, values.size(), 4);

  for (float value : values) {
    put(payload, std::bit_cast<std::uint32_t>(value), 4);
  }

  append_record(path_, payload);
}

void WriteAheadLog::append_remove(VectorId id) {
  Bytes payload;
  put(payload, 2, 1);
  put(payload, id, 8);
  put(payload, 0, 4);

  append_record(path_, payload);
}

void WriteAheadLog::replay(VectorIndex& index) const {
  if (!std::filesystem::exists(path_)) {
    return;
  }

  // Parse and validate all records before applying changes.
  const auto records = parse(read_all(path_));

  for (const auto& record : records) {
    if (record.operation == 1) {
      index.insert(record.id, record.values);
    } else {
      index.remove(record.id);
    }
  }
}


bool WriteAheadLog::repair_truncated_tail() const {
  if (!std::filesystem::exists(path_)) {
    return false;
  }

  const Bytes bytes = read_all(path_);

  if (bytes.size() < 8) {
    throw std::runtime_error("invalid WAL header");
  }

  for (std::size_t i = 0; i < 8; ++i) {
    if (bytes[i] != static_cast<std::uint8_t>(kMagic[i])) {
      throw std::runtime_error("invalid WAL magic");
    }
  }

  std::size_t pos = 8;
  std::size_t valid_end = 8;
  bool truncated = false;

  while (pos < bytes.size()) {
    if (bytes.size() - pos < 4) {
      truncated = true;
      break;
    }

    const auto length = get(bytes, pos, 4);

    if (length < 13 || length > kMaxRecord) {
      throw std::runtime_error("invalid WAL record length");
    }

    if (bytes.size() - pos < length + 8) {
      truncated = true;
      break;
    }

    pos += static_cast<std::size_t>(length) + 8;
    valid_end = pos;
  }

  // Verify the complete prefix, including checksums and structure,
  // before changing the file.
  const Bytes prefix(bytes.begin(),
                     bytes.begin() +
                         static_cast<std::ptrdiff_t>(valid_end));
  parse(prefix);

  if (!truncated) {
    return false;
  }

  std::filesystem::resize_file(path_, valid_end);
  return true;
}


std::uint64_t WriteAheadLog::end_offset() const {
  if (!std::filesystem::exists(path_)) {
    return 0;
  }

  const auto bytes = read_all(path_);
  parse(bytes);
  return bytes.size();
}

void WriteAheadLog::replay_from(
    VectorIndex& index, std::uint64_t offset) const {
  if (!std::filesystem::exists(path_)) {
    if (offset != 0) {
      throw std::runtime_error("checkpoint WAL is missing");
    }
    return;
  }

  const auto bytes = read_all(path_);
  parse(bytes);  // Validate the complete WAL first.

  if (offset == 0) {
    offset = 8;
  }

  // Verify that the checkpoint offset ends at a record boundary.
  std::size_t pos = 8;
  bool boundary = (offset == 8);

  while (pos < bytes.size()) {
    auto length = get(bytes, pos, 4);
    pos += static_cast<std::size_t>(length) + 8;
    if (pos == offset) {
      boundary = true;
    }
  }

  if (!boundary || offset > bytes.size()) {
    throw std::runtime_error("invalid WAL checkpoint offset");
  }

  // Construct a valid WAL containing only the newer records.
  Bytes remaining(bytes.begin(), bytes.begin() + 8);
  remaining.insert(
      remaining.end(),
      bytes.begin() + static_cast<std::ptrdiff_t>(offset),
      bytes.end());

  const auto records = parse(remaining);
  for (const auto& record : records) {
    if (record.operation == 1) {
      index.insert(record.id, record.values);
    } else {
      index.remove(record.id);
    }
  }
}

}  // namespace kern
