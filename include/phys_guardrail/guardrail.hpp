#ifndef PHYS_GUARDRAIL_GUARDRAIL_HPP_
#define PHYS_GUARDRAIL_GUARDRAIL_HPP_

// phys-guardrail: Header-only C++17 numerical guardrails, topology-aware
// strain checks, deterministic quantized state hashing, and binary frame packet
// validation for real-time physics simulations.
//
// Copyright 2026 Zhuoheng Jiang (Verse2Lab)
// SPDX-License-Identifier: Apache-2.0

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

#if !defined(PHYS_GUARDRAIL_FORCE_SCALAR)
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#define PHYS_GUARDRAIL_USE_NEON 1
#include <arm_neon.h>
#elif defined(__AVX2__)
#define PHYS_GUARDRAIL_USE_AVX2 1
#include <immintrin.h>
#endif
#endif

namespace phys_guardrail {

enum class Status : uint8_t {
  Ok = 0,
  NonFinite = 1,
  BoundsExceeded = 2,
  VelocityExceeded = 3,
  StrainExceeded = 4,
  InvalidPacket = 5,
  InvalidArgument = 6,
};

inline const char* status_name(Status s) noexcept {
  switch (s) {
    case Status::Ok:
      return "Ok";
    case Status::NonFinite:
      return "NonFinite";
    case Status::BoundsExceeded:
      return "BoundsExceeded";
    case Status::VelocityExceeded:
      return "VelocityExceeded";
    case Status::StrainExceeded:
      return "StrainExceeded";
    case Status::InvalidPacket:
      return "InvalidPacket";
    case Status::InvalidArgument:
      return "InvalidArgument";
  }
  return "Unknown";
}

enum EdgeFlag : uint8_t {
  kEdgeActive = 0u,
  kEdgeTorn = 1u,
  kEdgePinned = 2u,
};

struct GuardrailConfig {
  float aabb_min[3] = {-100.0f, -100.0f, -100.0f};
  float aabb_max[3] = {100.0f, 100.0f, 100.0f};
  float max_speed = 100.0f;
  float max_strain_ratio = 2.5f;
};

struct Report {
  Status status = Status::Ok;
  std::size_t index = 0;
  float observed_value = 0.0f;
  float limit_value = 0.0f;

  constexpr bool ok() const noexcept { return status == Status::Ok; }
};

struct StateViewSoA {
  const float* pos_x = nullptr;
  const float* pos_y = nullptr;
  const float* pos_z = nullptr;
  const float* vel_x = nullptr;
  const float* vel_y = nullptr;
  const float* vel_z = nullptr;
  std::size_t count = 0;
};

struct PacketHeader {
  uint32_t magic = 0;
  uint16_t version = 0;
  uint16_t flags = 0;
  uint32_t vertex_count = 0;
  uint32_t edge_count = 0;
  uint32_t payload_bytes = 0;
  float dt = 0.0f;
};

struct PacketLimits {
  uint32_t expected_magic = 0x50475244u;  // "PGRD"
  uint16_t supported_version = 1u;
  uint32_t max_vertices = 1u << 20;
  uint32_t max_edges = 1u << 22;
  uint32_t bytes_per_vertex = 24u;  // 6 * float32 (pos + vel)
  uint32_t bytes_per_edge = 16u;    // 2 * uint32 + float32 + uint32 padded
  float min_dt = 1e-6f;
  float max_dt = 0.1f;
};

inline constexpr const char* active_backend() noexcept {
#if defined(PHYS_GUARDRAIL_USE_NEON)
  return "neon";
#elif defined(PHYS_GUARDRAIL_USE_AVX2)
  return "avx2";
#else
  return "scalar";
#endif
}

namespace detail {

inline bool is_valid_config(const GuardrailConfig& cfg) noexcept {
  for (int i = 0; i < 3; ++i) {
    if (!std::isfinite(cfg.aabb_min[i]) || !std::isfinite(cfg.aabb_max[i])) {
      return false;
    }
    if (cfg.aabb_min[i] > cfg.aabb_max[i]) {
      return false;
    }
  }
  if (!std::isfinite(cfg.max_speed) || cfg.max_speed < 0.0f) {
    return false;
  }
  if (!std::isfinite(cfg.max_strain_ratio) || cfg.max_strain_ratio < 0.0f) {
    return false;
  }
  return true;
}

inline bool is_valid_state_view(const StateViewSoA& state) noexcept {
  if (state.count == 0) {
    return true;
  }
  return state.pos_x != nullptr && state.pos_y != nullptr &&
         state.pos_z != nullptr && state.vel_x != nullptr &&
         state.vel_y != nullptr && state.vel_z != nullptr;
}

inline Report check_vertex_scalar(const StateViewSoA& state, std::size_t i,
                                  const GuardrailConfig& cfg,
                                  float max_speed_sq) noexcept {
  const float px = state.pos_x[i];
  const float py = state.pos_y[i];
  const float pz = state.pos_z[i];
  const float vx = state.vel_x[i];
  const float vy = state.vel_y[i];
  const float vz = state.vel_z[i];

  if (!std::isfinite(px) || !std::isfinite(py) || !std::isfinite(pz)) {
    return Report{Status::NonFinite, i, px, 0.0f};
  }
  if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz)) {
    return Report{Status::NonFinite, i, vx, 0.0f};
  }

  if (px < cfg.aabb_min[0] || px > cfg.aabb_max[0]) {
    return Report{Status::BoundsExceeded, i, px,
                  px < cfg.aabb_min[0] ? cfg.aabb_min[0] : cfg.aabb_max[0]};
  }
  if (py < cfg.aabb_min[1] || py > cfg.aabb_max[1]) {
    return Report{Status::BoundsExceeded, i, py,
                  py < cfg.aabb_min[1] ? cfg.aabb_min[1] : cfg.aabb_max[1]};
  }
  if (pz < cfg.aabb_min[2] || pz > cfg.aabb_max[2]) {
    return Report{Status::BoundsExceeded, i, pz,
                  pz < cfg.aabb_min[2] ? cfg.aabb_min[2] : cfg.aabb_max[2]};
  }

  const float speed_sq = vx * vx + vy * vy + vz * vz;
  if (!std::isfinite(speed_sq)) {
    return Report{Status::VelocityExceeded, i, speed_sq, max_speed_sq};
  }
  if (speed_sq > max_speed_sq) {
    return Report{Status::VelocityExceeded, i, std::sqrt(speed_sq),
                  cfg.max_speed};
  }
  return Report{};
}

inline uint32_t read_u32_le(const uint8_t* p) noexcept {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8u) |
         (static_cast<uint32_t>(p[2]) << 16u) |
         (static_cast<uint32_t>(p[3]) << 24u);
}

inline uint16_t read_u16_le(const uint8_t* p) noexcept {
  return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) |
                               static_cast<uint16_t>(p[1] << 8u));
}

inline float read_f32_le(const uint8_t* p) noexcept {
  const uint32_t bits = read_u32_le(p);
  float val = 0.0f;
  std::memcpy(&val, &bits, sizeof(val));
  return val;
}

inline bool checked_mul_add(std::size_t a, std::size_t b, std::size_t c,
                            std::size_t d, std::size_t* out) noexcept {
  constexpr std::size_t kMax = std::numeric_limits<std::size_t>::max();
  if (b != 0 && a > kMax / b) return false;
  const std::size_t ab = a * b;
  if (d != 0 && c > kMax / d) return false;
  const std::size_t cd = c * d;
  if (ab > kMax - cd) return false;
  *out = ab + cd;
  return true;
}

inline uint32_t canonicalize_quantized(float v, float inv_quantum) noexcept {
  if (std::isnan(v)) {
    return 0x7FC00000u;
  }
  if (std::isinf(v)) {
    return std::signbit(v) ? 0xFF800000u : 0x7F800000u;
  }
  if (v == 0.0f) {
    // Fold -0.0f and +0.0f to the exact same bit pattern.
    return 0u;
  }
  const double scaled = static_cast<double>(v) * static_cast<double>(inv_quantum);
  const double max_i32 = static_cast<double>(std::numeric_limits<int32_t>::max());
  const double min_i32 = static_cast<double>(std::numeric_limits<int32_t>::min());
  if (scaled >= max_i32) {
    return static_cast<uint32_t>(std::numeric_limits<int32_t>::max());
  }
  if (scaled <= min_i32) {
    return static_cast<uint32_t>(std::numeric_limits<int32_t>::min());
  }
  const int32_t q = static_cast<int32_t>(std::llround(scaled));
  return q == 0 ? 0u : static_cast<uint32_t>(q);
}

inline uint64_t fnv1a_mix_u32(uint64_t h, uint32_t v) noexcept {
  constexpr uint64_t kPrime = 1099511628211ULL;
  for (int b = 0; b < 4; ++b) {
    h ^= static_cast<uint64_t>((v >> (b * 8)) & 0xFFu);
    h *= kPrime;
  }
  return h;
}

#if defined(PHYS_GUARDRAIL_USE_NEON)
inline bool any_lane_true_neon(uint32x4_t mask) noexcept {
  uint32_t lanes[4];
  vst1q_u32(lanes, mask);
  return (lanes[0] | lanes[1] | lanes[2] | lanes[3]) != 0u;
}
#endif

#if defined(PHYS_GUARDRAIL_USE_AVX2)
inline bool any_lane_true_avx2(__m256 mask) noexcept {
  return _mm256_movemask_ps(mask) != 0;
}
#endif

}  // namespace detail

inline Report check_state_soa(const StateViewSoA& state,
                              const GuardrailConfig& cfg) noexcept {
  if (!detail::is_valid_config(cfg) || !detail::is_valid_state_view(state)) {
    return Report{Status::InvalidArgument, 0, 0.0f, 0.0f};
  }
  const float max_speed_sq = cfg.max_speed * cfg.max_speed;
  std::size_t i = 0;

#if defined(PHYS_GUARDRAIL_USE_NEON)
  const float32x4_t min_x = vdupq_n_f32(cfg.aabb_min[0]);
  const float32x4_t max_x = vdupq_n_f32(cfg.aabb_max[0]);
  const float32x4_t min_y = vdupq_n_f32(cfg.aabb_min[1]);
  const float32x4_t max_y = vdupq_n_f32(cfg.aabb_max[1]);
  const float32x4_t min_z = vdupq_n_f32(cfg.aabb_min[2]);
  const float32x4_t max_z = vdupq_n_f32(cfg.aabb_max[2]);
  const float32x4_t max_v2 = vdupq_n_f32(max_speed_sq);
  const float32x4_t inf_v = vdupq_n_f32(std::numeric_limits<float>::infinity());
  const uint32x4_t exp_mask = vdupq_n_u32(0x7F800000u);

  for (; i + 4 <= state.count; i += 4) {
    const float32x4_t px = vld1q_f32(state.pos_x + i);
    const float32x4_t py = vld1q_f32(state.pos_y + i);
    const float32x4_t pz = vld1q_f32(state.pos_z + i);
    const float32x4_t vx = vld1q_f32(state.vel_x + i);
    const float32x4_t vy = vld1q_f32(state.vel_y + i);
    const float32x4_t vz = vld1q_f32(state.vel_z + i);

    // A float is non-finite iff (bits & 0x7F800000) == 0x7F800000.
    const uint32x4_t nf_px = vceqq_u32(vandq_u32(vreinterpretq_u32_f32(px), exp_mask), exp_mask);
    const uint32x4_t nf_py = vceqq_u32(vandq_u32(vreinterpretq_u32_f32(py), exp_mask), exp_mask);
    const uint32x4_t nf_pz = vceqq_u32(vandq_u32(vreinterpretq_u32_f32(pz), exp_mask), exp_mask);
    const uint32x4_t nf_vx = vceqq_u32(vandq_u32(vreinterpretq_u32_f32(vx), exp_mask), exp_mask);
    const uint32x4_t nf_vy = vceqq_u32(vandq_u32(vreinterpretq_u32_f32(vy), exp_mask), exp_mask);
    const uint32x4_t nf_vz = vceqq_u32(vandq_u32(vreinterpretq_u32_f32(vz), exp_mask), exp_mask);
    const uint32x4_t non_finite = vorrq_u32(vorrq_u32(vorrq_u32(nf_px, nf_py), nf_pz),
                                            vorrq_u32(vorrq_u32(nf_vx, nf_vy), nf_vz));

    const uint32x4_t ob_x = vorrq_u32(vcltq_f32(px, min_x), vcgtq_f32(px, max_x));
    const uint32x4_t ob_y = vorrq_u32(vcltq_f32(py, min_y), vcgtq_f32(py, max_y));
    const uint32x4_t ob_z = vorrq_u32(vcltq_f32(pz, min_z), vcgtq_f32(pz, max_z));
    const uint32x4_t out_of_bounds = vorrq_u32(vorrq_u32(ob_x, ob_y), ob_z);

    const float32x4_t v2 = vaddq_f32(vaddq_f32(vmulq_f32(vx, vx), vmulq_f32(vy, vy)),
                                     vmulq_f32(vz, vz));
    const uint32x4_t v2_bad = vorrq_u32(vcgtq_f32(v2, max_v2), vceqq_f32(v2, inf_v));

    const uint32x4_t any_bad = vorrq_u32(vorrq_u32(non_finite, out_of_bounds), v2_bad);
    if (detail::any_lane_true_neon(any_bad)) {
      for (std::size_t lane = 0; lane < 4; ++lane) {
        const Report r = detail::check_vertex_scalar(state, i + lane, cfg, max_speed_sq);
        if (!r.ok()) {
          return r;
        }
      }
    }
  }
#elif defined(PHYS_GUARDRAIL_USE_AVX2)
  const __m256 min_x = _mm256_set1_ps(cfg.aabb_min[0]);
  const __m256 max_x = _mm256_set1_ps(cfg.aabb_max[0]);
  const __m256 min_y = _mm256_set1_ps(cfg.aabb_min[1]);
  const __m256 max_y = _mm256_set1_ps(cfg.aabb_max[1]);
  const __m256 min_z = _mm256_set1_ps(cfg.aabb_min[2]);
  const __m256 max_z = _mm256_set1_ps(cfg.aabb_max[2]);
  const __m256 max_v2 = _mm256_set1_ps(max_speed_sq);
  const __m256 inf_v = _mm256_set1_ps(std::numeric_limits<float>::infinity());
  const __m256i exp_mask = _mm256_set1_epi32(0x7F800000);

  auto non_finite_mask = [&](__m256 v) noexcept {
    const __m256i masked = _mm256_and_si256(_mm256_castps_si256(v), exp_mask);
    return _mm256_castsi256_ps(_mm256_cmpeq_epi32(masked, exp_mask));
  };

  for (; i + 8 <= state.count; i += 8) {
    const __m256 px = _mm256_loadu_ps(state.pos_x + i);
    const __m256 py = _mm256_loadu_ps(state.pos_y + i);
    const __m256 pz = _mm256_loadu_ps(state.pos_z + i);
    const __m256 vx = _mm256_loadu_ps(state.vel_x + i);
    const __m256 vy = _mm256_loadu_ps(state.vel_y + i);
    const __m256 vz = _mm256_loadu_ps(state.vel_z + i);

    const __m256 nf = _mm256_or_ps(
        _mm256_or_ps(_mm256_or_ps(non_finite_mask(px), non_finite_mask(py)),
                     non_finite_mask(pz)),
        _mm256_or_ps(_mm256_or_ps(non_finite_mask(vx), non_finite_mask(vy)),
                     non_finite_mask(vz)));

    const __m256 ob_x = _mm256_or_ps(_mm256_cmp_ps(px, min_x, _CMP_LT_OQ),
                                     _mm256_cmp_ps(px, max_x, _CMP_GT_OQ));
    const __m256 ob_y = _mm256_or_ps(_mm256_cmp_ps(py, min_y, _CMP_LT_OQ),
                                     _mm256_cmp_ps(py, max_y, _CMP_GT_OQ));
    const __m256 ob_z = _mm256_or_ps(_mm256_cmp_ps(pz, min_z, _CMP_LT_OQ),
                                     _mm256_cmp_ps(pz, max_z, _CMP_GT_OQ));
    const __m256 ob = _mm256_or_ps(_mm256_or_ps(ob_x, ob_y), ob_z);

    const __m256 v2 = _mm256_add_ps(
        _mm256_add_ps(_mm256_mul_ps(vx, vx), _mm256_mul_ps(vy, vy)),
        _mm256_mul_ps(vz, vz));
    const __m256 v2_bad = _mm256_or_ps(_mm256_cmp_ps(v2, max_v2, _CMP_GT_OQ),
                                       _mm256_cmp_ps(v2, inf_v, _CMP_EQ_OQ));

    const __m256 any_bad = _mm256_or_ps(_mm256_or_ps(nf, ob), v2_bad);
    if (detail::any_lane_true_avx2(any_bad)) {
      for (std::size_t lane = 0; lane < 8; ++lane) {
        const Report r = detail::check_vertex_scalar(state, i + lane, cfg, max_speed_sq);
        if (!r.ok()) {
          return r;
        }
      }
    }
  }
#endif

  for (; i < state.count; ++i) {
    const Report r = detail::check_vertex_scalar(state, i, cfg, max_speed_sq);
    if (!r.ok()) {
      return r;
    }
  }
  return Report{};
}

// Topology-aware edge strain validation.
// Edges flagged with `kEdgeTorn` are intentionally skipped so valid topology
// cuts or seam tears never trigger false-positive continuum strain violations.
inline Report check_edge_strains(const float* pos_x, const float* pos_y,
                                 const float* pos_z, std::size_t vertex_count,
                                 const uint32_t* edge_a, const uint32_t* edge_b,
                                 const float* rest_length,
                                 const uint8_t* edge_flags,
                                 std::size_t edge_count,
                                 float max_strain_ratio) noexcept {
  if (!std::isfinite(max_strain_ratio) || max_strain_ratio < 0.0f) {
    return Report{Status::InvalidArgument, 0, max_strain_ratio, 0.0f};
  }
  if (edge_count == 0) {
    return Report{};
  }
  if (!pos_x || !pos_y || !pos_z || !edge_a || !edge_b || !rest_length) {
    return Report{Status::InvalidArgument, 0, 0.0f, 0.0f};
  }

  const float max_ratio_sq = max_strain_ratio * max_strain_ratio;
  for (std::size_t e = 0; e < edge_count; ++e) {
    if (edge_flags != nullptr && (edge_flags[e] & kEdgeTorn) != 0u) {
      continue;
    }
    const uint32_t ia = edge_a[e];
    const uint32_t ib = edge_b[e];
    if (ia >= vertex_count || ib >= vertex_count) {
      return Report{Status::InvalidArgument, e, static_cast<float>(ia >= vertex_count ? ia : ib),
                    static_cast<float>(vertex_count)};
    }
    const float rl = rest_length[e];
    if (!std::isfinite(rl) || rl <= 0.0f) {
      return Report{Status::InvalidArgument, e, rl, 0.0f};
    }

    const float dx = pos_x[ib] - pos_x[ia];
    const float dy = pos_y[ib] - pos_y[ia];
    const float dz = pos_z[ib] - pos_z[ia];
    const float dist_sq = dx * dx + dy * dy + dz * dz;
    if (!std::isfinite(dist_sq)) {
      return Report{Status::NonFinite, e, dist_sq, max_strain_ratio};
    }

    const float rl_sq = rl * rl;
    if (dist_sq > max_ratio_sq * rl_sq) {
      const float ratio = std::sqrt(dist_sq) / rl;
      return Report{Status::StrainExceeded, e, ratio, max_strain_ratio};
    }
  }
  return Report{};
}

// Computes a deterministic 64-bit FNV-1a hash over quantized SoA positions and
// optional velocities. Signed zeros (-0.0f and +0.0f) normalize identically.
inline uint64_t hash_quantized_state(const StateViewSoA& state,
                                     float quantum = 1e-4f) noexcept {
  constexpr uint64_t kOffsetBasis = 14695981039346656037ULL;
  if (!detail::is_valid_state_view(state) || !std::isfinite(quantum) || quantum <= 0.0f) {
    return 0ULL;
  }
  const float inv_q = 1.0f / quantum;
  uint64_t h = kOffsetBasis;
  h = detail::fnv1a_mix_u32(h, static_cast<uint32_t>(state.count & 0xFFFFFFFFu));
  for (std::size_t i = 0; i < state.count; ++i) {
    h = detail::fnv1a_mix_u32(h, detail::canonicalize_quantized(state.pos_x[i], inv_q));
    h = detail::fnv1a_mix_u32(h, detail::canonicalize_quantized(state.pos_y[i], inv_q));
    h = detail::fnv1a_mix_u32(h, detail::canonicalize_quantized(state.pos_z[i], inv_q));
    h = detail::fnv1a_mix_u32(h, detail::canonicalize_quantized(state.vel_x[i], inv_q));
    h = detail::fnv1a_mix_u32(h, detail::canonicalize_quantized(state.vel_y[i], inv_q));
    h = detail::fnv1a_mix_u32(h, detail::canonicalize_quantized(state.vel_z[i], inv_q));
  }
  return h;
}

// Validates a 24-byte little-endian binary physics frame packet header.
// Layout:
//   [0..3]   uint32 magic ("PGRD" = 0x50475244)
//   [4..5]   uint16 version
//   [6..7]   uint16 flags
//   [8..11]  uint32 vertex_count
//   [12..15] uint32 edge_count
//   [16..19] uint32 payload_bytes
//   [20..23] float32 dt
inline constexpr std::size_t kPacketHeaderBytes = 24u;

inline Report validate_packet_header(const uint8_t* data, std::size_t total_bytes,
                                     const PacketLimits& limits = PacketLimits{},
                                     PacketHeader* out_header = nullptr) noexcept {
  if (data == nullptr || total_bytes < kPacketHeaderBytes) {
    return Report{Status::InvalidPacket, 0, static_cast<float>(total_bytes),
                  static_cast<float>(kPacketHeaderBytes)};
  }

  PacketHeader hdr;
  hdr.magic = detail::read_u32_le(data + 0);
  hdr.version = detail::read_u16_le(data + 4);
  hdr.flags = detail::read_u16_le(data + 6);
  hdr.vertex_count = detail::read_u32_le(data + 8);
  hdr.edge_count = detail::read_u32_le(data + 12);
  hdr.payload_bytes = detail::read_u32_le(data + 16);
  hdr.dt = detail::read_f32_le(data + 20);

  if (hdr.magic != limits.expected_magic) {
    return Report{Status::InvalidPacket, 0, static_cast<float>(hdr.magic),
                  static_cast<float>(limits.expected_magic)};
  }
  if (hdr.version != limits.supported_version) {
    return Report{Status::InvalidPacket, 4, static_cast<float>(hdr.version),
                  static_cast<float>(limits.supported_version)};
  }
  if (hdr.vertex_count > limits.max_vertices) {
    return Report{Status::InvalidPacket, 8, static_cast<float>(hdr.vertex_count),
                  static_cast<float>(limits.max_vertices)};
  }
  if (hdr.edge_count > limits.max_edges) {
    return Report{Status::InvalidPacket, 12, static_cast<float>(hdr.edge_count),
                  static_cast<float>(limits.max_edges)};
  }
  if (!std::isfinite(hdr.dt) || hdr.dt < limits.min_dt || hdr.dt > limits.max_dt) {
    return Report{Status::InvalidPacket, 20, hdr.dt, limits.max_dt};
  }

  std::size_t expected_payload = 0;
  if (!detail::checked_mul_add(hdr.vertex_count, limits.bytes_per_vertex,
                               hdr.edge_count, limits.bytes_per_edge,
                               &expected_payload)) {
    return Report{Status::InvalidPacket, 16, 0.0f, 0.0f};
  }
  if (static_cast<std::size_t>(hdr.payload_bytes) != expected_payload) {
    return Report{Status::InvalidPacket, 16, static_cast<float>(hdr.payload_bytes),
                  static_cast<float>(expected_payload)};
  }
  if (total_bytes - kPacketHeaderBytes != expected_payload) {
    return Report{Status::InvalidPacket, 16,
                  static_cast<float>(total_bytes - kPacketHeaderBytes),
                  static_cast<float>(expected_payload)};
  }

  if (out_header != nullptr) {
    *out_header = hdr;
  }
  return Report{};
}

}  // namespace phys_guardrail

#endif  // PHYS_GUARDRAIL_GUARDRAIL_HPP_
