// Standalone test and fuzz verification suite for phys-guardrail.
// Copyright 2026 Zhuoheng Jiang (Verse2Lab)
// SPDX-License-Identifier: Apache-2.0

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <vector>

#include "phys_guardrail/guardrail.hpp"

namespace {

using phys_guardrail::EdgeFlag;
using phys_guardrail::GuardrailConfig;
using phys_guardrail::PacketHeader;
using phys_guardrail::PacketLimits;
using phys_guardrail::Report;
using phys_guardrail::StateViewSoA;
using phys_guardrail::Status;

std::size_t g_checks = 0;
std::size_t g_failures = 0;
double g_max_speed_rel_err = 0.0;

void check_impl(bool cond, const char* expr, int line) {
  ++g_checks;
  if (!cond) {
    ++g_failures;
    std::fprintf(stderr, "[FAIL] line %d: %s\n", line, expr);
  }
}

#define CHECK(expr) check_impl((expr), #expr, __LINE__)

struct XorShift64 {
  uint64_t s = 0x9E3779B97F4A7C15ULL;
  uint64_t next_u64() {
    uint64_t x = s;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    s = x;
    return x;
  }
  uint32_t next_u32() { return static_cast<uint32_t>(next_u64() & 0xFFFFFFFFu); }
  float next_range(float lo, float hi) {
    const double t = static_cast<double>(next_u32()) / static_cast<double>(0xFFFFFFFFu);
    return static_cast<float>(lo + (hi - lo) * t);
  }
};

struct StateBuf {
  std::vector<float> px, py, pz, vx, vy, vz;
  explicit StateBuf(std::size_t n) : px(n, 0.0f), py(n, 0.0f), pz(n, 0.0f),
                                     vx(n, 0.0f), vy(n, 0.0f), vz(n, 0.0f) {}
  StateViewSoA view() const {
    return StateViewSoA{px.data(), py.data(), pz.data(),
                        vx.data(), vy.data(), vz.data(), px.size()};
  }
};

// Pure scalar reference oracle for differential verification against SIMD paths.
Report oracle_check_state(const StateViewSoA& s, const GuardrailConfig& cfg) {
  const float max_v2 = cfg.max_speed * cfg.max_speed;
  for (std::size_t i = 0; i < s.count; ++i) {
    if (!std::isfinite(s.pos_x[i]) || !std::isfinite(s.pos_y[i]) || !std::isfinite(s.pos_z[i]) ||
        !std::isfinite(s.vel_x[i]) || !std::isfinite(s.vel_y[i]) || !std::isfinite(s.vel_z[i])) {
      return Report{Status::NonFinite, i, 0.0f, 0.0f};
    }
    if (s.pos_x[i] < cfg.aabb_min[0] || s.pos_x[i] > cfg.aabb_max[0] ||
        s.pos_y[i] < cfg.aabb_min[1] || s.pos_y[i] > cfg.aabb_max[1] ||
        s.pos_z[i] < cfg.aabb_min[2] || s.pos_z[i] > cfg.aabb_max[2]) {
      return Report{Status::BoundsExceeded, i, 0.0f, 0.0f};
    }
    const double d_v2 = static_cast<double>(s.vel_x[i]) * s.vel_x[i] +
                        static_cast<double>(s.vel_y[i]) * s.vel_y[i] +
                        static_cast<double>(s.vel_z[i]) * s.vel_z[i];
    const float f_v2 = s.vel_x[i] * s.vel_x[i] + s.vel_y[i] * s.vel_y[i] + s.vel_z[i] * s.vel_z[i];
    if (d_v2 > 0.0 && std::isfinite(f_v2)) {
      const double rel = std::fabs(static_cast<double>(f_v2) - d_v2) / d_v2;
      if (rel > g_max_speed_rel_err) {
        g_max_speed_rel_err = rel;
      }
    }
    if (!std::isfinite(f_v2) || f_v2 > max_v2) {
      return Report{Status::VelocityExceeded, i, std::sqrt(f_v2), cfg.max_speed};
    }
  }
  return Report{};
}

void write_u16_le(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFFu);
  p[1] = static_cast<uint8_t>((v >> 8u) & 0xFFu);
}

void write_u32_le(uint8_t* p, uint32_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFFu);
  p[1] = static_cast<uint8_t>((v >> 8u) & 0xFFu);
  p[2] = static_cast<uint8_t>((v >> 16u) & 0xFFu);
  p[3] = static_cast<uint8_t>((v >> 24u) & 0xFFu);
}

void write_f32_le(uint8_t* p, float v) {
  uint32_t bits = 0;
  std::memcpy(&bits, &v, sizeof(bits));
  write_u32_le(p, bits);
}

void test_state_boundaries_and_oracle() {
  const GuardrailConfig cfg{{-50.0f, -50.0f, -50.0f}, {50.0f, 50.0f, 50.0f}, 40.0f, 2.5f};
  const std::size_t lengths[] = {0, 1, 3, 4, 7, 8, 15, 16, 17, 1296};
  XorShift64 rng;

  for (std::size_t n : lengths) {
    StateBuf buf(n);
    for (std::size_t i = 0; i < n; ++i) {
      buf.px[i] = rng.next_range(-49.0f, 49.0f);
      buf.py[i] = rng.next_range(-49.0f, 49.0f);
      buf.pz[i] = rng.next_range(-49.0f, 49.0f);
      buf.vx[i] = rng.next_range(-15.0f, 15.0f);
      buf.vy[i] = rng.next_range(-15.0f, 15.0f);
      buf.vz[i] = rng.next_range(-15.0f, 15.0f);
    }
    const Report r_ok = phys_guardrail::check_state_soa(buf.view(), cfg);
    const Report o_ok = oracle_check_state(buf.view(), cfg);
    CHECK(r_ok.status == Status::Ok);
    CHECK(o_ok.status == Status::Ok);

    if (n == 0) continue;

    // Test faults at first, middle, and tail indices.
    const std::size_t probes[] = {0, n / 2, n - 1};
    for (std::size_t idx : probes) {
      // NaN position fault
      {
        StateBuf b = buf;
        b.py[idx] = std::numeric_limits<float>::quiet_NaN();
        const Report r = phys_guardrail::check_state_soa(b.view(), cfg);
        const Report o = oracle_check_state(b.view(), cfg);
        CHECK(r.status == Status::NonFinite && r.index == idx);
        CHECK(r.status == o.status && r.index == o.index);
      }
      // +Inf velocity fault
      {
        StateBuf b = buf;
        b.vz[idx] = std::numeric_limits<float>::infinity();
        const Report r = phys_guardrail::check_state_soa(b.view(), cfg);
        const Report o = oracle_check_state(b.view(), cfg);
        CHECK(r.status == Status::NonFinite && r.index == idx);
        CHECK(r.status == o.status && r.index == o.index);
      }
      // AABB bounds fault
      {
        StateBuf b = buf;
        b.pz[idx] = 50.5f;
        const Report r = phys_guardrail::check_state_soa(b.view(), cfg);
        const Report o = oracle_check_state(b.view(), cfg);
        CHECK(r.status == Status::BoundsExceeded && r.index == idx);
        CHECK(r.status == o.status && r.index == o.index);
      }
      // Velocity overflow fault (finite components, exceeding max_speed)
      {
        StateBuf b = buf;
        b.vx[idx] = 30.0f;
        b.vy[idx] = 30.0f;
        b.vz[idx] = 0.0f;
        const Report r = phys_guardrail::check_state_soa(b.view(), cfg);
        const Report o = oracle_check_state(b.view(), cfg);
        CHECK(r.status == Status::VelocityExceeded && r.index == idx);
        CHECK(r.status == o.status && r.index == o.index);
      }
    }
  }

  // Invalid config and null pointer handling
  GuardrailConfig bad_cfg = cfg;
  bad_cfg.aabb_min[0] = 10.0f;
  bad_cfg.aabb_max[0] = -10.0f;
  CHECK(phys_guardrail::check_state_soa(StateViewSoA{}, bad_cfg).status == Status::InvalidArgument);
  StateViewSoA null_view;
  null_view.count = 4;
  CHECK(phys_guardrail::check_state_soa(null_view, cfg).status == Status::InvalidArgument);
}

void test_topology_aware_strains() {
  const std::vector<float> px = {0.0f, 1.0f, 5.0f, 10.0f};
  const std::vector<float> py = {0.0f, 0.0f, 0.0f, 0.0f};
  const std::vector<float> pz = {0.0f, 0.0f, 0.0f, 0.0f};
  const std::vector<uint32_t> ea = {0, 1, 2};
  const std::vector<uint32_t> eb = {1, 2, 3};
  const std::vector<float> rest = {1.0f, 1.0f, 2.0f};

  // Edge 1 (1->2) stretches 4x (> 2.5x). Without torn flag it must fail.
  {
    const std::vector<uint8_t> flags = {EdgeFlag::kEdgeActive, EdgeFlag::kEdgeActive,
                                        EdgeFlag::kEdgeActive};
    const Report r = phys_guardrail::check_edge_strains(
        px.data(), py.data(), pz.data(), px.size(), ea.data(), eb.data(),
        rest.data(), flags.data(), ea.size(), 2.5f);
    CHECK(r.status == Status::StrainExceeded);
    CHECK(r.index == 1);
  }

  // Once Edge 1 is marked kEdgeTorn, it must not trigger a false positive.
  {
    const std::vector<uint8_t> flags = {EdgeFlag::kEdgeActive, EdgeFlag::kEdgeTorn,
                                        EdgeFlag::kEdgePinned};
    const Report r = phys_guardrail::check_edge_strains(
        px.data(), py.data(), pz.data(), px.size(), ea.data(), eb.data(),
        rest.data(), flags.data(), ea.size(), 2.5f);
    CHECK(r.status == Status::Ok);
  }

  // Edge 2 (2->3) stretched to 5.0 / 2.0 = 2.5x (exact boundary, allowed).
  // Slightly tighter threshold 2.49x must flag edge 2.
  {
    const std::vector<uint8_t> flags = {EdgeFlag::kEdgeActive, EdgeFlag::kEdgeTorn,
                                        EdgeFlag::kEdgeActive};
    const Report r = phys_guardrail::check_edge_strains(
        px.data(), py.data(), pz.data(), px.size(), ea.data(), eb.data(),
        rest.data(), flags.data(), ea.size(), 2.49f);
    CHECK(r.status == Status::StrainExceeded);
    CHECK(r.index == 2);
  }

  // Out-of-range vertex index must return InvalidArgument.
  {
    const std::vector<uint32_t> bad_eb = {1, 99, 3};
    const Report r = phys_guardrail::check_edge_strains(
        px.data(), py.data(), pz.data(), px.size(), ea.data(), bad_eb.data(),
        rest.data(), nullptr, ea.size(), 2.5f);
    CHECK(r.status == Status::InvalidArgument);
  }
}

void test_deterministic_hash() {
  StateBuf a(8);
  StateBuf b(8);
  a.px[0] = +0.0f;
  b.px[0] = -0.0f;
  a.py[3] = 1.23456f;
  b.py[3] = 1.23456f;

  const uint64_t ha = phys_guardrail::hash_quantized_state(a.view(), 1e-4f);
  const uint64_t hb = phys_guardrail::hash_quantized_state(b.view(), 1e-4f);
  CHECK(ha != 0ULL);
  CHECK(ha == hb);

  // Perturb by one quantum step and verify hash changes.
  b.py[3] += 1e-3f;
  const uint64_t hc = phys_guardrail::hash_quantized_state(b.view(), 1e-4f);
  CHECK(hc != ha);

  // Invalid quantum returns 0.
  CHECK(phys_guardrail::hash_quantized_state(a.view(), 0.0f) == 0ULL);
}

void test_packet_validation_and_fuzz() {
  const PacketLimits lim;
  const uint32_t v = 16;
  const uint32_t e = 24;
  const uint32_t payload = v * lim.bytes_per_vertex + e * lim.bytes_per_edge;
  std::vector<uint8_t> pkt(phys_guardrail::kPacketHeaderBytes + payload, 0u);

  write_u32_le(pkt.data() + 0, lim.expected_magic);
  write_u16_le(pkt.data() + 4, lim.supported_version);
  write_u16_le(pkt.data() + 6, 0u);
  write_u32_le(pkt.data() + 8, v);
  write_u32_le(pkt.data() + 12, e);
  write_u32_le(pkt.data() + 16, payload);
  write_f32_le(pkt.data() + 20, 1.0f / 60.0f);

  PacketHeader hdr;
  CHECK(phys_guardrail::validate_packet_header(pkt.data(), pkt.size(), lim, &hdr).ok());
  CHECK(hdr.vertex_count == v && hdr.edge_count == e);

  // Targeted mutation traps
  CHECK(phys_guardrail::validate_packet_header(nullptr, 100, lim).status == Status::InvalidPacket);
  CHECK(phys_guardrail::validate_packet_header(pkt.data(), 10, lim).status == Status::InvalidPacket);
  CHECK(phys_guardrail::validate_packet_header(pkt.data(), pkt.size() - 1, lim).status ==
        Status::InvalidPacket);

  {
    std::vector<uint8_t> bad = pkt;
    write_u32_le(bad.data() + 0, 0xDEADBEEFu);
    CHECK(phys_guardrail::validate_packet_header(bad.data(), bad.size(), lim).status ==
          Status::InvalidPacket);
  }
  {
    std::vector<uint8_t> bad = pkt;
    write_u16_le(bad.data() + 4, 99u);
    CHECK(phys_guardrail::validate_packet_header(bad.data(), bad.size(), lim).status ==
          Status::InvalidPacket);
  }
  {
    std::vector<uint8_t> bad = pkt;
    write_f32_le(bad.data() + 20, std::numeric_limits<float>::quiet_NaN());
    CHECK(phys_guardrail::validate_packet_header(bad.data(), bad.size(), lim).status ==
          Status::InvalidPacket);
  }
  {
    // Overflow vertex_count * bytes_per_vertex trap
    std::vector<uint8_t> bad = pkt;
    PacketLimits wide = lim;
    wide.max_vertices = 0xFFFFFFFFu;
    write_u32_le(bad.data() + 8, 0x40000000u);
    CHECK(phys_guardrail::validate_packet_header(bad.data(), bad.size(), wide).status ==
          Status::InvalidPacket);
  }

  // 2,048 deterministic malformed-packet fuzz cases
  XorShift64 rng;
  std::size_t fuzz_rejected = 0;
  for (std::size_t iter = 0; iter < 2048; ++iter) {
    const std::size_t len = static_cast<std::size_t>(rng.next_u32() % 64u);
    std::vector<uint8_t> raw(len);
    for (std::size_t j = 0; j < len; ++j) {
      raw[j] = static_cast<uint8_t>(rng.next_u32() & 0xFFu);
    }
    if (iter % 4 == 0 && len >= phys_guardrail::kPacketHeaderBytes) {
      // Keep magic valid to hit deeper parser branches.
      write_u32_le(raw.data() + 0, lim.expected_magic);
      write_u16_le(raw.data() + 4, static_cast<uint16_t>(rng.next_u32() % 3u));
    }
    const Report r = phys_guardrail::validate_packet_header(raw.data(), raw.size(), lim);
    if (!r.ok()) {
      ++fuzz_rejected;
      CHECK(r.status == Status::InvalidPacket);
    }
  }
  CHECK(fuzz_rejected == 2048);
}

void test_status_names() {
  CHECK(std::strcmp(phys_guardrail::status_name(Status::Ok), "Ok") == 0);
  CHECK(std::strcmp(phys_guardrail::status_name(Status::NonFinite), "NonFinite") == 0);
  CHECK(std::strcmp(phys_guardrail::status_name(Status::BoundsExceeded), "BoundsExceeded") == 0);
  CHECK(std::strcmp(phys_guardrail::status_name(Status::VelocityExceeded), "VelocityExceeded") == 0);
  CHECK(std::strcmp(phys_guardrail::status_name(Status::StrainExceeded), "StrainExceeded") == 0);
  CHECK(std::strcmp(phys_guardrail::status_name(Status::InvalidPacket), "InvalidPacket") == 0);
  CHECK(std::strcmp(phys_guardrail::status_name(Status::InvalidArgument), "InvalidArgument") == 0);
}

}  // namespace

int main() {
  test_state_boundaries_and_oracle();
  test_topology_aware_strains();
  test_deterministic_hash();
  test_packet_validation_and_fuzz();
  test_status_names();

  std::printf(
      "phys-guardrail test summary | backend=%s | checks=%zu | failures=%zu | "
      "max_speed_sq_rel_err=%.3e | fuzz_packets=2048\n",
      phys_guardrail::active_backend(), g_checks, g_failures, g_max_speed_rel_err);
  return g_failures == 0 ? 0 : 1;
}
