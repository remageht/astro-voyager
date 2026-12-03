#include "SceneManager.h"
#include "Constellation.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace astro {

void SceneManager::initConstellationOrion() {
  const ConstellationInfo* info = findConstellation("ori");
  if (!info) return;

  std::vector<glm::vec3> vertices;
  vertices.reserve(info->stars.size());
  std::vector<float> mags;
  mags.reserve(info->stars.size());
  for (const auto& s : info->stars) {
    vertices.emplace_back(s.x, s.y, s.z);
    mags.push_back(s.mag);
  }

  std::vector<unsigned int> indices;
  indices.reserve(info->segments.size() * 2);
  for (const auto& seg : info->segments) {
    indices.push_back(seg.first);
    indices.push_back(seg.second);
  }

  m_orionMesh.setGeometry(vertices, indices);
  m_orionStars.setStars(vertices, mags);
}

void SceneManager::initConstellationUma() {
  const ConstellationInfo* info = findConstellation("uma");
  if (!info) return;

  std::vector<glm::vec3> vertices;
  vertices.reserve(info->stars.size());
  std::vector<float> mags;
  mags.reserve(info->stars.size());
  for (const auto& s : info->stars) {
    vertices.emplace_back(s.x, s.y, s.z);
    mags.push_back(s.mag);
  }

  std::vector<unsigned int> indices;
  indices.reserve(info->segments.size() * 2);
  for (const auto& seg : info->segments) {
    indices.push_back(seg.first);
    indices.push_back(seg.second);
  }

  m_umaMesh.setGeometry(vertices, indices);
  m_umaStars.setStars(vertices, mags);
}

void SceneManager::initSStars() {
  // Deterministic LCG swarm (stable run to run): 250 stars, r 0.8-2.5,
  // random orbit planes, Kepler-ish angular speed (inner stars move visibly
  // within seconds), white-blue mags 1.0-2.0 for 2-3 px billboards.
  const int kCount = 250;
  const float kPi = 3.14159265358979323846f;
  uint32_t state = 0x59A11u;
  auto next01 = [&state]() -> float {
    state = state * 1664525u + 1013904223u;
    return static_cast<float>(state >> 8) * (1.0f / 16777216.0f);
  };
  m_sStarParams.clear();
  m_sStarParams.reserve(static_cast<size_t>(kCount));
  for (int i = 0; i < kCount; ++i) {
    float uR = next01();
    float uY = next01();
    float uPhi = next01();
    float uDir = next01();
    float uPhase = next01();
    float uMag = next01();
    float r = 0.8f + 1.7f * uR;
    float y = 1.0f - 2.0f * uY;
    float phi = 2.0f * kPi * uPhi;
    float rr = std::sqrt(std::max(0.0f, 1.0f - y * y));
    glm::vec3 n(rr * std::cos(phi), y, rr * std::sin(phi));
    glm::vec3 ref(0.0f, 1.0f, 0.0f);
    if (std::abs(glm::dot(n, ref)) > 0.99f) {
      ref = glm::vec3(1.0f, 0.0f, 0.0f);
    }
    glm::vec3 uu = glm::normalize(glm::cross(ref, n));
    glm::vec3 vv = glm::cross(n, uu);
    float dir = (uDir < 0.5f) ? -1.0f : 1.0f;
    SStarParam s;
    s.r = r;
    // PH x1.5 spin-up (was 0.8): the swarm reads alive at 1x pace, inner
    // stars lap visibly within seconds. Phase is referenced to the harness
    // epoch (t = 1.0): th(1.0) matches the legacy angles up to float
    // rounding (~1e-7 rad, far subpixel), so reference PNGs are unchanged.
    float omLegacy = dir * 0.8f / std::pow(r, 1.5f);
    s.omega = dir * 1.2f / std::pow(r, 1.5f);
    s.phase = 2.0f * kPi * uPhase + (omLegacy - s.omega) * 1.0f;
    s.u = uu;
    s.v = vv;
    s.mag = 1.0f + 1.0f * uMag;
    m_sStarParams.push_back(s);
  }
}

void SceneManager::genDiskPoints(uint32_t seed, int count, float rMin, float rMax,
                                 float thick, float armPull,
                                 const std::vector<M31BrightStar>& heroes,
                                 std::vector<glm::vec3>& pos,
                                 std::vector<float>& mags) {
  // Shared deterministic disk generator. LCG call order mirrors the legacy
  // initM31Disk body exactly, so m31 output is bit-identical for its
  // constants (seed 0xA531A531, 4500, 6..30, thick 0.53, pull 0.30).
  const float kPi = 3.14159265358979323846f;
  uint32_t state = seed;
  auto next01 = [&state]() -> float {
    state = state * 1664525u + 1013904223u;
    return static_cast<float>(state >> 8) * (1.0f / 16777216.0f);
  };
  pos.reserve(static_cast<size_t>(count) + heroes.size());
  mags.reserve(static_cast<size_t>(count) + heroes.size());
  const float rMin2 = rMin * rMin;
  const float rMax2 = rMax * rMax;
  for (int i = 0; i < count; ++i) {
    float u = next01();
    float v = next01();
    float w1 = next01();
    float w2 = next01();
    float w3 = next01();
    float m = next01();
    // Uniform-area radius in annulus rMin..rMax.
    float r = std::sqrt(rMin2 + (rMax2 - rMin2) * u);
    float th = 2.0f * kPi * v;
    // Pull toward spiral arms (galaxy.frag phase: 2*phi - log(r)*3.5).
    float armPhase = 2.0f * th - std::log(std::max(r, 0.01f)) * 3.5f;
    float pull = (w3 < 0.30f) ? 0.0f : 1.0f;
    th -= pull * armPull * std::sin(armPhase);
    // Thickness: sum of 3 uniforms ~= gaussian around the plane.
    float y = (w1 + w2 + next01() - 1.5f) * thick;
    pos.emplace_back(std::cos(th) * r, y, std::sin(th) * r);
    float mag;
    if (m < 0.05f) {
      mag = 0.0f + next01() * 1.5f;  // leaders
    } else if (m < 0.20f) {
      mag = 1.5f + next01() * 1.0f;
    } else {
      mag = 2.5f + next01() * 2.5f;  // disk background
    }
    mags.push_back(mag);
  }
  for (const auto& b : heroes) {
    pos.push_back(b.pos);
    mags.push_back(b.mag);
  }
}

void SceneManager::initM31Disk() {
  // M31 volumetric disk starfield: ~4500 points in the disk plane (XZ),
  // radius 6..30 (uniform area), thickness ~0.8 in Y, ~70% pulled toward
  // the two logarithmic spiral arms (same phase as galaxy.frag).
  // Deterministic LCG so screenshots stay stable run to run.
  // Plus 4 bright named stars near the nucleus for close-range labels.
  const int kDiskCount = 4500;

  m_m31Bright = {
      {{2.5f, 0.2f, 4.0f}, "AE Andromedae", "Luminous blue variable in M31"},
      {{-2.2f, -0.3f, 3.5f}, "AF Andromedae", "Luminous blue variable in M31"},
      {{0.8f, 0.3f, 5.0f}, "S Andromedae", "SN 1885, Type Ia supernova"},
      {{-0.8f, 0.5f, 6.0f}, "M31N 2008-12a", "Recurrent nova in M31"},
  };

  std::vector<glm::vec3> pos;
  std::vector<float> mags;
  genDiskPoints(0xA531A531u, kDiskCount, 6.0f, 30.0f, 0.53f, 0.30f,
                m_m31Bright, pos, mags);
  m_m31Stars.setStars(pos, mags);
}

// Sun position inside the Milky Way disk (disk units). Single source:
// initGalaxyDisks places the Sol hero here, sunWorldPos reports it.
static const glm::vec3 kMwSunPos(9.0f, 0.2f, 5.5f);

void SceneManager::initGalaxyDisks() {
  // v3.1.0 Deep Field: approach LOD for m51/m104/mw (M31 pattern:
  // volumetric disk points fading in on approach; see galaxy branch).
  // Distinct deterministic seeds; heroes double as fly-to targets.
  {
    m_m51Bright = {
        {{14.0f, 0.4f, 9.0f}, "SN 2011dh", "Type IIb supernova, June 2011"},
        {{-11.0f, -0.5f, 12.0f}, "M51 X-7", "Ultraluminous X-ray source"},
        {{0.6f, 0.1f, 0.4f}, "Whirlpool Nucleus", "Seyfert 2 nucleus"},
    };
    std::vector<glm::vec3> pos;
    std::vector<float> mags;
    genDiskPoints(0x51A551A5u, 4200, 7.0f, 34.0f, 0.55f, 0.30f, m_m51Bright,
                  pos, mags);
    m_m51Stars.setStars(pos, mags);
  }
  {
    m_m104Bright = {
        {{0.4f, 0.1f, 0.3f}, "Sombrero Nucleus", "Black hole, 10^9 solar masses"},
        {{10.0f, 0.5f, -8.0f}, "Dust-lane knot", "Bright star cloud on the dust lane"},
        {{-6.0f, 2.5f, 9.0f}, "Halo globular", "Bright globular cluster in the halo"},
    };
    std::vector<glm::vec3> pos;
    std::vector<float> mags;
    genDiskPoints(0x10410410u, 3800, 6.0f, 26.0f, 0.50f, 0.30f, m_m104Bright,
                  pos, mags);
    m_m104Stars.setStars(pos, mags);
  }
  {
    M31BrightStar sol;
    sol.pos = kMwSunPos;
    sol.name = "Sol";
    sol.fact = "G2V, our star. Fly within 3 units to go home.";
    sol.mag = -1.5f;
    m_mwBright = {
        sol,
        {{-7.0f, 0.3f, -6.0f}, "Cygnus X-1", "Stellar black hole, HMXB"},
        {{0.0f, 0.0f, 0.0f}, "Galactic Center", "Sgr A* lives here"},
    };
    std::vector<glm::vec3> pos;
    std::vector<float> mags;
    genDiskPoints(0xA577A577u, 4000, 5.0f, 22.0f, 0.45f, 0.30f, m_mwBright,
                  pos, mags);
    m_mwStars.setStars(pos, mags);
  }
}

void SceneManager::initCluster() {
  // v3.6.0: M13-like globular cluster — 5200 points in a puffy Plummer
  // sphere (scale 2.2, capped at 8) so the additive pile-up stays a bright
  // but resolvable core. Magnitudes dimmed vs disk stars. Deterministic LCG.
  // Plus 140 bright giants in a warm tone, drawn separately after the core.
  const float kPi = 3.14159265358979323846f;
  uint32_t state = 0xC131C131u;
  auto next01 = [&state]() -> float {
    state = state * 1664525u + 1013904223u;
    return static_cast<float>(state >> 8) * (1.0f / 16777216.0f);
  };
  std::vector<glm::vec3> pos;
  std::vector<float> mags;
  pos.reserve(5200);
  mags.reserve(5200);
  for (int i = 0; i < 5200; ++i) {
    float u = std::max(next01(), 1e-4f);
    float v = next01();
    float w = next01();
    float m = next01();
    float r = 2.2f / std::sqrt(std::pow(u, -2.0f / 3.0f) - 1.0f);
    r = std::min(r, 8.0f);
    float th = 2.0f * kPi * v;
    float ph = std::acos(std::clamp(2.0f * w - 1.0f, -1.0f, 1.0f));
    pos.emplace_back(r * std::sin(ph) * std::cos(th), r * std::cos(ph),
                     r * std::sin(ph) * std::sin(th));
    float mag = 2.0f + 3.0f * m - 0.8f * (1.0f - r / 8.0f);
    mags.push_back(std::max(mag, 0.0f));
  }
  m_clusterStars.setStars(pos, mags);
  // v3.6.0: 140 ярких гигантов ядра в тёплом тоне (размер 0.26, clamp 34px в
  // шейдере через u_MaxPx). OC: они не попадают в другие станции благодаря
  // m_clusterBright.clear() в начале render().
  std::vector<glm::vec3> bpos;
  std::vector<float> bmags;
  bpos.reserve(140);
  bmags.reserve(140);
  uint32_t stateB = 0xB884B884u;
  auto nextB = [&stateB]() -> float {
    stateB = stateB * 1664525u + 1013904223u;
    return static_cast<float>(stateB >> 8) * (1.0f / 16777216.0f);
  };
  for (int i = 0; i < 140; ++i) {
    float u = std::max(nextB(), 1e-4f);
    float v = nextB();
    float w = nextB();
    float r = 2.2f / std::sqrt(std::pow(u, -2.0f / 3.0f) - 1.0f);
    r = std::min(r, 8.0f);
    float th = 2.0f * kPi * v;
    float ph = std::acos(std::clamp(2.0f * w - 1.0f, -1.0f, 1.0f));
    bpos.emplace_back(r * std::sin(ph) * std::cos(th), r * std::cos(ph),
                      r * std::sin(ph) * std::sin(th));
    float mag = 0.4f + 1.4f * nextB() - 0.8f * (1.0f - r / 8.0f);
    bmags.push_back(std::max(mag, 0.0f));
  }
  // Hercules Prime — ярчайшая звезда ядра кластера в центре (origin);
  // рисуется билбордом (как остальные гиганты), а не сферой-планетой,
  // чтобы не раздуваться в «боке»-пузырь при подлёте.
  bpos.emplace_back(0.0f, 0.0f, 0.0f);
  bmags.push_back(-0.5f);
  m_clusterBright.setStars(bpos, bmags);
}

bool SceneManager::sunWorldPos(glm::vec3& out) const {
  if (!m_currentStation || m_currentStation->id != "mw") return false;
  out = kMwSunPos;
  return true;
}

}  // namespace astro
