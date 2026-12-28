#pragma once

#include "kern/types.h"

namespace kern {

// ---------------------------------------------------------------------------
// Validation
//
// These are used at API boundaries (e.g. insert and query) so that the hot
// distance kernels below never see malformed input.
// ---------------------------------------------------------------------------

// Throws std::invalid_argument if `v` is empty or contains NaN/infinity.
void validate_vector(VectorView v);

// Throws std::invalid_argument if `a` and `b` have different dimensions or
// either vector is empty.
void validate_same_dimension(VectorView a, VectorView b);

// ---------------------------------------------------------------------------
// Distance kernels
//
// Preconditions (checked, throw std::invalid_argument on violation):
//   - a.size() == b.size()
//   - a.size() > 0
//   - every component is finite (no NaN or infinity)
// Every call validates its inputs, which costs an extra pass over the data.
// Index code with already-validated vectors will use unchecked internal
// kernels instead (see docs/adr/0001-distance-conventions.md).
//
// Finite inputs can still overflow to infinity (e.g. components near 1e30).
// That is a property of float arithmetic, not invalid input, and is not checked.
//
// Components are accumulated in float. Callers that need higher precision
// for verification should use a double-precision reference (see tests).
// ---------------------------------------------------------------------------

// Sum of squared component differences. Squared because the square root is
// monotonic and therefore irrelevant for ranking.
float l2_squared(VectorView a, VectorView b);

// Plain dot product (a similarity, not a distance).
float dot(VectorView a, VectorView b);

// Euclidean norm of `v`. Precondition: v is non-empty.
float norm(VectorView v);

// 1 - cos(a, b). Throws std::invalid_argument if either vector has zero
// norm, because cosine similarity is undefined in that case.
float cosine_distance(VectorView a, VectorView b);

// Dispatches to the distance function for `metric`. Smaller is always more
// similar. For Metric::kInnerProduct this returns -dot(a, b).
float distance(Metric metric, VectorView a, VectorView b);

}  // namespace kern
