// Zero-allocation steady-state microbenchmark for phys-guardrail.
// Copyright 2026 Zhuoheng Jiang (Verse2Lab)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <vector>

#include "phys_guardrail/guardrail.hpp"

namespace {
std::atomic<bool> g_track_allocs{false};
std::atomic<std::size_t> g_alloc_count{0};
}  // namespace

void* operator new(std::size_t size) {
  if (g_track_allocs.load(std::memory_order_relaxed)) {
    g_alloc_count.fetch_add(1, std::memory_order_relaxed);
  }
  if (void* p = std::malloc(size == 0 ? 1 : size)) {
    return p;
  }
  throw std::bad_alloc();
}

void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

namespace {

struct BenchCase {
  std::size_t vertices;
  std::size_t edges;
  std::size_t iterations;
};

void run_case(const BenchCase& bc) {
  std::vector<float> px(bc.vertices, 0.25f);
  std::vector<float> py(bc.vertices, 1.50f);
  std::vector<float> pz(bc.vertices, -0.75f);
  std::vector<float> vx(bc.vertices, 2.0f);
  std::vector<float> vy(bc.vertices, -1.5f);
  std::vector<float> vz(bc.vertices, 0.5f);

  std::vector<uint32_t> ea(bc.edges);
  std::vector<uint32_t> eb(bc.edges);
  std::vector<float> rest(bc.edges, 1.0f);
  std::vector<uint8_t> flags(bc.edges, phys_guardrail::kEdgeActive);

  for (std::size_t e = 0; e < bc.edges; ++e) {
    ea[e] = static_cast<uint32_t>(e % bc.vertices);
    eb[e] = static_cast<uint32_t>((e + 1u) % bc.vertices);
    if ((e % 37u) == 0u) {
      flags[e] = phys_guardrail::kEdgeTorn;
    }
  }

  const phys_guardrail::StateViewSoA state{px.data(), py.data(), pz.data(),
                                           vx.data(), vy.data(), vz.data(),
                                           bc.vertices};
  const phys_guardrail::GuardrailConfig cfg{{-100.0f, -100.0f, -100.0f},
                                            {100.0f, 100.0f, 100.0f},
                                            100.0f,
                                            2.5f};

  // Warmup
  volatile uint8_t sink = 0;
  for (std::size_t i = 0; i < 200; ++i) {
    const auto r = phys_guardrail::check_state_soa(state, cfg);
    sink = static_cast<uint8_t>(r.status);
  }

  std::vector<double> state_us(bc.iterations);
  std::vector<double> combined_us(bc.iterations);

  g_alloc_count.store(0, std::memory_order_relaxed);
  g_track_allocs.store(true, std::memory_order_relaxed);

  for (std::size_t i = 0; i < bc.iterations; ++i) {
    const auto t0 = std::chrono::steady_clock::now();
    const auto rs = phys_guardrail::check_state_soa(state, cfg);
    const auto t1 = std::chrono::steady_clock::now();
    const auto re = phys_guardrail::check_edge_strains(
        px.data(), py.data(), pz.data(), bc.vertices, ea.data(), eb.data(),
        rest.data(), flags.data(), bc.edges, cfg.max_strain_ratio);
    const auto t2 = std::chrono::steady_clock::now();

    sink = static_cast<uint8_t>(static_cast<uint8_t>(rs.status) |
                                static_cast<uint8_t>(re.status));
    state_us[i] = std::chrono::duration<double, std::micro>(t1 - t0).count();
    combined_us[i] = std::chrono::duration<double, std::micro>(t2 - t0).count();
  }

  g_track_allocs.store(false, std::memory_order_relaxed);
  const std::size_t allocs = g_alloc_count.load(std::memory_order_relaxed);
  (void)sink;

  std::sort(state_us.begin(), state_us.end());
  std::sort(combined_us.begin(), combined_us.end());

  const auto pct = [](const std::vector<double>& v, double p) {
    const std::size_t idx =
        static_cast<std::size_t>(p * static_cast<double>(v.size() - 1));
    return v[idx];
  };

  const double state_p50 = pct(state_us, 0.50);
  const double state_p99 = pct(state_us, 0.99);
  const double comb_p50 = pct(combined_us, 0.50);
  const double comb_p99 = pct(combined_us, 0.99);
  const double mv_per_s =
      state_p50 > 0.0 ? (static_cast<double>(bc.vertices) / state_p50) : 0.0;

  std::printf(
      "backend=%s | verts=%zu | edges=%zu | iters=%zu | state_p50=%.3f us | "
      "state_p99=%.3f us | state+strain_p50=%.3f us | state+strain_p99=%.3f us | "
      "state_throughput=%.1f Mv/s | heap_allocs=%zu\n",
      phys_guardrail::active_backend(), bc.vertices, bc.edges, bc.iterations,
      state_p50, state_p99, comb_p50, comb_p99, mv_per_s, allocs);

  if (allocs != 0) {
    std::fprintf(stderr, "[FAIL] unexpected steady-state heap allocations: %zu\n", allocs);
    std::exit(1);
  }
}

}  // namespace

int main() {
  const BenchCase cases[] = {
      {1296, 3745, 20000},
      {16384, 48000, 4000},
  };
  for (const auto& c : cases) {
    run_case(c);
  }
  return 0;
}
