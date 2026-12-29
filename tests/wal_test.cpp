#include "kern/wal.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace kern {
namespace {

class WalTest : public ::testing::Test {
 protected:
  void SetUp() override {
    auto stamp = std::chrono::steady_clock::now()
                     .time_since_epoch().count();
    path_ = std::filesystem::temp_directory_path() /
            ("kern-wal-" + std::to_string(stamp));
  }

  void TearDown() override {
    std::filesystem::remove(path_);
  }

  std::filesystem::path path_;
};

TEST_F(WalTest, ReplaysInsertions) {
  WriteAheadLog wal(path_);
  wal.append_insert(1, std::vector<float>{1, 2});
  wal.append_insert(2, std::vector<float>{5, 6});

  VectorIndex restored(2);
  wal.replay(restored);

  EXPECT_EQ(restored.size(), 2u);
  EXPECT_EQ(restored.search(std::vector<float>{1, 2}, 1)[0].id,
            1u);
}

TEST_F(WalTest, ReplaysUpdates) {
  WriteAheadLog wal(path_);
  wal.append_insert(1, std::vector<float>{9, 9});
  wal.append_insert(1, std::vector<float>{1, 1});

  VectorIndex restored(2);
  wal.replay(restored);

  EXPECT_EQ(restored.size(), 1u);
  EXPECT_FLOAT_EQ(
      restored.search(std::vector<float>{1, 1}, 1)[0].distance,
      0.0f);
}

TEST_F(WalTest, ReplaysDeletions) {
  WriteAheadLog wal(path_);
  wal.append_insert(1, std::vector<float>{1, 2});
  wal.append_insert(2, std::vector<float>{3, 4});
  wal.append_remove(1);

  VectorIndex restored(2);
  wal.replay(restored);

  ASSERT_EQ(restored.size(), 1u);
  EXPECT_EQ(restored.search(std::vector<float>{3, 4}, 1)[0].id,
            2u);
}

TEST_F(WalTest, MissingLogIsEmpty) {
  WriteAheadLog wal(path_);
  VectorIndex index(2);

  EXPECT_NO_THROW(wal.replay(index));
  EXPECT_EQ(index.size(), 0u);
}

TEST_F(WalTest, DetectsTruncatedRecord) {
  WriteAheadLog wal(path_);
  wal.append_insert(1, std::vector<float>{1, 2});

  std::filesystem::resize_file(
      path_, std::filesystem::file_size(path_) - 3);

  VectorIndex index(2);
  EXPECT_THROW(wal.replay(index), std::runtime_error);
  EXPECT_EQ(index.size(), 0u);
}

TEST_F(WalTest, RejectsAppendingToDamagedLog) {
  WriteAheadLog wal(path_);
  wal.append_insert(1, std::vector<float>{1, 2});

  std::filesystem::resize_file(
      path_, std::filesystem::file_size(path_) - 2);

  EXPECT_THROW(wal.append_remove(1), std::runtime_error);
}

TEST_F(WalTest, DetectsCorruption) {
  WriteAheadLog wal(path_);
  wal.append_insert(7, std::vector<float>{1, 2});

  {
    std::fstream out(path_,
        std::ios::binary | std::ios::in | std::ios::out);
    out.seekp(15);
    out.put('X');
  }

  VectorIndex index(2);
  EXPECT_THROW(wal.replay(index), std::runtime_error);
}

TEST_F(WalTest, ReplaysIntoSnapshotIndex) {
  VectorIndex original(2);
  original.insert(1, std::vector<float>{1, 1});

  auto snapshot = path_;
  snapshot += ".snapshot";

  original.save(snapshot);

  WriteAheadLog wal(path_);
  wal.append_insert(2, std::vector<float>{2, 2});
  wal.append_remove(1);

  auto recovered = VectorIndex::load(snapshot);
  wal.replay(recovered);

  EXPECT_EQ(recovered.size(), 1u);
  EXPECT_EQ(recovered.search(
      std::vector<float>{2, 2}, 1)[0].id, 2u);

  std::filesystem::remove(snapshot);
}


TEST_F(WalTest, RepairsIncompleteLastRecord) {
  WriteAheadLog wal(path_);
  wal.append_insert(1, std::vector<float>{1, 2});
  wal.append_insert(2, std::vector<float>{3, 4});

  std::filesystem::resize_file(
      path_, std::filesystem::file_size(path_) - 3);

  EXPECT_TRUE(wal.repair_truncated_tail());

  VectorIndex recovered(2);
  wal.replay(recovered);

  EXPECT_EQ(recovered.size(), 1u);
  EXPECT_EQ(recovered.search(
      std::vector<float>{1, 2}, 1)[0].id, 1u);

  wal.append_insert(3, std::vector<float>{5, 6});

  VectorIndex reopened(2);
  wal.replay(reopened);
  EXPECT_EQ(reopened.size(), 2u);
}

TEST_F(WalTest, RepairsPartialRecordHeader) {
  WriteAheadLog wal(path_);
  wal.append_insert(1, std::vector<float>{1, 2});

  {
    std::ofstream out(path_,
                      std::ios::binary | std::ios::app);
    out.put('X');
    out.put('Y');
  }

  EXPECT_TRUE(wal.repair_truncated_tail());

  VectorIndex restored(2);
  wal.replay(restored);
  EXPECT_EQ(restored.size(), 1u);

  EXPECT_FALSE(wal.repair_truncated_tail());
}

TEST_F(WalTest, RefusesToRepairCorruptedCompleteRecord) {
  WriteAheadLog wal(path_);
  wal.append_insert(1, std::vector<float>{1, 2});

  const auto original_size =
      std::filesystem::file_size(path_);

  {
    std::fstream stream(
        path_, std::ios::binary |
                   std::ios::in | std::ios::out);
    stream.seekp(15);
    stream.put('X');
  }

  EXPECT_THROW(wal.repair_truncated_tail(),
               std::runtime_error);

  EXPECT_EQ(std::filesystem::file_size(path_),
            original_size);
}


TEST_F(WalTest, ReopensAfterSynchronizedWrites) {
  {
    WriteAheadLog wal(path_);
    wal.append_insert(10, std::vector<float>{1, 2});
    wal.append_insert(20, std::vector<float>{3, 4});
  }

  WriteAheadLog reopened(path_);
  VectorIndex restored(2);

  reopened.replay(restored);

  ASSERT_EQ(restored.size(), 2u);
  EXPECT_EQ(
      restored.search(std::vector<float>{1, 2}, 1)[0].id,
      10u);
}

}  // namespace
}  // namespace kern
