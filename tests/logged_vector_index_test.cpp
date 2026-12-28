#include "kern/logged_vector_index.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <vector>

namespace kern {
namespace {

class LoggedIndexTest : public ::testing::Test {
 protected:
  void SetUp() override {
    auto stamp = std::chrono::steady_clock::now()
                     .time_since_epoch().count();
    path_ = std::filesystem::temp_directory_path() /
            ("kern-logged-" + std::to_string(stamp));
  }

  void TearDown() override {
    std::filesystem::remove(path_);
  }

  std::filesystem::path path_;
};

TEST_F(LoggedIndexTest, RestoresAfterReopening) {
  {
    LoggedVectorIndex index(2, Metric::kL2, path_);
    index.insert(1, std::vector<float>{1, 2});
    index.insert(2, std::vector<float>{8, 9});
    ASSERT_EQ(index.size(), 2u);
  }

  LoggedVectorIndex recovered(2, Metric::kL2, path_);
  ASSERT_EQ(recovered.size(), 2u);

  auto results = recovered.search(
      std::vector<float>{1, 2}, 2);

  ASSERT_EQ(results.size(), 2u);
  EXPECT_EQ(results[0].id, 1u);
}

TEST_F(LoggedIndexTest, PersistsUpdates) {
  {
    LoggedVectorIndex index(2, Metric::kL2, path_);
    index.insert(5, std::vector<float>{9, 9});
    index.insert(5, std::vector<float>{1, 1});
  }

  LoggedVectorIndex recovered(2, Metric::kL2, path_);
  EXPECT_EQ(recovered.size(), 1u);

  auto results = recovered.search(
      std::vector<float>{1, 1}, 1);

  ASSERT_EQ(results.size(), 1u);
  EXPECT_FLOAT_EQ(results[0].distance, 0.0f);
}

TEST_F(LoggedIndexTest, PersistsDeletions) {
  {
    LoggedVectorIndex index(2, Metric::kL2, path_);
    index.insert(1, std::vector<float>{1, 2});
    index.insert(2, std::vector<float>{3, 4});
    EXPECT_TRUE(index.remove(1));
  }

  LoggedVectorIndex recovered(2, Metric::kL2, path_);
  ASSERT_EQ(recovered.size(), 1u);

  auto results = recovered.search(
      std::vector<float>{3, 4}, 1);

  ASSERT_EQ(results.size(), 1u);
  EXPECT_EQ(results[0].id, 2u);
}

TEST_F(LoggedIndexTest, InvalidInsertIsNotLogged) {
  {
    LoggedVectorIndex index(2, Metric::kL2, path_);

    EXPECT_THROW(
        index.insert(1, std::vector<float>{1, 2, 3}),
        std::invalid_argument);

    EXPECT_EQ(index.size(), 0u);
  }

  LoggedVectorIndex recovered(2, Metric::kL2, path_);
  EXPECT_EQ(recovered.size(), 0u);
}

TEST_F(LoggedIndexTest, RejectsDamagedLogOnStartup) {
  {
    LoggedVectorIndex index(2, Metric::kL2, path_);
    index.insert(1, std::vector<float>{1, 2});
  }

  std::filesystem::resize_file(
      path_, std::filesystem::file_size(path_) - 2);

  EXPECT_THROW(
      LoggedVectorIndex(2, Metric::kL2, path_),
      std::runtime_error);
}

}  // namespace
}  // namespace kern
