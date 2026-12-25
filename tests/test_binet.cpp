// test_binet.cpp (#336, TDD): invariants of the CPU Binet photon-orbit
// integrator — the analytic capture boundary, capture/escape classification,
// periapsis bounds, and conservation of the first integral
// (du/dphi)^2 + u^2 (1 - 2M u) = 1/b^2 along the integrated trajectory.
#include "Binet.h"

#include <algorithm>
#include <cmath>
#include <iostream>

using namespace astro;

namespace {
bool check(bool ok, const char* what) {
  if (!ok) std::cerr << "FAILED: " << what << '\n';
  return ok;
}
}  // namespace

int main() {
  std::cout << "[test_binet] Binet photon-orbit invariant tests (#336)...\n";
  bool ok = true;
  const double rs = 2.0;                       // M = 1 canonical scale
  const double bCrit = 1.5 * std::sqrt(3.0) * rs;

  // Test 1: analytic capture boundary at bCrit = 3*sqrt(3)/2 * Rs, both sides.
  {
    ok &= check(binetIsCaptured(bCrit * 0.999, rs), "b just below bCrit captured");
    ok &= check(!binetIsCaptured(bCrit * 1.001, rs), "b just above bCrit escapes");
    ok &= check(binetIsCaptured(1.5 * std::sqrt(3.0) * 4.0 * 0.99, 4.0),
                "bCrit scales with Rs");
    std::cout << "PASS: Test 1 analytic capture boundary\n";
  }

  // Test 2: head-on-ish ray (b=1) integrates into the horizon.
  {
    auto r = binetPhotonOrbit(1.0, rs, 10.0 * rs, 0.001, 30.0, 30.0 * rs);
    ok &= check(r.captured && !r.escaped, "b=1 captured, not escaped");
    ok &= check(!r.points.empty(), "captured orbit has points");
    ok &= check(r.points.back().r <= rs * 1.01, "capture ends at horizon");
    bool finite = true, mono = true;
    for (size_t i = 0; i < r.points.size(); ++i) {
      const auto& p = r.points[i];
      finite &= std::isfinite(p.r) && std::isfinite(p.u) && std::isfinite(p.phi);
      if (i > 0) mono &= p.phi > r.points[i - 1].phi;
    }
    ok &= check(finite, "captured orbit stays finite");
    ok &= check(mono, "phi strictly increases");
    std::cout << "PASS: Test 2 capture integration\n";
  }

  // Test 3: wide ray (b=5*Rs) escapes with periapsis outside the photon sphere.
  {
    auto r = binetPhotonOrbit(5.0 * rs, rs, 10.0 * rs, 0.001, 30.0, 30.0 * rs);
    ok &= check(r.escaped && !r.captured, "b=5Rs escapes");
    ok &= check(r.phiTurn > 0.0, "turning point recorded");
    ok &= check(r.rMin > 1.5 * rs, "periapsis outside photon sphere");
    ok &= check(r.rMin < 10.0 * rs, "periapsis inside launch radius");
    std::cout << "PASS: Test 3 escape + periapsis bounds\n";
  }

  // Test 4: first integral conserved along the whole escaped trajectory.
  {
    const double b = 5.0 * rs;
    const double M = 0.5 * rs;
    const double invB2 = 1.0 / (b * b);
    auto r = binetPhotonOrbit(b, rs, 10.0 * rs, 0.001, 30.0, 30.0 * rs);
    double worst = 0.0;
    for (const auto& p : r.points) {
      const double e = p.du_dphi * p.du_dphi + p.u * p.u * (1.0 - 2.0 * M * p.u);
      worst = std::max(worst, std::abs(e - invB2) / invB2);
    }
    ok &= check(worst < 1e-3, "energy invariant conserved to 0.1%");
    std::cout << "PASS: Test 4 first-integral conservation (worst rel err "
              << worst << ")\n";
  }

  // Test 5: near-critical rays wind longer than far-from-critical ones.
  {
    auto near = binetPhotonOrbit(bCrit * 1.02, rs, 10.0 * rs, 0.001, 60.0, 30.0 * rs);
    auto far = binetPhotonOrbit(bCrit * 2.0, rs, 10.0 * rs, 0.001, 60.0, 30.0 * rs);
    ok &= check(near.points.size() > far.points.size(),
                "near-critical ray winds longer");
    std::cout << "PASS: Test 5 near-critical winding\n";
  }

  // Test 6: degenerate inputs are guarded (captured, empty).
  {
    auto a = binetPhotonOrbit(1.0, rs, rs /* r0 <= rs */, 0.001, 30.0, 30.0);
    ok &= check(a.captured && a.points.empty(), "r0<=Rs guard");
    auto b = binetPhotonOrbit(0.0, rs, 10.0 * rs, 0.001, 30.0, 30.0);
    ok &= check(b.captured && b.points.empty(), "b<=0 guard");
    auto c = binetPhotonOrbit(1.0, 0.0, 10.0, 0.001, 30.0, 30.0);
    ok &= check(c.captured && c.points.empty(), "Rs<=0 guard");
    std::cout << "PASS: Test 6 degenerate-input guards\n";
  }

  if (!ok) {
    std::cerr << "[test_binet] SOME TESTS FAILED\n";
    return 1;
  }
  std::cout << "[test_binet] ALL 6 TESTS PASSED!\n";
  return 0;
}
