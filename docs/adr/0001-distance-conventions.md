# ADR 0001: Distance conventions

**Status:** Accepted

## Context

Kern supports three ways of comparing vectors: Euclidean (L2), inner
product, and cosine. Two of these are naturally *distances* (smaller is
closer) and one is naturally a *similarity* (larger is closer). Search code
(exact top-k, and later HNSW) has to order candidates, and it is easy to
introduce bugs if every call site has to remember which direction is "better".

## Decision

1. **Every metric is exposed as a distance: smaller always means more similar.**
   - `kL2` returns the *squared* Euclidean distance. The square root is
     monotonic, so it does not change rankings, and skipping it saves work in
     the hottest loop.
   - `kInnerProduct` returns `-dot(a, b)`.
   - `kCosine` returns `1 - cos(a, b)`, clamped to `[0, 2]`.
2. **Cosine distance is undefined for zero vectors and throws.** Silently
   returning a value (0, 1, or NaN) would corrupt rankings without anyone
   noticing.
3. **Public functions validate fully; internal hot loops do not.**
   Every public distance function (`l2_squared`, `dot`, `norm`,
   `cosine_distance`, `distance`) rejects empty, mismatched and non-finite
   input. That is the documented contract, and a NaN that slips through
   compares false against everything and silently breaks top-k ordering.
   Validation costs an extra read of both vectors per call, so search code will
   validate each vector **once** at insert or query time and then compare with
   the unchecked internal kernels, which have no checks at all.
   *(Revised on Day 1: the first version only checked dimensions in the public
   functions, which contradicted the README. A regression test now covers it.)*
4. **Accumulate in `float`.** This matches what the index stores and lets the
   compiler vectorize the loops. Tests compare against a `double` reference
   with an explicit tolerance.

## Planned follow-up

For the cosine metric, normalize vectors to unit length **at insertion time**.
Cosine distance then reduces to `1 - dot(a, b)`, which removes two norm
computations per comparison inside HNSW. This will be its own ADR when the
storage layer exists.

## Alternatives considered

- **Return similarities for IP/cosine and let callers flip the comparator.**
  Rejected: it pushes a correctness detail into every search algorithm.
- **Return true (non-squared) L2.** Rejected for performance; it can be
  offered as a reporting helper later if needed.
- **Accumulate in `double`.** More accurate, but slower and not needed for
  ranking. Revisit if recall tests show precision-related ranking flips.

## Consequences

- Search algorithms are metric-agnostic: they only ever minimize.
- Reported scores for inner product are negative numbers, which must be
  explained in API docs and converted back if a client wants a similarity.
