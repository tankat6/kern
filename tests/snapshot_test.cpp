#include "kern/vector_index.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace kern {
namespace {

class SnapshotTest : public ::testing::Test {
 protected:
  void SetUp() override {
    const auto stamp =
        std::chrono::steady_clock::now().time_since_epoch().count();
    dir_ = std::filesystem::temp_directory_path() /
           ("kern-test-" + std::to_string(stamp));
    std::filesystem::create_directories(dir_);
  }

  void TearDown() override {
    std::filesystem::remove_all(dir_);
  }

  std::filesystem::path file(const char* name) const {
    return dir_ / name;
  }

  std::filesystem::path dir_;
};

TEST_F(SnapshotTest, SaveAndReloadPreservesResults) {
  VectorIndex original(2);
  original.insert(10, std::vector<float>{1, 2});
  original.insert(20, std::vector<float>{5, 6});
  original.insert(30, std::vector<float>{1.1f, 2.1f});

  original.save(file("index.kern"));
  auto restored = VectorIndex::load(file("index.kern"));

  EXPECT_EQ(restored.size(), 3u);
  EXPECT_EQ(restored.dimensions(), 2u);

  auto results = restored.search(std::vector<float>{1, 2}, 3);
  ASSERT_EQ(results.size(), 3u);
  EXPECT_EQ(results[0].id, 10u);
  EXPECT_EQ(results[1].id, 30u);
  EXPECT_EQ(results[2].id, 20u);
}

TEST_F(SnapshotTest, EmptyIndexRoundTrip) {
  VectorIndex index(3);
  index.save(file("empty.kern"));

  auto restored = VectorIndex::load(file("empty.kern"));
  EXPECT_EQ(restored.size(), 0u);
  EXPECT_EQ(restored.dimensions(), 3u);
}

TEST_F(SnapshotTest, PersistsUpdatesAndDeletions) {
  VectorIndex index(2);
  index.insert(1, std::vector<float>{9, 9});
  index.insert(2, std::vector<float>{2, 2});
  index.insert(1, std::vector<float>{1, 1});
  index.remove(2);

  index.save(file("updates.kern"));
  auto restored = VectorIndex::load(file("updates.kern"));

  EXPECT_EQ(restored.size(), 1u);
  auto results = restored.search(std::vector<float>{1, 1}, 5);
  ASSERT_EQ(results.size(), 1u);
  EXPECT_EQ(results[0].id, 1u);
}

TEST_F(SnapshotTest, PreservesCosineMetric) {
  VectorIndex index(2, Metric::kCosine);
  index.insert(1, std::vector<float>{1, 0});
  index.insert(2, std::vector<float>{0, 1});
  index.save(file("cosine.kern"));

  auto restored = VectorIndex::load(file("cosine.kern"));
  auto results = restored.search(std::vector<float>{1, 0}, 2);

  ASSERT_EQ(results.size(), 2u);
  EXPECT_EQ(results[0].id, 1u);
  EXPECT_NEAR(results[1].distance, 1.0f, 1e-6f);
}

TEST_F(SnapshotTest, OverwritesExistingSnapshot) {
  VectorIndex index(2);
  index.insert(1, std::vector<float>{1, 1});
  index.save(file("replace.kern"));

  index.remove(1);
  index.insert(2, std::vector<float>{2, 2});
  index.save(file("replace.kern"));

  auto restored = VectorIndex::load(file("replace.kern"));
  auto results = restored.search(std::vector<float>{2, 2}, 1);

  ASSERT_EQ(results.size(), 1u);
  EXPECT_EQ(results[0].id, 2u);
}

TEST_F(SnapshotTest, RejectsCorruptedSnapshot) {
  VectorIndex index(2);
  index.insert(1, std::vector<float>{1, 2});
  index.save(file("corrupt.kern"));

  {
    std::fstream stream(file("corrupt.kern"),
                        std::ios::binary | std::ios::in |
                        std::ios::out);
    stream.seekp(30);
    stream.put('X');
  }

  EXPECT_THROW(VectorIndex::load(file("corrupt.kern")),
               std::runtime_error);
}

TEST_F(SnapshotTest, RejectsTruncatedSnapshot) {
  {
    std::ofstream out(file("short.kern"), std::ios::binary);
    out << "KERN";
  }

  EXPECT_THROW(VectorIndex::load(file("short.kern")),
               std::runtime_error);
}

TEST_F(SnapshotTest, IdenticalDataProducesIdenticalSnapshots) {
  VectorIndex first(2);
  VectorIndex second(2);

  first.insert(9, std::vector<float>{9, 9});
  first.insert(1, std::vector<float>{1, 1});

  second.insert(1, std::vector<float>{1, 1});
  second.insert(9, std::vector<float>{9, 9});

  first.save(file("first.kern"));
  second.save(file("second.kern"));

  std::ifstream a(file("first.kern"), std::ios::binary);
  std::ifstream b(file("second.kern"), std::ios::binary);

  const std::vector<char> left{
      std::istreambuf_iterator<char>(a), {}};
  const std::vector<char> right{
      std::istreambuf_iterator<char>(b), {}};

  EXPECT_EQ(left, right);
}

}  // namespace
}  // namespace kern
