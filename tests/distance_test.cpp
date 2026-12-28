#include "kern/distance.h"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace kern {
namespace {

using Vec = std::vector<float>;

// Double-precision reference implementations used as an independent oracle.
double ref_l2_squared(const Vec& a, const Vec& b) {
  double s = 0.0;
  for (std::size_t i = 0; i < a.size(); ++i) {
    const double d = static_cast<double>(a[i]) - static_cast<double>(b[i]);
    s += d * d;
  }
  return s;
}

double ref_dot(const Vec& a, const Vec& b) {
  double s = 0.0;
  for (std::size_t i = 0; i < a.size(); ++i) {
    s += static_cast<double>(a[i]) * static_cast<double>(b[i]);
  }
  return s;
}

double ref_cosine_distance(const Vec& a, const Vec& b) {
  return 1.0 - ref_dot(a, b) / (std::sqrt(ref_dot(a, a)) * std::sqrt(ref_dot(b, b)));
}

Vec random_vector(std::mt19937& rng, std::size_t dim) {
  std::normal_distribution<float> dist(0.0F, 1.0F);
  Vec v(dim);
  for (auto& x : v) x = dist(rng);
  return v;
}

// --- Known values ------------------------------------------------------

TEST(DistanceTest, L2SquaredKnownValue) {
  const Vec a{1.0F, 2.0F, 3.0F};
  const Vec b{4.0F, 6.0F, 3.0F};
  EXPECT_FLOAT_EQ(l2_squared(a, b), 25.0F);  // 3^2 + 4^2 + 0^2
}

TEST(DistanceTest, DotKnownValue) {
  const Vec a{1.0F, 2.0F, 3.0F};
  const Vec b{4.0F, -5.0F, 6.0F};
  EXPECT_FLOAT_EQ(dot(a, b), 12.0F);  // 4 - 10 + 18
}

TEST(DistanceTest, NormKnownValue) {
  EXPECT_FLOAT_EQ(norm(Vec{3.0F, 4.0F}), 5.0F);
}

TEST(DistanceTest, IdenticalVectorsHaveZeroDistance) {
  const Vec a{0.5F, -1.25F, 8.0F, 3.0F};
  EXPECT_FLOAT_EQ(l2_squared(a, a), 0.0F);
  EXPECT_NEAR(cosine_distance(a, a), 0.0F, 1e-6F);
}

// --- Cosine geometry ---------------------------------------------------

TEST(DistanceTest, CosineOrthogonalIsOne) {
  EXPECT_NEAR(cosine_distance(Vec{1.0F, 0.0F}, Vec{0.0F, 1.0F}), 1.0F, 1e-6F);
}

TEST(DistanceTest, CosineOppositeIsTwo) {
  EXPECT_NEAR(cosine_distance(Vec{1.0F, 2.0F}, Vec{-1.0F, -2.0F}), 2.0F, 1e-6F);
}

TEST(DistanceTest, CosineIsScaleInvariant) {
  const Vec a{1.0F, 2.0F, 3.0F};
  const Vec b{-2.0F, 0.5F, 4.0F};
  const Vec b_scaled{-200.0F, 50.0F, 400.0F};
  EXPECT_NEAR(cosine_distance(a, b), cosine_distance(a, b_scaled), 1e-6F);
}

TEST(DistanceTest, CosineStaysInRangeForNearlyParallelVectors) {
  // Rounding can make the raw similarity exceed 1; the result must be clamped.
  const Vec a{1e-3F, 1e-3F, 1e-3F};
  const Vec b{1e-3F, 1e-3F, 1.0000001e-3F};
  const float d = cosine_distance(a, b);
  EXPECT_GE(d, 0.0F);
  EXPECT_LE(d, 2.0F);
}

// --- Metric dispatch ---------------------------------------------------

TEST(DistanceTest, DispatchMatchesDirectCalls) {
  const Vec a{1.0F, -2.0F, 0.5F};
  const Vec b{0.0F, 3.0F, 2.0F};
  EXPECT_FLOAT_EQ(distance(Metric::kL2, a, b), l2_squared(a, b));
  EXPECT_FLOAT_EQ(distance(Metric::kInnerProduct, a, b), -dot(a, b));
  EXPECT_FLOAT_EQ(distance(Metric::kCosine, a, b), cosine_distance(a, b));
}

TEST(DistanceTest, SmallerIsCloserForEveryMetric) {
  const Vec query{1.0F, 0.0F};
  const Vec near{0.9F, 0.1F};
  const Vec far{-1.0F, 0.2F};
  for (Metric m : {Metric::kL2, Metric::kInnerProduct, Metric::kCosine}) {
    EXPECT_LT(distance(m, query, near), distance(m, query, far)) << to_string(m);
  }
}

TEST(DistanceTest, MetricNames) {
  EXPECT_EQ(to_string(Metric::kL2), "l2");
  EXPECT_EQ(to_string(Metric::kInnerProduct), "inner_product");
  EXPECT_EQ(to_string(Metric::kCosine), "cosine");
}

// --- Invalid input -----------------------------------------------------

TEST(DistanceTest, DimensionMismatchThrows) {
  const Vec a{1.0F, 2.0F};
  const Vec b{1.0F, 2.0F, 3.0F};
  EXPECT_THROW(l2_squared(a, b), std::invalid_argument);
  EXPECT_THROW(dot(a, b), std::invalid_argument);
  EXPECT_THROW(cosine_distance(a, b), std::invalid_argument);
}

TEST(DistanceTest, EmptyVectorsThrow) {
  const Vec empty;
  EXPECT_THROW(l2_squared(empty, empty), std::invalid_argument);
  EXPECT_THROW(norm(empty), std::invalid_argument);
  EXPECT_THROW(validate_vector(empty), std::invalid_argument);
}

TEST(DistanceTest, CosineWithZeroVectorThrows) {
  EXPECT_THROW(cosine_distance(Vec{0.0F, 0.0F}, Vec{1.0F, 0.0F}), std::invalid_argument);
}

TEST(DistanceTest, ValidateRejectsNonFinite) {
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float inf = std::numeric_limits<float>::infinity();
  EXPECT_THROW(validate_vector(Vec{1.0F, nan}), std::invalid_argument);
  EXPECT_THROW(validate_vector(Vec{-inf, 1.0F}), std::invalid_argument);
  EXPECT_NO_THROW(validate_vector(Vec{1.0F, -2.0F, 0.0F}));
}

// Regression: the public distance functions used to check only dimensions,
// so NaN/infinity silently produced NaN/infinity results instead of an error.
TEST(DistanceTest, PublicFunctionsRejectNonFiniteInput) {
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float inf = std::numeric_limits<float>::infinity();
  const Vec good{1.0F, 2.0F, 3.0F};
  const std::vector<Vec> bad_inputs{
      {nan, 2.0F, 3.0F},
      {1.0F, inf, 3.0F},
      {1.0F, 2.0F, -inf},
  };

  for (const Vec& bad : bad_inputs) {
    // Bad vector in either argument position.
    EXPECT_THROW(l2_squared(bad, good), std::invalid_argument);
    EXPECT_THROW(l2_squared(good, bad), std::invalid_argument);
    EXPECT_THROW(dot(bad, good), std::invalid_argument);
    EXPECT_THROW(dot(good, bad), std::invalid_argument);
    EXPECT_THROW(cosine_distance(bad, good), std::invalid_argument);
    EXPECT_THROW(cosine_distance(good, bad), std::invalid_argument);
    EXPECT_THROW(norm(bad), std::invalid_argument);
    for (Metric m : {Metric::kL2, Metric::kInnerProduct, Metric::kCosine}) {
      EXPECT_THROW(distance(m, bad, good), std::invalid_argument) << to_string(m);
      EXPECT_THROW(distance(m, good, bad), std::invalid_argument) << to_string(m);
    }
  }
}

TEST(DistanceTest, DimensionMismatchIsReportedBeforeNonFinite) {
  // Both problems present: the error message should describe the mismatch,
  // so callers see the more fundamental problem first.
  const float nan = std::numeric_limits<float>::quiet_NaN();
  try {
    l2_squared(Vec{nan, 1.0F}, Vec{1.0F, 2.0F, 3.0F});
    FAIL() << "expected std::invalid_argument";
  } catch (const std::invalid_argument& e) {
    EXPECT_NE(std::string(e.what()).find("dimension mismatch"), std::string::npos) << e.what();
  }
}

// --- Randomized properties against the double-precision oracle ---------

TEST(DistanceTest, RandomizedAgreesWithReference) {
  std::mt19937 rng(42);  // fixed seed: failures are reproducible
  for (std::size_t dim : {1U, 3U, 16U, 128U, 384U, 768U, 1536U}) {
    for (int trial = 0; trial < 20; ++trial) {
      const Vec a = random_vector(rng, dim);
      const Vec b = random_vector(rng, dim);

      const double ref_l2 = ref_l2_squared(a, b);
      EXPECT_NEAR(l2_squared(a, b), ref_l2, 1e-4 * (1.0 + ref_l2)) << "dim=" << dim;

      const double ref_d = ref_dot(a, b);
      const double scale = std::sqrt(ref_dot(a, a) * ref_dot(b, b));
      EXPECT_NEAR(dot(a, b), ref_d, 1e-4 * (1.0 + scale)) << "dim=" << dim;

      EXPECT_NEAR(cosine_distance(a, b), ref_cosine_distance(a, b), 1e-4) << "dim=" << dim;
    }
  }
}

TEST(DistanceTest, RandomizedSymmetry) {
  std::mt19937 rng(7);
  for (int trial = 0; trial < 100; ++trial) {
    const Vec a = random_vector(rng, 64);
    const Vec b = random_vector(rng, 64);
    EXPECT_FLOAT_EQ(l2_squared(a, b), l2_squared(b, a));
    EXPECT_FLOAT_EQ(dot(a, b), dot(b, a));
    EXPECT_NEAR(cosine_distance(a, b), cosine_distance(b, a), 1e-6F);
  }
}

}  // namespace
}  // namespace kern
