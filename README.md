# kern

A persistent vector database and similarity-search engine written from scratch in C++20.

`kern` is the storage and search layer of **Foundry**, a self-hosted retrieval and
model-serving platform. The goal is to implement the hard parts directly (approximate
nearest-neighbor search with HNSW, a write-ahead log, crash recovery and concurrent access) rather
than wrapping FAISS, hnswlib or RocksDB. Those libraries may be used only as benchmark baselines.

> **Status: early development (v0.1 in progress).** Only the features under *Implemented* exist.
> Everything else is planned and tracked in [docs/ROADMAP.md](docs/ROADMAP.md).

## Implemented

- Vector types and three distance metrics, all with a "smaller is closer" convention
  ([ADR 0001](docs/adr/0001-distance-conventions.md)):
  - squared L2
  - inner product (returned as `-dot`)
  - cosine distance (`1 - cos`, rejects zero vectors)
- Input validation: every public distance function rejects empty, mismatched and non-finite
  (NaN or infinity) vectors with `std::invalid_argument`.
- Unit tests, including randomized tests against a double-precision reference.
- CI on GCC, Clang and GCC with AddressSanitizer and UndefinedBehaviorSanitizer, plus a formatting
  check.

## Planned

| Area | Feature | Milestone |
| --- | --- | --- |
| Search | Exact top-k search (correctness oracle) | v0.1 |
| Storage | Binary snapshot format with checksums | v0.2 |
| Storage | Write-ahead log, durable acknowledgment, crash recovery | v0.2 |
| Search | HNSW approximate search, recall vs. latency benchmarks | v0.3 |
| Concurrency | Single-writer / multi-reader access, ThreadSanitizer stress tests | v0.3 |
| Integration | Python bindings (pybind11) | v0.4 |

## Building

Requirements: CMake ≥ 3.20, a C++20 compiler (GCC ≥ 11 or Clang ≥ 14) and Ninja (optional).
Developed on Linux and WSL2.

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

GoogleTest is used if installed (`sudo apt install libgtest-dev`); otherwise CMake downloads a
pinned release.

### Useful options

| Option | Default | Purpose |
| --- | --- | --- |
| `KERN_BUILD_TESTS` | `ON` | Build the unit tests |
| `KERN_WERROR` | `OFF` | Treat warnings as errors (CI turns this on) |
| `KERN_SANITIZE` | empty | e.g. `address,undefined` or `thread` |

```bash
# Debug build with AddressSanitizer + UndefinedBehaviorSanitizer
cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DKERN_SANITIZE=address,undefined
cmake --build build-asan && ctest --test-dir build-asan --output-on-failure
```

## Layout

```
include/kern/   public headers
src/                  implementation
tests/                GoogleTest unit tests
docs/adr/             architecture decision records
docs/ROADMAP.md       plan, milestones and initial issues
```

## Performance

No benchmarks have been run yet. Results will be added here with hardware, compiler, dataset and
methodology recorded.

## Known limitations

- Distance kernels are scalar loops that rely on compiler auto-vectorization. No explicit SIMD yet.
- There is no storage, indexing or search yet.

## License

MIT
