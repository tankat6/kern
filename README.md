# Kern

A lightweight C++20 vector search and storage engine with exact nearest-neighbor search, binary snapshots, write-ahead logging, and checkpoint-assisted recovery.

Kern is a systems programming project focused on vector indexing, persistence, data integrity, and measurable performance.

## Features

- Exact top-K nearest-neighbor search
- Squared Euclidean, cosine, and inner-product distance
- Vector insertion, replacement, and deletion by ID
- Deterministic search ordering
- Versioned binary snapshots with checksums
- Write-ahead logging (WAL) for operation replay
- Restart recovery and truncated WAL tail repair
- Checkpoint-assisted recovery using WAL offsets
- WAL fingerprint verification
- Linux filesystem synchronization for WAL and snapshot writes
- Automated tests using GoogleTest

## Technology

- C++20
- CMake
- GoogleTest
- Linux / WSL
- GitHub Actions

## Architecture

Kern is organized into several components:

| Component | Responsibility |
|---|---|
| Distance | Vector validation and distance calculations |
| VectorIndex | In-memory vector storage and exact top-K search |
| Snapshot | Versioned binary serialization and loading |
| WriteAheadLog | Append-only mutation records and replay |
| LoggedVectorIndex | Automatic WAL recording for updates |
| CheckpointedVectorIndex | Snapshot-assisted WAL recovery |
| Durable I/O | Filesystem synchronization helpers |

Exact search evaluates stored vectors and ranks candidates by distance. It does not currently use an approximate nearest-neighbor graph or tree index.

## Build

Requires a C++20 compiler and CMake 3.20 or newer.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 2

```

## Tests

Build and run the automated tests:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j 2
    ctest --test-dir build --output-on-failure

Kern has 64 automated tests covering distance calculations,
exact vector search, snapshots, WAL replay, and checkpoint recovery.

## Benchmarks

Benchmark source: `benchmarks/bench.cpp`.

Five-trial medians using 16-dimensional vectors:

| Metric | 1K | 10K | 100K |
|---|---:|---:|---:|
| In-memory inserts/sec | 11.18M | 14.11M | 10.23M |
| Top-10 search | 0.012 ms | 0.125 ms | 1.235 ms |
| Snapshot save | 0.245 ms | 1.643 ms | 15.277 ms |
| Snapshot load | 0.197 ms | 1.907 ms | 19.715 ms |
| Snapshot size | 0.069 MiB | 0.687 MiB | 6.866 MiB |

Benchmarks were conducted on Ubuntu WSL.
Insertion throughput excludes WAL-backed writes.

## Limitations

- Exact search scales linearly with vector count.
- No approximate nearest-neighbor index.
- No multi-writer concurrency support.
- WAL validation becomes more expensive as the log grows.
- Checkpointing does not yet compact the WAL.
- Full power-loss recovery is not guaranteed.

## License

MIT
