# Security Policy

## Supported Versions

| Version | Supported | Notes |
| --- | --- | --- |
| `0.1.x` | Yes | Current release line (`0.1.0` published snapshot; `0.1.1` compliance patch draft) |
| `< 0.1.0` | No | Pre-release / unsupported |

Security fixes and hardening updates are applied on the `main` branch and released as patch versions in the `0.1.x` line.

## Reporting a Vulnerability

Please **do not** report suspected security vulnerabilities through public GitHub issues, pull requests, or discussions.

Send a private report to:

- **Email:** `shenweitaihuzhiguang@gmail.com`
- **Subject:** `[phys-guardrail security] <brief summary>`

If GitHub Private Vulnerability Reporting is enabled on `0x3rs7777/phys-guardrail`, you may also submit a report privately via the repository **Security** tab (GitHub Security Advisories).

Please include:

1. The affected version, commit SHA, or tag.
2. The compiler, version, architecture, and build flags used (e.g., `clang++`, `g++`, `-DPHYS_GUARDRAIL_FORCE_SCALAR=1`, `-mavx2`).
3. A minimal reproducible input or test case (for packet header issues, hex bytes plus `PacketLimits` values).
4. Observed behavior vs. expected behavior and potential impact.

## Response Timeline

The maintainer aims to meet the following response targets (best effort for a single-maintainer open-source project):

- **Initial acknowledgement:** within **3 business days** (well within the OpenSSF 14-day guideline).
- **Initial triage and severity assessment:** within **7 calendar days**.
- **Remediation or documented mitigation target:** within **14 calendar days** for critical/high-severity issues, and within **60 days** for medium-severity issues.
- **Coordinated disclosure:** once a fix is merged and released, a summary will be recorded in `CHANGELOG.md` (and a GitHub Security Advisory if applicable). Reporters will be credited if they wish.

## Security Scope and Boundaries

`phys-guardrail` is a **zero-dependency, header-only C++17 validation library**. Understanding its exact scope is important when evaluating security reports:

### In Scope

- `check_state_soa`: finite (`NaN`/`Inf`) checks, AABB bounds checks, and velocity overflow checks across ARM NEON, x86 AVX2, and portable scalar backends (with scalar fallback on fault detection).
- `check_edge_strains`: topology-aware edge stretch validation honoring `kEdgeTorn`, vertex index range checks, and rest-length sanity checks.
- `hash_quantized_state`: deterministic 64-bit FNV-1a state hashing with canonicalized `NaN`/`Inf` and `-0.0f`/`+0.0f` folding.
- `validate_packet_header`: parsing and bounds/overflow validation of the 24-byte little-endian `"PGRD"` binary frame header (`magic`, `version`, vertex/edge limits, finite `dt`, checked `size_t` multiplication/addition, exact payload length match).

### Out of Scope / Non-Goals

- **Not a physics solver:** it validates invariants; it does not integrate dynamics, allocate simulation buffers, or execute GPU kernels.
- **Not a cryptographic library:** `hash_quantized_state` uses **FNV-1a (64-bit)**, a non-cryptographic checksum for regression and determinism verification. Do **not** use it for passwords, authentication, signatures, or tamper resistance against adversaries.
- **Not a network service or full payload parser:** `validate_packet_header` validates only the 24-byte header and declared payload size. Callers remain responsible for enforcing transport limits, timeouts, and validating payload element contents after the header check.
- **Caller memory-safety contract:** callers must supply readable, non-dangling pointers valid for at least `count`, `vertex_count`, `edge_count`, or `total_bytes` elements. Passing truncated buffers with an overstated length is undefined behavior in C++.
- **Binary hardening:** because `phys-guardrail` is header-only, executable hardening flags (e.g., stack protectors, PIE, ASLR, RELRO, Control-Flow Integrity) are controlled by the downstream consumer's build system.

## Existing Verification & Hardening Controls

The repository enforces the following automated checks across `Makefile`, `CMakeLists.txt`, and `.github/workflows/ci.yml`:

- **Strict C++17 compiler warnings:** `-std=c++17 -O3 -Wall -Wextra -Werror` on all targets, plus `-Wunused-private-field` when compiled with Clang via `Makefile`.
- **Runtime sanitizers (`ASan` + `UBSan`):** `make test-san` runs in CI on Linux (`g++`, `clang++`) and macOS Apple Silicon (`clang++`) with `-fsanitize=address,undefined -fno-omit-frame-pointer`.
- **Deterministic differential & malformed-packet fuzz suite:** `tests/test_guardrail.cpp` cross-checks SIMD/native vs. scalar oracle behavior across boundary lengths and faults, and validates `2,048` deterministic malformed-packet fuzz cases (seeded `XorShift64`, including targeted truncation, bad magic/version, `NaN` `dt`, and `size_t` overflow traps).
- **Zero steady-state heap allocation check:** `benchmarks/bench_guardrail.cpp` overrides global `operator new`/`operator delete` and exits non-zero if any steady-state heap allocation occurs.

*Known verification gaps (tracked openly):*

- Default `Makefile` and CI workflows do not currently pass `-mavx2`, so the AVX2 code path in `guardrail.hpp` is not exercised on default GitHub-hosted Linux runners unless explicitly enabled.
- Compiler warnings and sanitizers do not replace a dedicated C++ static analyzer (such as GitHub CodeQL, `clang-tidy`, or `cppcheck`); adding one is recommended for future releases.
