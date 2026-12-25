# Contributing to phys-guardrail

Thank you for your interest in contributing to `phys-guardrail`. This project is a small, zero-dependency, header-only C++17 library focused on numerical guardrails, topology-aware edge strain checks, deterministic quantized state hashing, and overflow-safe binary frame header validation.

## Reporting Bugs and Requesting Features

- **Bugs and enhancements:** open an issue at <https://github.com/0x3rs7777/phys-guardrail/issues> with your compiler version, OS/architecture, flags, and minimal reproduction steps.
- **Security vulnerabilities:** **do not** open a public issue. Follow the private reporting process in [SECURITY.md](SECURITY.md).

## Local Build, Test, and Benchmark

Requirements: a C++17-capable compiler (`g++` or `clang++`) and either GNU Make or CMake 3.16+ with CTest. No third-party runtime dependencies are required.

### Using Make (full verification suite)

```bash
make test test-scalar test-san bench bench-scalar
```

You can override the compiler explicitly:

```bash
make CXX=clang++ test test-scalar test-san
make CXX=g++ test test-scalar test-san
```

Individual targets:

- `make test` — builds and runs `tests/test_guardrail.cpp` with native SIMD backend (`neon` on arm64, `avx2` if enabled by compiler flags, otherwise `scalar`).
- `make test-scalar` — forces the portable scalar reference backend (`-DPHYS_GUARDRAIL_FORCE_SCALAR=1`).
- `make test-san` — compiles and runs the test suite with AddressSanitizer and UndefinedBehaviorSanitizer (`-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`).
- `make bench` / `make bench-scalar` — runs steady-state microbenchmarks while verifying zero heap allocations via global `operator new` tracking.
- `make clean` — removes `build/`.

### Using CMake and CTest

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Optional CMake flags:

- `-DPHYS_GUARDRAIL_BUILD_TESTS=OFF` — skip building unit tests.
- `-DPHYS_GUARDRAIL_BUILD_BENCH=OFF` — skip building benchmarks.

## Coding Standards

- **Standard & dependencies:** strictly C++17 with standard library headers only (plus architecture intrinsics `<arm_neon.h>` / `<immintrin.h>` behind backend guards). Keep the library header-only under `include/phys_guardrail/`.
- **Warnings as errors:** code must compile cleanly with `-std=c++17 -O3 -Wall -Wextra -Werror`. When compiling with Clang via `Makefile`, `-Wunused-private-field` is also enabled.
- **Zero-allocation & `noexcept` contract:** public API functions must remain `noexcept`, perform zero heap allocations in steady state, and avoid throwing exceptions.
- **Cross-backend parity:** any change to `check_state_soa` or helper math must maintain exact status and fault-index parity across `scalar`, `NEON`, and `AVX2` paths, including non-multiple-of-4/8 tail elements, `NaN`/`Inf`, and `-0.0f`/`+0.0f` folding in `hash_quantized_state`.
- **Overflow & bounds safety:** validate pointer nullability, vertex indices, `rest_length > 0`, finite floats, and use checked arithmetic (`checked_mul_add`) for all header size calculations.
- **License header:** new source, header, test, and benchmark files must include the SPDX identifier:

  ```cpp
  // Copyright 2026 Zhuoheng Jiang (Verse2Lab)
  // SPDX-License-Identifier: Apache-2.0
  ```

## Test Policy

- **Every bug fix** must include a deterministic regression test in `tests/test_guardrail.cpp` that fails before the fix and passes after it.
- **Every new API or backend change** must add tests covering normal inputs, boundary/tail sizes (`0, 1, 3, 4, 7, 8, ...`), invalid arguments, and (where relevant) differential checks against the scalar oracle.
- Keep fuzz tests deterministic (fixed seed) so failures are always reproducible across machines and CI runs.
- Document test additions in your pull request description (and in `CHANGELOG.md` for release-worthy changes).

## Pull Request Workflow

1. Fork the repository and create a focused branch from `main`.
2. Keep pull requests small and single-purpose (avoid mixing unrelated formatting churn with behavioral changes).
3. Run `make test test-scalar test-san bench bench-scalar` and the CMake/CTest check locally.
4. Note in your PR description:
   - What changed and why.
   - Which backends were tested (`scalar`, `neon`, and/or `avx2` with `-mavx2` if touched).
   - Summary of test output (e.g., check count, failure count, `heap_allocs=0`).
5. Ensure all GitHub Actions CI checks (`Linux (g++)`, `Linux (clang++)`, and `macOS Apple Silicon (NEON + Scalar)`) pass before merge.

## License & Contribution Terms

By submitting a contribution to `phys-guardrail`, you agree that your contribution will be licensed under the [Apache License, Version 2.0](LICENSE) (Section 5, *Submission of Contributions*), with no additional terms or conditions. No separate Contributor License Agreement (CLA) is required.
