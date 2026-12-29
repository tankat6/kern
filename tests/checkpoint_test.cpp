#include "kern/checkpoint.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace kern {
namespace {

class CheckpointTest : public ::testing::Test {
 protected:
  void SetUp() override {
    const auto stamp = std::chrono::steady_clock::now()
                           .time_since_epoch().count();

    dir_ = std::filesystem::temp_directory_path() /
           ("kern-checkpoint-test-" + std::to_string(stamp));
    std::filesystem::create_directories(dir_);
    base_ = dir_ / "index";
  }

  void TearDown() override {
    std::filesystem::remove_all(dir_);
  }

  std::filesystem::path dir_;
  std::filesystem::path base_;
};

TEST_F(CheckpointTest, RestoresSavedCheckpoint) {
  {
    CheckpointedVectorIndex index(2, Metric::kL2, base_);
    index.insert(1, std::vector<float>{1, 2});
    index.insert(2, std::vector<float>{5, 6});
    index.checkpoint();
  }

  CheckpointedVectorIndex recovered(2, Metric::kL2, base_);

  ASSERT_EQ(recovered.size(), 2u);
  EXPECT_EQ(
      recovered.search(std::vector<float>{1, 2}, 1)[0].id,
      1u);
}

TEST_F(CheckpointTest, ReplaysChangesAfterCheckpoint) {
  {
    CheckpointedVectorIndex index(2, Metric::kL2, base_);
    index.insert(1, std::vector<float>{1, 1});
    index.checkpoint();

    index.insert(2, std::vector<float>{2, 2});
    index.remove(1);
  }

  CheckpointedVectorIndex recovered(2, Metric::kL2, base_);

  ASSERT_EQ(recovered.size(), 1u);
  EXPECT_EQ(
      recovered.search(std::vector<float>{2, 2}, 1)[0].id,
      2u);
}

TEST_F(CheckpointTest, FallsBackFromCorruptedNewestCheckpoint) {
  {
    CheckpointedVectorIndex index(2, Metric::kL2, base_);
    index.insert(1, std::vector<float>{1, 1});
    index.checkpoint();

    index.insert(2, std::vector<float>{2, 2});
    index.checkpoint();
  }

  // Corrupt the newest completed snapshot.
  std::filesystem::path newest;
  std::uint64_t largest_offset = 0;

  for (const auto& entry :
       std::filesystem::directory_iterator(dir_)) {
    const auto name = entry.path().filename().string();
    if (name.find(".checkpoint.") == std::string::npos ||
        !name.ends_with(".kern")) {
      continue;
    }

    const auto start = name.find(".checkpoint.") + 12;
    const auto end = name.rfind(".kern");
    const auto offset = std::stoull(
        name.substr(start, end - start));

    if (newest.empty() || offset > largest_offset) {
      newest = entry.path();
      largest_offset = offset;
    }
  }

  ASSERT_FALSE(newest.empty());
  {
    std::ofstream out(newest, std::ios::binary | std::ios::trunc);
    out << "damaged";
  }

  CheckpointedVectorIndex recovered(2, Metric::kL2, base_);
  EXPECT_EQ(recovered.size(), 2u);
}

TEST_F(CheckpointTest, RejectsMismatchedDimensions) {
  {
    CheckpointedVectorIndex index(2, Metric::kL2, base_);
    index.insert(1, std::vector<float>{1, 2});
    index.checkpoint();
  }

  EXPECT_THROW(
      CheckpointedVectorIndex(3, Metric::kL2, base_),
      std::exception);
}


TEST_F(CheckpointTest, RejectsReplacedWal) {
  {
    CheckpointedVectorIndex index(2, Metric::kL2, base_);
    index.insert(1, std::vector<float>{1, 2});
    index.checkpoint();
    index.insert(2, std::vector<float>{3, 4});
  }

  // Replace the original WAL with a different valid log
  // containing records of the same length.
  const auto wal_path =
      std::filesystem::path(base_.string() + ".wal");

  std::filesystem::remove(wal_path);

  {
    WriteAheadLog replacement(wal_path);
    replacement.append_insert(100, std::vector<float>{9, 9});
    replacement.append_insert(200, std::vector<float>{8, 8});
  }

  // A checkpoint must not silently trust an unrelated WAL.
  EXPECT_THROW(
      CheckpointedVectorIndex(2, Metric::kL2, base_),
      std::runtime_error);
}


TEST_F(CheckpointTest, RejectsMissingWalAfterCheckpoint) {
  {
    CheckpointedVectorIndex index(2, Metric::kL2, base_);
    index.insert(1, std::vector<float>{1, 2});
    index.checkpoint();
  }

  std::filesystem::remove(base_.string() + ".wal");

  EXPECT_THROW(
      CheckpointedVectorIndex(2, Metric::kL2, base_),
      std::runtime_error);
}

TEST_F(CheckpointTest, RejectsModifiedWalPrefix) {
  {
    CheckpointedVectorIndex index(2, Metric::kL2, base_);
    index.insert(1, std::vector<float>{1, 2});
    index.checkpoint();
  }

  auto wal = std::filesystem::path(base_.string() + ".wal");

  {
    std::fstream stream(
        wal, std::ios::binary | std::ios::in | std::ios::out);
    stream.seekp(15);
    stream.put('X');
  }

  EXPECT_THROW(
      CheckpointedVectorIndex(2, Metric::kL2, base_),
      std::runtime_error);
}

}  // namespace
}  // namespace kern
