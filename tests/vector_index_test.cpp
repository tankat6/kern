#include "kern/vector_index.h"

#include <gtest/gtest.h>

#include <limits>
#include <stdexcept>
#include <vector>

namespace kern {
namespace {

TEST(VectorIndexTest, StartsEmpty) {
  VectorIndex index(2);
  EXPECT_EQ(index.size(), 0u);
  EXPECT_EQ(index.dimensions(), 2u);
}

TEST(VectorIndexTest, FindsNearestVectors) {
  VectorIndex index(2);

  index.insert(1, std::vector<float>{1, 2});
  index.insert(2, std::vector<float>{8, 9});
  index.insert(3, std::vector<float>{1.2f, 2.1f});

  auto results = index.search(std::vector<float>{1, 2}, 2);

  ASSERT_EQ(results.size(), 2u);
  EXPECT_EQ(results[0].id, 1u);
  EXPECT_EQ(results[1].id, 3u);
  EXPECT_FLOAT_EQ(results[0].distance, 0.0f);
}

TEST(VectorIndexTest, ReplacesExistingVector) {
  VectorIndex index(2);

  index.insert(7, std::vector<float>{10, 10});
  index.insert(7, std::vector<float>{1, 1});

  EXPECT_EQ(index.size(), 1u);

  auto results = index.search(std::vector<float>{1, 1}, 1);
  ASSERT_EQ(results.size(), 1u);
  EXPECT_EQ(results[0].id, 7u);
  EXPECT_FLOAT_EQ(results[0].distance, 0.0f);
}

TEST(VectorIndexTest, RemovesVector) {
  VectorIndex index(2);
  index.insert(3, std::vector<float>{1, 2});

  EXPECT_TRUE(index.remove(3));
  EXPECT_FALSE(index.remove(3));
  EXPECT_EQ(index.size(), 0u);
}

TEST(VectorIndexTest, ReturnsEmptyForEmptyIndex) {
  VectorIndex index(2);
  EXPECT_TRUE(index.search(std::vector<float>{1, 2}, 5).empty());
}

TEST(VectorIndexTest, ZeroKReturnsEmpty) {
  VectorIndex index(2);
  index.insert(1, std::vector<float>{1, 2});

  EXPECT_TRUE(index.search(std::vector<float>{1, 2}, 0).empty());
}

TEST(VectorIndexTest, LimitsResultsToAvailableVectors) {
  VectorIndex index(2);
  index.insert(1, std::vector<float>{1, 2});

  EXPECT_EQ(index.search(std::vector<float>{1, 2}, 100).size(), 1u);
}

TEST(VectorIndexTest, RejectsWrongDimensions) {
  VectorIndex index(2);

  EXPECT_THROW(
      index.insert(1, std::vector<float>{1, 2, 3}),
      std::invalid_argument);

  EXPECT_THROW(
      index.search(std::vector<float>{1}, 1),
      std::invalid_argument);
}

TEST(VectorIndexTest, RejectsInvalidNumbers) {
  VectorIndex index(2);

  EXPECT_THROW(
      index.insert(1, std::vector<float>{
          1, std::numeric_limits<float>::quiet_NaN()}),
      std::invalid_argument);
}

TEST(VectorIndexTest, RejectsZeroDimensions) {
  EXPECT_THROW(VectorIndex(0), std::invalid_argument);
}

TEST(VectorIndexTest, TiesAreOrderedById) {
  VectorIndex index(2);

  index.insert(9, std::vector<float>{1, 0});
  index.insert(2, std::vector<float>{-1, 0});

  auto results = index.search(std::vector<float>{0, 0}, 2);

  ASSERT_EQ(results.size(), 2u);
  EXPECT_EQ(results[0].id, 2u);
  EXPECT_EQ(results[1].id, 9u);
}

TEST(VectorIndexTest, CosineSearch) {
  VectorIndex index(2, Metric::kCosine);

  index.insert(1, std::vector<float>{1, 0});
  index.insert(2, std::vector<float>{0, 1});

  auto results = index.search(std::vector<float>{1, 0}, 2);

  ASSERT_EQ(results.size(), 2u);
  EXPECT_EQ(results[0].id, 1u);
  EXPECT_EQ(results[1].id, 2u);
}

TEST(VectorIndexTest, RejectsZeroCosineVector) {
  VectorIndex index(2, Metric::kCosine);

  EXPECT_THROW(
      index.insert(1, std::vector<float>{0, 0}),
      std::invalid_argument);
}

}  // namespace
}  // namespace kern
