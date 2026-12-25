// test_solar.cpp (#336, TDD): SolarSystem table + Kepler invariants —
// unique ids, existing parents, deterministic bodies(), circular-orbit
// distances preserved over time, finiteness sweep, orbitCircle geometry.
#include "SolarSystem.h"

#include <cmath>
#include <iostream>
#include <set>

using namespace astro;

namespace {
bool check(bool ok, const char* what) {
  if (!ok) std::cerr << "FAILED: " << what << '\n';
  return ok;
}
const PlanetDef* findDef(const SolarSystem& ss, const std::string& id) {
  for (const auto& d : ss.defs())
    if (d.id == id) return &d;
  return nullptr;
}
bool nearF(float a, float b, float eps) { return std::abs(a - b) <= eps; }
}  // namespace

int main() {
  std::cout << "[test_solar] SolarSystem invariant tests (#336)...\n";
  bool ok = true;
  SolarSystem ss;

  // Test 1: table integrity — unique ids, one sun, parents exist.
  {
    ok &= check(!ss.defs().empty(), "defs non-empty");
    std::set<std::string> ids;
    int suns = 0;
    for (const auto& d : ss.defs()) {
      ok &= check(ids.insert(d.id).second, "ids unique");
      if (d.type == 0) ++suns;
      ok &= check(d.radius > 0.0f, "positive radius");
      if (!d.parentId.empty())
        ok &= check(findDef(ss, d.parentId) != nullptr, "parent exists");
    }
    ok &= check(suns == 1, "exactly one sun (type 0)");
    std::cout << "PASS: Test 1 table integrity\n";
  }

  // Test 2: determinism — same time, identical bodies (bitwise positions).
  {
    ss.update(1234.5f);
    auto a = ss.bodies();
    auto b = ss.bodies();
    ok &= check(a.size() == ss.defs().size(), "bodies cover all defs");
    bool same = a.size() == b.size();
    for (size_t i = 0; same && i < a.size(); ++i)
      same &= a[i].pos.x == b[i].pos.x && a[i].pos.y == b[i].pos.y &&
              a[i].pos.z == b[i].pos.z && a[i].def == b[i].def;
    ok &= check(same, "bodies() deterministic at fixed time");
    std::cout << "PASS: Test 2 determinism\n";
  }

  // Test 3: circular orbits keep |pos - parent| == orbitRadius over time.
  {
    bool circOk = true;
    for (float t : {0.0f, 100.0f, 5000.0f, 200000.0f}) {
      ss.update(t);
      auto bodies = ss.bodies();
      auto posOf = [&](const std::string& id) -> Vec3 {
        for (const auto& bs : bodies)
          if (bs.def && bs.def->id == id) return bs.pos;
        return Vec3{1e30f, 1e30f, 1e30f};
      };
      for (const auto& d : ss.defs()) {
        if (d.ecc != 0.0f || d.orbitRadius <= 0.0f) continue;
        const Vec3 parent = d.parentId.empty() ? Vec3{} : posOf(d.parentId);
        const Vec3 p = posOf(d.id);
        const float dist = std::sqrt((p.x - parent.x) * (p.x - parent.x) +
                                     (p.y - parent.y) * (p.y - parent.y) +
                                     (p.z - parent.z) * (p.z - parent.z));
        if (!nearF(dist, d.orbitRadius, 1e-3f * d.orbitRadius + 1e-4f)) {
          circOk = false;
          std::cerr << "  orbit drift: " << d.id << " t=" << t << " dist=" << dist
                    << " want " << d.orbitRadius << '\n';
        }
      }
    }
    ok &= check(circOk, "circular orbit radii preserved");
    std::cout << "PASS: Test 3 circular orbit radii\n";
  }

  // Test 4: finiteness sweep — no NaN/Inf positions over a long time range.
  {
    bool finite = true;
    for (float t = 0.0f; t <= 100000.0f; t += 733.0f) {
      ss.update(t);
      for (const auto& bs : ss.bodies())
        finite &= std::isfinite(bs.pos.x) && std::isfinite(bs.pos.y) &&
                  std::isfinite(bs.pos.z);
    }
    ok &= check(finite, "positions finite over sweep");
    std::cout << "PASS: Test 4 finiteness sweep\n";
  }

  // Test 5: orbitCircle geometry — segment count and radius, degenerate args.
  {
    auto pts = ss.orbitCircle(2.5f, 64);
    ok &= check(pts.size() == 64, "orbitCircle segment count");
    bool onCircle = true;
    for (const auto& p : pts) {
      const float r = std::sqrt(p.x * p.x + p.z * p.z);
      onCircle &= nearF(r, 2.5f, 1e-4f) && nearF(p.y, 0.0f, 1e-6f);
    }
    ok &= check(onCircle, "orbitCircle points on circle in XZ plane");
    ok &= check(ss.orbitCircle(1.0f, 0).empty(), "zero segments -> empty");
    ok &= check(ss.orbitCircle(-1.0f, 8).empty(), "negative radius -> empty");
    std::cout << "PASS: Test 5 orbitCircle geometry\n";
  }

  // Test 6: ring definitions sane where present.
  {
    bool ringsOk = true;
    for (const auto& d : ss.defs())
      if (d.hasRing)
        ringsOk &= d.ringInner > d.radius && d.ringOuter > d.ringInner;
    ok &= check(ringsOk, "ring inner/outer sane");
    std::cout << "PASS: Test 6 ring sanity\n";
  }

  if (!ok) {
    std::cerr << "[test_solar] SOME TESTS FAILED\n";
    return 1;
  }
  std::cout << "[test_solar] ALL 6 TESTS PASSED!\n";
  return 0;
}
