# phys-guardrail

[![CI](https://github.com/0x3rs7777/phys-guardrail/actions/workflows/ci.yml/badge.svg)](https://github.com/0x3rs7777/phys-guardrail/actions/workflows/ci.yml)
[![License: Apache-2.0](https://img.shields.io/badge/License-Apache_2.0-blue.svg)](LICENSE)
[![Standard: C++17](https://img.shields.io/badge/C%2B%2B-17-informational.svg)](include/phys_guardrail/guardrail.hpp)
[![OpenSSF Best Practices](https://www.bestpractices.dev/projects/18697/badge)](https://www.bestpractices.dev/projects/18697)
[![OpenSSF Scorecard](https://api.scorecard.dev/projects/github.com/0x3rs7777/phys-guardrail/badge)](https://scorecard.dev/viewer/?uri=github.com/0x3rs7777/phys-guardrail)
[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.25627046.svg)](https://doi.org/10.5281/zenodo.25627046)

Zero-dependency, header-only **C++17** numerical guardrails, topology-aware edge strain checks, deterministic quantized state hashing, and malformed-packet validation for real-time physics simulations.

Designed with **native ARM NEON**, **x86 AVX2**, and **portable scalar** backends under a strict zero-allocation steady-state contract.

## Features

- **SoA State Validation (`check_state_soa`)** — Detects `NaN`/`Inf`, AABB bounds violations, and velocity magnitude overflow across arbitrary vertex counts (including non-multiple-of-4/8 tails). Fast-path SIMD checks fall back to exact scalar lane reporting only when a fault is detected.
- **Topology-Aware Strain Checks (`check_edge_strains`)** — Evaluates edge stretch ratios against `max_strain_ratio` while honoring `kEdgeTorn` bitflags so legitimate topology cuts or seam tears never trigger false-positive continuum strain violations.
- **Deterministic Quantized State Hash (`hash_quantized_state`)** — 64-bit FNV-1a hash over quantized positions and velocities with `-0.0f` / `+0.0f` folding and canonical NaN/Inf handling for cross-backend regression checks.
- **Overflow-Safe Frame Packet Validation (`validate_packet_header`)** — Validates 24-byte little-endian binary physics headers (`magic`, `version`, vertex/edge limits, finite `dt`, checked `size_t` multiplication/addition, exact payload length match).

## Quick Start

Copy `include/phys_guardrail/guardrail.hpp` into your include path (or consume via CMake `phys_guardrail::phys_guardrail`):

```cpp
#include "phys_guardrail/guardrail.hpp"

phys_guardrail::GuardrailConfig cfg{
    {-50.0f, -50.0f, -50.0f},  // aabb_min
    { 50.0f,  50.0f,  50.0f},  // aabb_max
    40.0f,                     // max_speed
    2.5f,                      // max_strain_ratio
};

phys_guardrail::StateViewSoA state{px, py, pz, vx, vy, vz, count};
phys_guardrail::Report r = phys_guardrail::check_state_soa(state, cfg);
if (!r.ok()) {
  // Handle Status::NonFinite, BoundsExceeded, or VelocityExceeded at r.index
}
```

### Build, Test & Benchmark

```bash
make test          # Native SIMD backend (NEON on arm64, AVX2 if enabled)
make test-scalar   # Forced portable scalar backend
make test-san      # AddressSanitizer + UndefinedBehaviorSanitizer
make bench         # Steady-state zero-allocation microbenchmark
make bench-scalar  # Scalar baseline comparison
```

Or with CMake (3.16+):

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build && ctest --test-dir build --output-on-failure
```

## Benchmarks (Apple Silicon `arm64`, Apple Clang 17.0.0)

All runs verified locally with `-std=c++17 -O3 -Wall -Wextra -Werror -Wunused-private-field`, plus `ASan` + `UBSan`:

- **Differential & Fuzz Suite** (`neon` and `scalar`): `2,313 / 2,313` checks passed, `0` failures, `2,048` deterministic malformed-packet fuzz cases rejected safely, max speed-squared relative error `1.248e-07` vs. FP64 scalar oracle.

| Workload | Backend | `state` p50 / p99 | `state + strain` p50 / p99 | `state` Throughput | Steady-State Heap Allocs |
| --- | --- | --- | --- | --- | --- |
| 1,296 verts / 3,745 edges (20,000 iters) | `neon` | `0.958 us` / `1.459 us` | `6.417 us` / `10.042 us` | `1,352.8 Mv/s` | `0` |
| 1,296 verts / 3,745 edges (20,000 iters) | `scalar` | `2.542 us` / `3.500 us` | `8.042 us` / `10.959 us` | `509.8 Mv/s` | `0` |
| 16,384 verts / 48,000 edges (4,000 iters) | `neon` | `11.709 us` / `14.875 us` | `84.166 us` / `98.709 us` | `1,399.3 Mv/s` | `0` |
| 16,384 verts / 48,000 edges (4,000 iters) | `scalar` | `32.959 us` / `39.875 us` | `106.625 us` / `123.958 us` | `497.1 Mv/s` | `0` |

_Measured on `arm64-apple-darwin24.6.0` (Apple Clang 17.0.0); `make bench` measures state check and combined state+strain check independently with a global `operator new` counter enabled._

## Scope & Non-Goals

- This library validates numerical invariants, topology-aware edge strains, quantized hashes, and binary frame headers.
- It does **not** include a physics solver, GPU kernels, or engine-specific bindings.

## License

Copyright 2026 Zhuoheng Jiang (Verse2Lab). Licensed under the [Apache License 2.0](LICENSE).
