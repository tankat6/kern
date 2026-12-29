#include "kern/vector_index.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <random>
#include <vector>

using Clock = std::chrono::steady_clock;

template <typename F>
double measure_ms(F&& function) {
  auto start = Clock::now();
  function();
  auto end = Clock::now();

  return std::chrono::duration<double, std::milli>(
      end - start).count();
}

int main() {
  constexpr std::size_t dimensions = 16;
  constexpr std::size_t queries = 20;

  std::mt19937 rng(42);
  std::uniform_real_distribution<float> distribution(0.0f, 1.0f);

  std::cout << std::fixed << std::setprecision(3);
  std::cout << "Kern exact-search benchmark\n";
  std::cout << "Dimensions: " << dimensions << "\n\n";

  for (std::size_t count : {1000u, 10000u, 100000u}) {
    kern::VectorIndex index(dimensions);

    std::vector<float> values(dimensions);

    double insert_ms = measure_ms([&] {
      for (std::size_t i = 0; i < count; ++i) {
        for (float& value : values) {
          value = distribution(rng);
        }

        index.insert(i, values);
      }
    });

    std::vector<float> query(dimensions);
    for (float& value : query) {
      value = distribution(rng);
    }

    // Warm up before measuring.
    auto warmup = index.search(query, 10);

    std::size_t result_count = warmup.size();

    double search_ms = measure_ms([&] {
      for (std::size_t i = 0; i < queries; ++i) {
        auto results = index.search(query, 10);
        result_count += results.size();
      }
    });

    const auto snapshot =
        std::filesystem::temp_directory_path() /
        ("kern-benchmark-" + std::to_string(count) + ".kern");

    double save_ms = measure_ms([&] {
      index.save(snapshot);
    });

    std::size_t loaded_count = 0;

    double load_ms = measure_ms([&] {
      auto restored = kern::VectorIndex::load(snapshot);
      loaded_count = restored.size();
    });

    auto bytes = std::filesystem::file_size(snapshot);
    std::filesystem::remove(snapshot);

    if (loaded_count != count || result_count == 0) {
      std::cerr << "Benchmark verification failed\n";
      return 1;
    }

    std::cout << "Vectors: " << count << "\n";
    std::cout << "Insert throughput: "
              << count / (insert_ms / 1000.0)
              << " vectors/sec\n";
    std::cout << "Top-10 search: "
              << search_ms / queries << " ms/query\n";
    std::cout << "Snapshot save: "
              << save_ms << " ms\n";
    std::cout << "Snapshot load: "
              << load_ms << " ms\n";
    std::cout << "Snapshot size: "
              << bytes / 1024.0 / 1024.0
              << " MiB\n\n";
  }
}
