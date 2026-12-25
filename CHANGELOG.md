# Changelog

All notable changes to `phys-guardrail` will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Planned for `0.1.1` (Compliance & Documentation Patch Draft)

*Note: `0.1.1` has not yet been tagged or released. Before cutting the `v0.1.1` tag, bump `project(phys_guardrail VERSION 0.1.0 ...)` in `CMakeLists.txt` to `0.1.1` and update the release date below.*

#### Added

- `SECURITY.md` defining supported versions (`0.1.x`), private vulnerability reporting (`shenweitaihuzhiguang@gmail.com`), response timeline targets, explicit library security boundaries, and current compiler/sanitizer/fuzz checks.
- `CONTRIBUTING.md` documenting local Make and CMake/CTest workflows, C++17 coding standards, deterministic regression test policy, pull request process, and Apache-2.0 Section 5 contribution terms.
- `CITATION.cff` (CFF 1.2.0) software citation metadata with reserved comments for future Zenodo DOI and ORCID identifiers.
- `CHANGELOG.md` following Keep a Changelog and Semantic Versioning.
- `.github/workflows/scorecard.yml` draft OpenSSF Scorecard GitHub Actions workflow using least-privilege permissions (`permissions: read-all` at top level, job-level `security-events: write`, `id-token: write`, `contents: read`).
- `README_badges_patch.md` preview patch for post-release badges and citation references (not yet applied to `README.md`).

#### Security

- No security vulnerabilities are fixed in this patch (no known vulnerabilities reported in `0.1.0`).

## [0.1.0] - 2026-12-24

*Note: date reflects the initial offline source snapshot timestamp; verify against the `v0.1.0` GitHub tag/release date if different.*

### Added

- Header-only C++17 library (`include/phys_guardrail/guardrail.hpp`, SPDX `Apache-2.0`) with zero external dependencies and `noexcept` steady-state zero-allocation APIs:
  - `check_state_soa` — `NaN`/`Inf`, AABB bounds, and velocity magnitude overflow validation with ARM NEON, x86 AVX2, and portable scalar backends (exact scalar lane reporting on fault).
  - `check_edge_strains` — topology-aware edge stretch validation honoring `kEdgeTorn` bitflags, vertex index bounds checks, and finite positive `rest_length` validation.
  - `hash_quantized_state` — deterministic 64-bit FNV-1a non-cryptographic state hash with `-0.0f`/`+0.0f` folding and canonical `NaN`/`Inf` encoding.
  - `validate_packet_header` — 24-byte little-endian `"PGRD"` binary frame header validation with version/limit checks, finite `dt` checks, overflow-safe `checked_mul_add`, and exact payload length verification.
  - `status_name` and `active_backend` helpers.
- Build and packaging files: `Makefile` (`test`, `test-scalar`, `test-san`, `bench`, `bench-scalar`, `clean`; enables `-Wunused-private-field` on Clang) and `CMakeLists.txt` (CMake 3.16+, `phys_guardrail::phys_guardrail` interface target, CTest registration, install/export rules).
- Standalone verification suite (`tests/test_guardrail.cpp`) covering scalar oracle differential checks across boundary lengths `{0, 1, 3, 4, 7, 8, 15, 16, 17, 1296}`, edge strains, deterministic hashing, targeted header traps, and `2,048` deterministic malformed-packet fuzz cases (seeded `XorShift64`).
- Zero-allocation steady-state microbenchmark (`benchmarks/bench_guardrail.cpp`) overriding global `operator new`/`operator delete` and asserting `0` steady-state heap allocations.
- GitHub Actions CI workflow (`.github/workflows/ci.yml`) running Linux (`g++`, `clang++` Make + CMake/CTest + `ASan`/`UBSan`) and macOS Apple Silicon (`clang++` NEON + scalar + `ASan`/`UBSan` + benchmarks).
- `LICENSE` (Apache License 2.0) and `README.md` with quick start and Apple Silicon `arm64` benchmark results.

### Security

- Initial release; no known CVEs or publicly reported security vulnerabilities.

[Unreleased]: https://github.com/0x3rs7777/phys-guardrail/compare/v0.1.0...HEAD
[0.1.0]: https://github.com/0x3rs7777/phys-guardrail/releases/tag/v0.1.0
