#pragma once

#include <cerrno>
#include <filesystem>
#include <fcntl.h>
#include <system_error>
#include <unistd.h>

namespace kern::durable_io {

// Synchronize a file or directory, including its metadata.
inline void sync_path(const std::filesystem::path& path,
                      bool directory = false) {
  const int flags = O_RDONLY | O_CLOEXEC |
                    (directory ? O_DIRECTORY : 0);

  const int fd = ::open(path.c_str(), flags);

  if (fd < 0) {
    throw std::system_error(
        errno, std::generic_category(),
        "cannot open path for synchronization");
  }

  const int result = ::fsync(fd);
  const int sync_error = errno;

  const int close_result = ::close(fd);
  const int close_error = errno;

  if (result != 0) {
    throw std::system_error(
        sync_error, std::generic_category(),
        "filesystem synchronization failed");
  }

  if (close_result != 0) {
    throw std::system_error(
        close_error, std::generic_category(),
        "closing synchronized path failed");
  }
}

inline void sync_parent(
    const std::filesystem::path& path) {
  auto parent = path.parent_path();

  if (parent.empty()) {
    parent = ".";
  }

  sync_path(parent, true);
}

}  // namespace kern::durable_io
