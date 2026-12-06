#include "SceneManager.h"
#include "Constellation.h"
#include "Types.h"  // ship::kShipStyleCount - единый список корпусов (#195)

#include "GLCompat.h"
#include "LaunchDiagnostics.h"
#include "ObjModel.h"
#include <stb_image.h>
#include <filesystem>

#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <cmath>
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#include <algorithm>
#include <charconv>
#include <string>

namespace astro {

// === WarpDrive === (агент W: состояние варп-оверлея).
// AppGL пишет сюда u_WarpK/u_Flash каждый кадр (дефолт 0 — харнесс
// чистый), render() в общем хвосте ставит uniform и рисует warp.frag.
// Отдельный namespace + function-local shader: SceneManager.h не тронут,
// ветки станций не тронуты.
// === WarpJump === (агент J: +u_Burst и корабль-силуэт). Дефолты: burst 0,
// корабль скрыт — хвост скипается целиком, ни одного GL-вызова.
namespace warpdrive {
namespace {
float g_warpK = 0.0f;
float g_warpFlash = 0.0f;
float g_burst = 0.0f;
bool g_shipVisible = false;
float g_shipPos[3] = {0.0f, 0.0f, 0.0f};
float g_shipYaw = 0.0f;
float g_shipThruster = 0.7f;  // v3.3.0: тяга 0..1 (шлейф/движок от скорости)
// v4.1: визуальный коэффициент обычного форсажа (0..1). Топливо живёт в
// ShipState (m_ship.fuel), здесь только множитель для двигателя/эффектов,
// чтобы не дублировать расход и не тратить его дважды.
float g_fuelAccel = 0.0f;
int g_shipStyle = 0;  // 0 Dart, 1 Ring Ship (IXS), 2 Shuttle, 3 Model (OBJ)
float g_shipHull = 1.0f;  // v4.0.0: 1 = новый корпус, 0 = полностью побитый
static ShipCustomization g_shipCustomization;
static bool g_dockSitesVisible = true;
// AV_WARP_DEMO=1: dev-режим для визуальной отладки варп-туннеля и кокона
// (корабль в (0,0,0), warpK=1). Без переменной поведение байт-в-байт, а
// ней можно прогнать --screenshot-all в зеркале для ручного тюнинга шейда.
bool warpDemo() {
  static const bool v = []() {
#if defined(_MSC_VER)
    char* buf = nullptr;
    size_t len = 0;
    const bool ok = (_dupenv_s(&buf, &len, "AV_WARP_DEMO") == 0 && buf != nullptr);
    if (buf) std::free(buf);
    return ok;
#else
    return std::getenv("AV_WARP_DEMO") != nullptr;
#endif
  }();
  return v;
}
}  // namespace
void setState(float k, float flash) {
  g_warpK = k;
  g_warpFlash = flash;
}
float warpK() {
  return warpDemo() ? 1.0f : g_warpK;
}
float warpFlash() { return g_warpFlash; }
void setBurst(float b) { g_burst = b; }
float burst() { return g_burst; }
void setShip(bool v, float x, float y, float z, float yaw) {
  g_shipVisible = v;
  g_shipPos[0] = x;
  g_shipPos[1] = y;
  g_shipPos[2] = z;
  g_shipYaw = yaw;
}
bool shipVisible() {
  if (warpDemo()) {
    g_shipVisible = true;
    return true;
  }
  return g_shipVisible;
}
float shipX() { return g_shipPos[0]; }
float shipY() { return g_shipPos[1]; }
float shipZ() { return g_shipPos[2]; }
float shipYaw() { return g_shipYaw; }
void setShipStyle(int s) { g_shipStyle = (s < 0 || s >= ship::kShipStyleCount) ? 0 : s; }
void setShipCustomization(const ShipCustomization& c) { g_shipCustomization = c; }
const ShipCustomization& shipCustomization() { return g_shipCustomization; }
void setDockSitesVisible(bool v) { g_dockSitesVisible = v; }
bool dockSitesVisible() { return g_dockSitesVisible; }
// v3.6.0 (пасс D): астероидное поле в Travel. Дефолт 0: харнесс не видит
// катсцену и ни одного GL-вызова не получает — PNG остаются байт-в-байт.
float g_astK = 0.0f;
float g_astLane = 0.0f;
void setAsteroids(float k, float lane) {
  g_astK = (k < 0.0f) ? 0.0f : ((k > 1.0f) ? 1.0f : k);
  g_astLane = (lane < -1.0f) ? -1.0f : ((lane > 1.0f) ? 1.0f : lane);
}
float astK() { return g_astK; }
float astLane() { return g_astLane; }
int shipStyle() { return g_shipStyle; }
void setThruster(float k) {
  if (k < 0.0f) k = 0.0f;
  if (k > 1.0f) k = 1.0f;
  g_shipThruster = k;
}
float thruster() { return g_shipThruster; }
void setFuelAccel(float k) {
  if (k < 0.0f) k = 0.0f;
  if (k > 1.0f) k = 1.0f;
  g_fuelAccel = k;
}
float fuelAccel() { return g_fuelAccel; }
void setShipHull(float integrity) {
  if (integrity < 0.0f) integrity = 0.0f;
  if (integrity > 1.0f) integrity = 1.0f;
  g_shipHull = integrity;
}
float shipHull() { return g_shipHull; }
bool g_warpTravelActive = false;
void setWarpTravelActive(bool active) { g_warpTravelActive = active; }
bool warpTravelActive() { return g_warpTravelActive; }
bool g_warpTransitTestActive = false;
void setWarpTransitTestActive(bool active) { g_warpTransitTestActive = active; }
bool warpTransitTestActive() { return g_warpTransitTestActive; }

// v4.6.3: Docking 3D corridor, IDA latching and RCS visualization (Issue #65)
static bool g_dockVisualActive = false;
static bool g_dockIsDocked = false;
static int g_dockAnimPhase = 0;
static float g_dockShipDist = 999.0f;
static float g_dockProjDist = 999.0f;
static float g_rcsTimer = 0.0f;
static int g_rcsMask = 0;
static std::string g_activeDockId = "";

void setDockingVisuals(bool active, bool isDocked, int animPhase,
                       float shipDist, float projDist,
                       float rcsTimer, int rcsMask,
                       const std::string& activeDockId) {
  g_dockVisualActive = active;
  g_dockIsDocked = isDocked;
  g_dockAnimPhase = animPhase;
  g_dockShipDist = shipDist;
  g_dockProjDist = projDist;
  g_rcsTimer = rcsTimer;
  g_rcsMask = rcsMask;
  g_activeDockId = activeDockId;
}
bool dockingVisualActive() { return g_dockVisualActive; }
bool isDockedVisual() { return g_dockIsDocked; }
int dockAnimPhaseVisual() { return g_dockAnimPhase; }
float dockShipDistVisual() { return g_dockShipDist; }
float dockProjDistVisual() { return g_dockProjDist; }
float rcsVisualTimer() { return g_rcsTimer; }
int rcsVisualMask() { return g_rcsMask; }
const std::string& activeDockIdVisual() { return g_activeDockId; }

// v5.1.0: External atmospheric entry plasma & 3D surface recon drone visuals
struct ReconDroneVisual {
  bool active = false;
  std::string bodyId;
  float posXKm = 0.0f;
  float posZKm = 0.0f;
  float altitudeM = 0.0f;
  float headingDeg = 0.0f;
  std::vector<float> anomXZ;
  std::vector<bool> anomScanned;
};
static float g_entryPlasma = 0.0f;
static ReconDroneVisual g_reconVisual;
static std::vector<SpaceEventVisual> g_spaceEventVisuals;

void setEntryPlasma(float k) {
  g_entryPlasma = (k < 0.0f) ? 0.0f : ((k > 1.5f) ? 1.5f : k);
}
float entryPlasma() { return g_entryPlasma; }
void setReconDroneVisual(bool active, const std::string& bodyId,
                         float posXKm, float posZKm, float altitudeM, float headingDeg,
                         const std::vector<float>& anomXZ, const std::vector<bool>& anomScanned) {
  g_reconVisual.active = active;
  g_reconVisual.bodyId = bodyId;
  g_reconVisual.posXKm = posXKm;
  g_reconVisual.posZKm = posZKm;
  g_reconVisual.altitudeM = altitudeM;
  g_reconVisual.headingDeg = headingDeg;
  g_reconVisual.anomXZ = anomXZ;
  g_reconVisual.anomScanned = anomScanned;
}
void setSpaceEventVisuals(const std::vector<SpaceEventVisual>& events) {
  g_spaceEventVisuals = events;
}
}  // namespace warpdrive

SceneManager::SceneManager() {
  m_screenQuad = std::make_unique<ScreenQuad>();
  m_bhShader = std::make_unique<Shader>("shaders/quad.vert", "shaders/bh.frag");
  m_quasarShader = std::make_unique<Shader>("shaders/quad.vert", "shaders/quasar.frag");
  m_linesShader = std::make_unique<Shader>("shaders/lines.vert", "shaders/lines.frag");
  m_trailShader = std::make_unique<Shader>("shaders/trail.vert", "shaders/trail.frag");
  m_starShader = std::make_unique<Shader>("shaders/star.vert", "shaders/star.frag");
  m_m31StarShader = std::make_unique<Shader>("shaders/m31star.vert", "shaders/m31star.frag");
  m_galaxyShader = std::make_unique<Shader>("shaders/quad.vert", "shaders/galaxy.frag");
  m_nebulaShader = std::make_unique<Shader>("shaders/quad.vert", "shaders/nebula.frag");
  m_pillarsShader = std::make_unique<Shader>("shaders/quad.vert", "shaders/pillars.frag");
  m_pulsarShader = std::make_unique<Shader>("shaders/quad.vert", "shaders/pulsar.frag");
  m_kilonovaShader = std::make_unique<Shader>("shaders/quad.vert", "shaders/kilonova.frag");
  m_supernovaShader = std::make_unique<Shader>("shaders/quad.vert", "shaders/supernova.frag");
  m_tdeShader = std::make_unique<Shader>("shaders/quad.vert", "shaders/tde.frag");
  m_planetShader = std::make_unique<Shader>("shaders/planet.vert", "shaders/planet.frag");
  m_cometShader = std::make_unique<Shader>("shaders/planet.vert", "shaders/comet.frag");
  m_ringShader = std::make_unique<Shader>("shaders/ring.vert", "shaders/ring.frag");
  m_skyShader = std::make_unique<Shader>("shaders/quad.vert", "shaders/sky.frag");
  m_skyboxDeep = std::make_unique<Cubemap>();
  m_skyboxLocal = std::make_unique<Cubemap>();
  // Mip-цепочка только у видимого скайбокса (IBL корабля); deep-кубемап
  // (линзирование в bh.frag) остаётся без мипов — эталоны не меняются.
  m_skyboxLocal->setMipmaps(true);
  m_skyboxLocal->regenerate(0.9985f, 0.40f, 1234u);

  initConstellationOrion();
  initConstellationUma();
    initM31Disk();
    initGalaxyDisks();
    initCluster();

  {
    const int kBgCount = 1500;
    const float kBgRadius = 800.0f;
    const float kPi = 3.14159265358979323846f;
    uint32_t state = 0x0B65EA11u;
    auto next01 = [&state]() -> float {
      state = state * 1664525u + 1013904223u;
      return static_cast<float>(state >> 8) * (1.0f / 16777216.0f);
    };
    std::vector<glm::vec3> bgPos;
    std::vector<float> bgMags;
    bgPos.reserve(static_cast<size_t>(kBgCount));
    bgMags.reserve(static_cast<size_t>(kBgCount));
    for (int i = 0; i < kBgCount; ++i) {
      float u = next01();
      float v = next01();
      float w = next01();
      float y = 1.0f - 2.0f * u;
      float phi = 2.0f * kPi * v;
      float rr = std::sqrt(std::max(0.0f, 1.0f - y * y));
      glm::vec3 dir(rr * std::cos(phi), y, rr * std::sin(phi));
      bgPos.push_back(dir * kBgRadius);
      bgMags.push_back(3.5f + 2.0f * w);
    }
    m_bgStars.setStars(bgPos, bgMags);
  }

  m_sphere.setSphere(48, 96);
  m_sphereHiRes.setSphere(128, 256);
  m_saturnRing.setRing(1.7f, 2.7f, 128);
  // v3.2.0: denser, dimmer belt reads as a dust band instead of speckles.
  m_belt.setBelt(5200, 19.5f, 22.5f);

  {
    std::vector<glm::vec3> orbitVerts;
    std::vector<unsigned int> orbitIdx;
    const std::vector<PlanetDef>& defs = m_sol.defs();
    for (const auto& d : defs) {
      if (d.orbitRadius <= 0.0f) continue;
      if (!d.parentId.empty()) continue;
      std::vector<Vec3> pts = m_sol.orbitCircle(d.orbitRadius, 128);
      if (pts.empty()) continue;
      unsigned int base = static_cast<unsigned int>(orbitVerts.size());
      for (const auto& p : pts) {
        orbitVerts.emplace_back(static_cast<float>(p.x),
                                static_cast<float>(p.y),
                                static_cast<float>(p.z));
      }
      unsigned int n = static_cast<unsigned int>(pts.size());
      for (unsigned int i = 0; i < n; ++i) {
        orbitIdx.push_back(base + i);
        orbitIdx.push_back(base + ((i + 1) % n));
      }
    }
    m_orbits.setGeometry(orbitVerts, orbitIdx);
  }

  m_currentStation = findStation("sgra");
  if (!m_currentStation && !builtinCatalog().empty()) {
    m_currentStation = &builtinCatalog()[0];
  }

  applyPreset(PerfPreset::Med);
}

SceneManager::~SceneManager() {
  if (m_earthMapTex != 0) glDeleteTextures(1, &m_earthMapTex);
}

void SceneManager::bindEarthMap() {
  if (!m_earthMapTried) {
    m_earthMapTried = true;
    int width = 0, height = 0;
    const std::string resolved = resolveAssetPath("res/textures/earth_daymap.jpg");
    unsigned char* pixels = stbi_load(resolved.c_str(), &width, &height, nullptr, 4);
    if (pixels && width == 2 * height && width >= 2048 && width <= 8192) {
      for (size_t i = 0; i < static_cast<size_t>(width) * height; ++i) {
        unsigned char* p = pixels + i * 4;
        const bool ocean = p[2] > p[0] * 1.15f && p[2] > p[1] * 1.08f;
        p[3] = ocean ? 0 : 255;
      }
      glGenTextures(1, &m_earthMapTex);
      glBindTexture(GL_TEXTURE_2D, m_earthMapTex);
      glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, width, height, 0,
                   GL_RGBA, GL_UNSIGNED_BYTE, pixels);
      glGenerateMipmap(GL_TEXTURE_2D);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else {
      std::cerr << "Earth map missing or invalid: res/textures/earth_daymap.jpg\n";
    }
    stbi_image_free(pixels);
  }
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, m_earthMapTex);
  if (m_planetShader) {
    m_planetShader->bind();
    m_planetShader->setUniform1i("u_EarthMap", 0);
    m_planetShader->setUniform1i("u_HasEarthMap", m_earthMapTex != 0 ? 1 : 0);
  }
}

// captureEarthCheck extracted to src/SceneRenderIntro.cpp

static const char* customIdPrefix(const CustomBody& b) {
  if (b.type == 0 || b.detail == 1) return "star";
  if (b.detail >= 7) return "gas";
  if (b.detail == 5) return "moon";
  if (b.detail == 2) return "planet";
  return "rock";
}

static const char* customNamePrefix(const CustomBody& b) {
  if (b.type == 0 || b.detail == 1) return "Star";
  if (b.detail >= 7) return "Gas giant";
  if (b.detail == 5) return "Moon";
  if (b.detail == 2) return "Planet";
  return "Rock";
}

void SceneManager::spawnRockAt(const Vec3& p, const Vec3& v) {
  CustomBody b;
  b.radius = 0.3f;
  b.color = Vec3(0.62, 0.58, 0.52);
  b.colorB = Vec3(0.62 * 0.6, 0.58 * 0.6, 0.52 * 0.6);
  b.type = 2;
  b.detail = 0;
  b.seed = 0.0f;  // auto: sequence number (legacy rock behaviour)
  spawnCustom(b, p, v);
}

void SceneManager::spawnCustom(const CustomBody& templ, const Vec3& p, const Vec3& v) {
  ++m_customSeq;
  CustomBody b = templ;
  b.id = std::string(customIdPrefix(b)) + "-" + std::to_string(m_customSeq);
  b.name = std::string(customNamePrefix(b)) + " " + std::to_string(m_customSeq);
  b.pos = p;
  b.vel = v;
  if (b.seed == 0.0f) b.seed = static_cast<float>(m_customSeq);
  m_custom.push_back(b);
}

CustomBody* SceneManager::findCustom(const std::string& id) {
  for (auto& b : m_custom) {
    if (b.id == id) return &b;
  }
  return nullptr;
}

void SceneManager::deleteSelected() {
  if (m_selectedId.empty()) return;
  for (size_t i = 0; i < m_custom.size(); ++i) {
    if (m_custom[i].id == m_selectedId) {
      m_custom.erase(m_custom.begin() + static_cast<std::ptrdiff_t>(i));
      break;
    }
  }
  m_selectedId.clear();
}

void SceneManager::clearCustom() {
  m_custom.clear();
  m_selectedId.clear();
}

void SceneManager::addLoadedCustom(const CustomBody& b) {
  m_custom.push_back(b);
  const size_t dash = b.id.rfind('-');
  if (dash != std::string::npos && dash + 1 < b.id.size()) {
    int n = 0;
    const char* first = b.id.data() + dash + 1;
    const char* last = b.id.data() + b.id.size();
    const auto res = std::from_chars(first, last, n);
    if (res.ec == std::errc() && n > m_customSeq) {
      m_customSeq = n;
    }
  }
}

void SceneManager::updateCustom(float dt) {
  if (dt != 0.0f) {
    for (auto& b : m_custom) {
      b.pos.x += b.vel.x * dt;
      b.pos.y += b.vel.y * dt;
      b.pos.z += b.vel.z * dt;
    }
  }
  if (!m_collisions) return;
  // Pairwise merge in index order (deterministic): bigger absorbs smaller,
  // volume adds up (radius = cbrt(ra^3 + rb^3)), survivor keeps the bigger
  // body's color/name/id/seed/vel at the earlier index.
  for (size_t i = 0; i < m_custom.size(); ++i) {
    for (size_t j = i + 1; j < m_custom.size();) {
      double dx = m_custom[i].pos.x - m_custom[j].pos.x;
      double dy = m_custom[i].pos.y - m_custom[j].pos.y;
      double dz = m_custom[i].pos.z - m_custom[j].pos.z;
      double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
      double touch = static_cast<double>(m_custom[i].radius) +
                     static_cast<double>(m_custom[j].radius);
      if (dist >= touch) {
        ++j;
        continue;
      }
      size_t big = (m_custom[i].radius >= m_custom[j].radius) ? i : j;
      double ra = static_cast<double>(m_custom[i].radius);
      double rb = static_cast<double>(m_custom[j].radius);
      float merged = static_cast<float>(std::cbrt(ra * ra * ra + rb * rb * rb));
      std::string survivorId = m_custom[big].id;
      std::string erasedId = m_custom[j].id;
      CustomBody survivor = m_custom[big];
      survivor.radius = merged;
      m_custom[i] = survivor;
      m_custom.erase(m_custom.begin() + static_cast<std::ptrdiff_t>(j));
      if (m_selectedId == erasedId) m_selectedId = survivorId;
      // Do not advance j: a new body shifted into slot j, retest it.
    }
  }
  // Absorption by sun/planets: custom inside bodyRadius + customR is erased.
  for (size_t i = m_custom.size(); i-- > 0;) {
    bool absorbed = false;
    for (const auto& body : m_lastBodies) {
      if (!body.def) continue;
      double dx = m_custom[i].pos.x - body.pos.x;
      double dy = m_custom[i].pos.y - body.pos.y;
      double dz = m_custom[i].pos.z - body.pos.z;
      double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
      double touch = static_cast<double>(body.def->radius) +
                     static_cast<double>(m_custom[i].radius);
      if (dist < touch) {
        absorbed = true;
        break;
      }
    }
    if (absorbed) {
      if (m_custom[i].id == m_selectedId) m_selectedId.clear();
      m_custom.erase(m_custom.begin() + static_cast<std::ptrdiff_t>(i));
    }
  }
}

void SceneManager::applyPreset(PerfPreset preset) {
  if (preset == PerfPreset::Custom) {
    m_preset = PerfPreset::Custom;
    return;
  }
  m_preset = preset;
  RenderSettings p = getPresetSettings(preset);
  m_settings.rs = p.rs;
  m_settings.shellRadius = p.shellRadius;
  m_settings.stepSize = p.stepSize;
  m_settings.maxSteps = p.maxSteps;
  m_settings.fovDegrees = p.fovDegrees;
}

// Constellation, S-star, galaxy disk & cluster initialization extracted to src/SceneInit.cpp

bool SceneManager::hasColony(const std::string& id) const {
  if (std::find(m_colonies.begin(), m_colonies.end(), id) != m_colonies.end()) return true;
  return colonyStage(m_colonyStages, id) > 0;
}

const std::vector<SceneManager::M31BrightStar>& SceneManager::galaxyBrightStars() const {
  if (m_currentStation) {
    const std::string& id = m_currentStation->id;
    if (id == "m31") return m_m31Bright;
    if (id == "m51") return m_m51Bright;
    if (id == "m104") return m_m104Bright;
    if (id == "mw") return m_mwBright;
  }
  static const std::vector<M31BrightStar> kEmpty;
  return kEmpty;
}


float SceneManager::tickSimTime(float time) {
  float dt = (m_lastTime < 0.0f) ? 0.0f : (time - m_lastTime);
  m_lastTime = time;
  if (dt < 0.0f) dt = 0.0f;
  if (dt > 0.5f) dt = 0.5f;
  if (!m_paused) m_simTime += dt * m_timeScale;
  return dt;
}

void SceneManager::teleportTo(const std::string& stationId, Camera& camera) {
  const Station* st = findStation(stationId);
  if (!st) {
    std::cerr << "SceneManager::teleportTo: station not found: " << stationId << std::endl;
    return;
  }

  m_currentStation = st;
  camera.position = Vec3(0.0, 0.0, st->spawnDistanceRs);
  camera.yaw = 0.0;
  camera.pitch = 0.0;

  // PH: never spawn inside the station collision shell (BH capture radius
  // rs*1.05, quasar core-touch radius). No-op for all current spawns
  // (sgra 10 > 1.05, m87 14 > 1.575, qso 25 > 2.0), harness frames kept.
  if (st->collisionRadius > 0.0) {
    double d = std::sqrt(camera.position.x * camera.position.x +
                         camera.position.y * camera.position.y +
                         camera.position.z * camera.position.z);
    if (d < st->collisionRadius && d > 1e-9) {
      double k = st->collisionRadius / d;
      camera.position = Vec3(camera.position.x * k, camera.position.y * k,
                             camera.position.z * k);
    }
  }

  if (st->type == StationType::BlackHole) {
    m_settings.rs = static_cast<float>(st->params.rs);
    if (m_preset != PerfPreset::Custom) {
      applyPreset(m_preset);
    }
    if (m_settings.autoKerrSpin) {
      m_settings.kerrSpin = static_cast<float>(std::clamp(st->params.kerrSpin, 0.0, 0.998));
    }
    // v3.9.1: OJ 287 / hyperdisk need a bigger march shell and budget
    // than any preset gives (companion orbit 4.8 Rs needs deflection
    // room; hyperdisk rOut 26 Rs needs shell >= spawn 45+13).
    if (st->id == "oj287" || st->id == "hyperdisk") {
      m_settings.shellRadius = static_cast<float>(st->params.shellRadius);
      m_settings.maxSteps = st->params.maxSteps;
      m_settings.stepSize = static_cast<float>(st->params.step);
    }
    camera.clampNearHorizon(m_settings.rs);
  }

  if (st->type == StationType::SolarSystem) {
    camera.position = Vec3(0.0, 20.0, 68.0);
    camera.yaw = 0.0;
    camera.pitch = -0.28;
  }
}

void SceneManager::updateDockSites() {
  m_dockSites.clear();
  if (!m_currentStation) return;
  if (m_currentStation->type == StationType::SolarSystem) {
    m_sol.update(m_simTime);
    m_lastBodies = m_sol.bodies();
  }
  if (m_currentStation->id == "sol") {
    Vec3 earthPos(0.0, 0.0, 10.0);
    Vec3 marsPos(0.0, 0.0, 17.0);
    Vec3 moonPos(0.0, 0.0, 11.3);
    Vec3 voyagerPos(0.0, 0.0, 55.0);
    for (const auto& b : m_lastBodies) {
      if (!b.def) continue;
      if (b.def->id == "earth") earthPos = b.pos;
      else if (b.def->id == "mars") marsPos = b.pos;
      else if (b.def->id == "moon") moonPos = b.pos;
      else if (b.def->id == "voyager1") voyagerPos = b.pos;
    }
    m_dockSites.push_back(DockSite{"dock-sol", "Gateway Orbital Shipyard", "sol", Vec3(earthPos.x + 0.35, earthPos.y + 0.25, earthPos.z + 0.65), 4.5f});
    m_dockSites.push_back(DockSite{"dock-dragon", "SpaceX Crew Dragon (Endeavour)", "sol", Vec3(earthPos.x + 0.85, earthPos.y - 0.45, earthPos.z + 1.25), 3.0f});
    m_dockSites.push_back(DockSite{"dock-soyuz", "Soyuz MS-25 (Roscosmos)", "sol", Vec3(earthPos.x - 0.85, earthPos.y - 0.35, earthPos.z + 1.35), 3.0f});
    m_dockSites.push_back(DockSite{"dock-webb", "Webb Deep Space Observatory", "sol", Vec3(earthPos.x + 1.25, earthPos.y + 0.35, earthPos.z + 1.75), 3.5f});
    m_dockSites.push_back(DockSite{"dock-probe", "Helios Deep Space Relay", "sol", Vec3(earthPos.x - 1.85, earthPos.y + 0.65, earthPos.z - 2.45), 3.0f});
    m_dockSites.push_back(DockSite{"dock-voyager", "Voyager 1 Interstellar Probe", "sol", Vec3(voyagerPos.x + 0.16, voyagerPos.y + 0.05, voyagerPos.z + 0.10), 2.0f});
    m_dockSites.push_back(DockSite{"dock-aurora", "Aurora Ring Station", "sol", Vec3(earthPos.x - 0.35, earthPos.y + 1.05, earthPos.z + 0.95), 4.0f});
    m_dockSites.push_back(DockSite{"dock-colony", "O'Neill Ring Colony", "sol", Vec3(earthPos.x - 1.4, earthPos.y - 1.1, earthPos.z + 1.9), 4.0f});
    m_dockSites.push_back(DockSite{"dock-sail", "Starshot Solar Sail", "sol", Vec3(earthPos.x + 1.9, earthPos.y + 1.3, earthPos.z - 1.2), 3.5f});
    m_dockSites.push_back(DockSite{"dock-lander", "Artemis Lunar Lander", "sol", Vec3(moonPos.x + 0.4, moonPos.y + 0.3, moonPos.z + 0.5), 3.0f});
    m_dockSites.push_back(DockSite{"dock-rover", "Perseverance Mars Rover", "sol", Vec3(marsPos.x + 0.5, marsPos.y + 0.3, marsPos.z + 0.4), 3.0f});
    m_dockSites.push_back(DockSite{"dock-jumpgate", "Interstellar Jumpgate (Hypergate Relay)", "sol", Vec3(earthPos.x + 2.5, earthPos.y + 1.2, earthPos.z + 2.8), 6.5f});
  } else if (m_currentStation->id == "m13") {
    m_dockSites.push_back(DockSite{"dock-m13", "Cluster Station Zenith", "m13", Vec3(0.0, 2.0, 14.0), 5.0f});
  } else if (m_currentStation->id == "sgra") {
    m_dockSites.push_back(DockSite{"dock-sgra", "Deep Core Outpost", "sgra", Vec3(0.0, 4.0, 18.0), 5.0f});
    m_dockSites.push_back(DockSite{"dock-warp-bubble", "Alcubierre Warp Bubble", "sgra", Vec3(0.0, 6.0, 22.0), 5.0f});
    m_dockSites.push_back(DockSite{"dock-warp-tunnel", "Warp Tunnel (tamminen)", "sgra", Vec3(0.0, 6.0, 26.0), 5.0f});
    m_dockSites.push_back(DockSite{"dock-warp-drive-vis", "Warp Drive Visualisation", "sgra", Vec3(0.0, 6.0, 30.0), 5.0f});
    m_dockSites.push_back(DockSite{"dock-jumpgate-sgra", "Supermassive Jumpgate (Galactic Core Relay)", "sgra", Vec3(0.0, 7.5, 34.0), 6.5f});
  } else if (m_currentStation->id == "ori") {
    m_dockSites.push_back(DockSite{"dock-ori", "Rigel Orbital Dock", "ori", Vec3(3.0, 1.0, 15.0), 5.0f});
  } else if (m_currentStation->id == "gw170817") {
    m_dockSites.push_back(DockSite{"dock-gw170817", "LIGO-Virgo Observation Platform", "gw170817", Vec3(0.0, 3.5, 24.0), 5.0f});
  } else if (m_currentStation->id == "sn1987a") {
    m_dockSites.push_back(DockSite{"dock-sn1987a", "Hubble-JWST Astrophysical Observatory", "sn1987a", Vec3(0.0, 3.2, 22.0), 5.0f});
  } else if (m_currentStation->id == "at2019qiz") {
    m_dockSites.push_back(DockSite{"dock-at2019qiz", "VLT-Swift Deep TDE Sentinel", "at2019qiz", Vec3(0.0, 3.6, 24.0), 5.0f});
  } else if (m_currentStation->id == "m16") {
    m_dockSites.push_back(DockSite{"dock-m16", "Eagle Nebula Pillars Observatory", "m16", Vec3(0.0, 4.0, 30.0), 5.0f});
  } else if (m_currentStation->id == "m1") {
    m_dockSites.push_back(DockSite{"dock-m1", "Chandra PWN High-Energy Monitor", "m1", Vec3(0.0, 3.5, 52.0), 5.0f});
  } else {
    m_dockSites.push_back(DockSite{"dock-station", "Orbital Station " + m_currentStation->name, m_currentStation->id, Vec3(0.0, 1.8, m_currentStation->spawnDistanceRs * 1.15), 5.0f});
  }
}

void SceneManager::render(const Camera& camera, int fbWidth, int fbHeight, float time) {
  if (!m_currentStation) return;
  if (fbWidth <= 0 || fbHeight <= 0) return;

  // === PostFX === весь кадр идёт в scene FBO, композит в конце render():
  // и петля, и харнесс скриншотов зовут только этот метод.
  m_postFx.beginScene(fbWidth, fbHeight);

  const float aspect = static_cast<float>(fbWidth) / static_cast<float>(fbHeight > 0 ? fbHeight : 1);
  const Vec3 cp = camera.position;
  const Vec3 cf = camera.forward();
  const Vec3 cr = camera.right();
  const Vec3 cu = camera.up();

  // === Relativity === скорость наблюдателя: дельта позиции камеры за кадр.
  // dt <= 0 (константный time в харнессе) => скорость нулевая, beta = 0,
  // доплер/абберация выключены. Телепорт (дельта > 1500 ед./с) сбрасывает.
  {
    const float relDt = (m_relTime >= 0.0f) ? (time - m_relTime) : 0.0f;
    if (relDt > 1e-5f) {
      Vec3 vel((cp.x - m_relPos.x) / static_cast<double>(relDt),
               (cp.y - m_relPos.y) / static_cast<double>(relDt),
               (cp.z - m_relPos.z) / static_cast<double>(relDt));
      const double sp =
          std::sqrt(vel.x * vel.x + vel.y * vel.y + vel.z * vel.z);
      if (sp > 1500.0) {
        m_relVel = Vec3(0.0, 0.0, 0.0);
      } else {
        const double k = 1.0 - std::exp(-static_cast<double>(relDt) * 5.0);
        m_relVel.x += (vel.x - m_relVel.x) * k;
        m_relVel.y += (vel.y - m_relVel.y) * k;
        m_relVel.z += (vel.z - m_relVel.z) * k;
      }
    } else {
      m_relVel = Vec3(0.0, 0.0, 0.0);
    }
    m_relTime = time;
    m_relPos = cp;
    const double rsp =
        std::sqrt(m_relVel.x * m_relVel.x + m_relVel.y * m_relVel.y +
                  m_relVel.z * m_relVel.z);
    double beta = rsp / 60.0;  // референс-скорость эффекта
    if (beta < 0.0) beta = 0.0;
    if (beta > 0.95) beta = 0.95;
    m_relBeta = static_cast<float>(beta);
    if (rsp > 1e-6) {
      m_relDir.x = m_relVel.x / rsp;
      m_relDir.y = m_relVel.y / rsp;
      m_relDir.z = m_relVel.z / rsp;
    }
  }

  // v3.6.0: сайты колоний и яркие звёзды кластера пересчитываются с нуля
  // каждый кадр, чтобы не просачиваться между станциями.
  m_colonySites.clear();
  m_clusterBright.clear();
  updateDockSites();

  // === Speed FX === (v3.3.0): игровой разгон/варп — камера в варпе почти не
  // движется, поэтому доплер/абберацию масштабируем внешним boost'ом.
  // По умолчанию 0 => betaEff == m_relBeta (харнесс байт-в-байт).
  float betaEff = m_relBeta;
  Vec3 dirEff = m_relDir;
  if (m_speedBeta > betaEff) {
    betaEff = m_speedBeta;
    dirEff = m_speedDir;
  }

  // v3.6.0: импостеры привязаны к миру — NDC-центр объекта и ракурс камеры к
  // нему. На спавне (камера в (0,0,d) смотрит в origin) ndc = (0,0), par = 0,
  // => шейдерные ветки ровно как до привязки, эталонные PNG байт-в-байт.
  float impNdcX = 0.0f, impNdcY = 0.0f;
  float impParX = 0.0f, impParY = 0.0f, impParZ = 0.0f;
  {
    glm::mat4 projI =
        glm::perspective(glm::radians(m_settings.fovDegrees), aspect, 0.1f,
                         1000.0f);
    glm::vec3 eyeI(cp.x, cp.y, cp.z);
    glm::vec3 fwdI(cf.x, cf.y, cf.z);
    glm::vec3 upI(cu.x, cu.y, cu.z);
    glm::mat4 viewI = glm::lookAt(eyeI, eyeI + fwdI, upI);
    glm::mat4 mvpI = projI * viewI;
    glm::vec4 clipI = mvpI * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    if (clipI.w > 1e-6f) {
      impNdcX = static_cast<float>(clipI.x / clipI.w);
      impNdcY = static_cast<float>(clipI.y / clipI.w);
      double cl = std::sqrt(cp.x * cp.x + cp.y * cp.y + cp.z * cp.z);
      impParX = static_cast<float>(cp.x / cl);
      impParY = static_cast<float>(cp.y / cl);
      impParZ = static_cast<float>(cp.z / cl - 1.0);
    }
  }

  renderAstrophysicsAndSolarPass(cp, cf, cr, cu, aspect, fbHeight, time, betaEff,
                                 dirEff, impNdcX, impNdcY, impParX, impParY,
                                 impParZ);

  // === WarpDrive === (агент W: общий хвост — uniform u_WarpK + оверлей).
  // Свой warp.frag: радиальные стрики + виньетка + хроматическая кайма +
  // вспышка. При u_WarpK == 0 и u_Flash == 0 скипаем целиком (ни одного
  // GL-вызова), поэтому скриншоты байт-в-байт с HEAD. Физику bh/quasar,
  // m_exposure и ветки станций не трогаем.
  // === WarpJump === (агент J: +u_Burst и сплошной корабль поверх оверлея).
  // Корабль виден ТОЛЬКО в Pullback/Travel/Arrival/Pushin (флаг скрыт по
  // дефолту — вне катсцены ни одного GL-вызова). Сплошные корпуса (v2.7):
  // SphereMesh-эллипсоиды + RingMesh-кольца через ship.vert/ship.frag
  // (ламберт + френель), переключение стилей Hull в warp panel. Трейл —
  // LineMesh-лента, движок — StarPoints с красным u_Tint. Инициализация
  // ленивая внутри visible-ветви. История: v2.6 — wireframe-силуэт (LineMesh).
  {
    float warpK = warpdrive::warpK();
    float warpFlash = warpdrive::warpFlash();
    float burst = warpdrive::burst();
    if (warpK > 0.0005f || warpFlash > 0.0005f || burst > 0.0005f) {
      if (warpK < 0.0f) warpK = 0.0f;
      if (warpK > 1.0f) warpK = 1.0f;
      if (warpFlash < 0.0f) warpFlash = 0.0f;
      if (warpFlash > 1.0f) warpFlash = 1.0f;
      if (burst < 0.0f) burst = 0.0f;
      if (burst > 1.0f) burst = 1.0f;
      try {
        static bool s_warpFailed = false;
        static Shader* s_warpShader = nullptr;
        if (!s_warpFailed && !s_warpShader) {
          try {
            s_warpShader = new Shader("shaders/quad.vert", "shaders/warp.frag");
          } catch (...) {
            s_warpFailed = true;
          }
        }
        if (s_warpShader) {
          glDisable(GL_DEPTH_TEST);
          glDepthMask(GL_FALSE);
          glEnable(GL_BLEND);
          glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
          s_warpShader->bind();
          s_warpShader->setUniform1f("u_WarpK", warpK);
          s_warpShader->setUniform1f("u_Flash", warpFlash);
          s_warpShader->setUniform1f("u_Burst", burst);
          s_warpShader->setUniform1f("u_Aspect", aspect);
          s_warpShader->setUniform1f("u_Time", time);
          m_screenQuad->draw();
          s_warpShader->unbind();
          glDisable(GL_BLEND);
          glDepthMask(GL_TRUE);
        }
      } catch (...) {
        // Оверлей никогда не ломает кадр.
      }
    }
    // 3D Scene Objects (Ship, Space Stations, Probes)
    try {
        static bool s_shipFailed = false;
        static Shader* s_shipShader = nullptr;
        static SphereMesh s_shipSphere;
        static RingMesh s_shipRing;
        static LineMesh s_warpShell;
        static LineMesh s_bowFan;
        static LineMesh s_tailLines;
        static SphereMesh s_warpSheath;  // v4.0: заполненное хризалидное полотно
        static StarPoints s_engine;
        static bool s_shipInit = false;
        if (!s_shipFailed && !s_shipShader) {
          try {
            s_shipShader = new Shader("shaders/ship.vert", "shaders/ship.frag");
          } catch (const std::exception& e) {
            std::cerr << "[ship] shader error: " << e.what() << "\n";
            s_shipFailed = true;
          }
        }
        if (!s_shipInit) {
          s_shipSphere.setSphere(22, 44);  // S4: гладкий силуэт корпуса
          s_shipRing.setRing(0.30f, 0.44f, 64);
          s_warpSheath.setSphere(20, 40);  // v4.0: полотно хризалиды
          // Варп-кокон (макет): эллипсоидный ореол из бегущих струй.
          // v4.0 рестайл по референсу: стройные ДЛИННЫЕ меридианы (полная
          // дуга через полюс у каждого меридиана) вместо-cloudsؾ случайных
          // обрезков — струи читаются как текущие по корпусу волокна xa:
          // 44 меридиана по 10 сегментов. Дрейф целиком в trail.vert.
          const float sLat = 0.55f;  // поперечный радиус ореола
          const float sLen = 1.25f;  // полудлина ореола (нос = -z)
          std::uint32_t h = 0x9E3779B9u;
          auto rnd = [&h]() {
            h ^= h << 13; h ^= h >> 17; h ^= h << 5;
            return static_cast<float>(h & 0xFFFFFFu) /
                   static_cast<float>(0xFFFFFFu);
          };
          auto sph = [&](float th, float phi) {
            const float st = std::sin(th) * sLat;
            return glm::vec3(st * std::cos(phi), st * std::sin(phi),
                             sLen * std::cos(th));
          };
          {
            constexpr int kMer = 44;
            constexpr int kSeg = 10;
            std::vector<glm::vec3> shell;
            std::vector<unsigned int> shellIdx;
            for (int m = 0; m < kMer; ++m) {
              const float phi = (static_cast<float>(m) + 0.37f * rnd()) *
                                6.28318f / static_cast<float>(kMer) +
                                0.5f * rnd();
              for (int k = 0; k < kSeg; ++k) {
                const float th0 = 0.24f +
                                  2.66f * static_cast<float>(k) / kSeg;
                shell.emplace_back(sph(th0, phi));
                shell.emplace_back(sph(th0 + 2.66f / kSeg, phi));
              }
            }
            shellIdx.resize(shell.size());
            for (unsigned int i = 0; i < shellIdx.size(); ++i) shellIdx[i] = i;
            s_warpShell.setGeometry(shell, shellIdx);
          }
          {
            // Носовой веер: 20 тонких лучей конусом от точки у носа наружу.
            constexpr int kFan = 20;
            const glm::vec3 nose(0.0f, 0.0f, -1.02f);
            std::vector<glm::vec3> fan;
            fan.reserve(kFan * 2);
            for (int i = 0; i < kFan; ++i) {
              const float a = static_cast<float>(i) * 2.39996f;
              const float rr = 0.15f + 0.35f * rnd();
              const float dx = rr * std::cos(a);
              const float dy = rr * std::sin(a);
              const float len = 0.55f + 0.40f * rnd();
              fan.emplace_back(nose);
              fan.emplace_back(nose + glm::normalize(glm::vec3(dx, dy, -1.0f)) *
                                       len);
            }
            std::vector<unsigned int> fanIdx(fan.size());
            for (unsigned int i = 0; i < fanIdx.size(); ++i) fanIdx[i] = i;
            s_bowFan.setGeometry(fan, fanIdx);
          }
          {
            // Кормовой хвост: 14 тёплых струй позади ореола, слегка провисают
            // и расходятся; покачивание и затухание — в шейдере (режим 2).
            constexpr int kTail = 14;
            std::vector<glm::vec3> tail;
            tail.reserve(kTail * 2);
            for (int i = 0; i < kTail; ++i) {
              const float x0 = (rnd() - 0.5f) * 0.72f;
              const float y0 = (rnd() - 0.5f) * 0.50f;
              const float z0 = 1.05f + 0.30f * rnd();
              const float z1 = z0 + 0.70f + 0.85f * rnd();
              const float sp = 1.10f + 0.35f * rnd();
              tail.emplace_back(x0, y0, z0);
              tail.emplace_back(x0 * sp, y0 * sp, z1);
            }
            std::vector<unsigned int> tailIdx(tail.size());
            for (unsigned int i = 0; i < tailIdx.size(); ++i) tailIdx[i] = i;
            s_tailLines.setGeometry(tail, tailIdx);
          }
          s_shipInit = true;
        }
        const glm::vec3 shipPos(warpdrive::shipX(), warpdrive::shipY(),
                                warpdrive::shipZ());
        const glm::mat4 shipModel =
            glm::translate(glm::mat4(1.0f), shipPos) *
            glm::rotate(glm::mat4(1.0f), warpdrive::shipYaw(),
                        glm::vec3(0.0f, 1.0f, 0.0f));
        // Анимация корпуса: на тяге и в варпе корабль «вытягивается» вдоль
        // курса (эффект двигателя), кольца Ring Ship при этом ещё и крутятся.
        const float thrW = warpdrive::thruster();
        const float warpVis = std::min(std::max(warpdrive::warpK(), 0.0f), 1.0f);
        const float warpStretch = 1.0f + 0.06f * thrW + 0.45f * warpVis;
        const glm::mat4 shipHullModel =
            shipModel * glm::scale(glm::mat4(1.0f),
                                   glm::vec3(1.0f, 1.0f, warpStretch));
        glm::mat4 proj = glm::perspective(glm::radians(m_settings.fovDegrees),
                                          aspect, 0.1f, 1000.0f);
        glm::vec3 eye(cp.x, cp.y, cp.z);
        glm::vec3 fwd(cf.x, cf.y, cf.z);
        glm::vec3 up(cu.x, cu.y, cu.z);
        glm::mat4 view = glm::lookAt(eye, eye + fwd, up);
        glm::mat4 mvp = proj * view;
        glm::vec3 keyDir(0.42f, 0.70f, 0.56f);
        glm::vec3 keyCol(1.00f, 0.95f, 0.88f);
        if (const Station* st = getCurrentStation()) {
          glm::vec3 anchor(0.0f);
          glm::vec3 sunPos;
          if (sunWorldPos(sunPos)) anchor = sunPos;
          const glm::vec3 d = anchor - shipPos;
          const float len = glm::length(d);
          if (len > 1e-4f) keyDir = d / len;
          switch (st->type) {
            case StationType::BlackHole:
              keyCol = glm::vec3(1.00f, 0.70f, 0.42f) * 1.25f; break;
            case StationType::Quasar:
              keyCol = glm::vec3(0.85f, 0.92f, 1.18f) * 1.45f; break;
            case StationType::Pulsar:
              keyCol = glm::vec3(0.78f, 0.90f, 1.12f) * 1.05f; break;
            case StationType::Galaxy:
            case StationType::StarCluster:
              keyCol = glm::vec3(1.00f, 0.94f, 0.84f) * 0.70f; break;
            case StationType::Nebula:
              if (st->id == "m16") {
                keyCol = glm::vec3(1.10f, 0.82f, 0.70f) * 0.75f;
              } else {
                keyCol = glm::vec3(0.70f, 0.88f, 1.15f) * 0.70f;
              }
              break;
            case StationType::SolarSystem:
              keyCol = glm::vec3(1.00f, 0.94f, 0.82f) * 1.45f; break;
            case StationType::Constellation:
              keyCol = glm::vec3(0.95f, 0.97f, 1.00f) * 0.50f; break;
            case StationType::Kilonova:
              keyCol = glm::vec3(1.15f, 0.90f, 0.60f) * 1.65f; break;
            case StationType::Supernova:
              keyCol = glm::vec3(1.20f, 0.85f, 0.70f) * 1.55f; break;
            case StationType::TidalDisruption:
              keyCol = glm::vec3(0.95f, 1.10f, 1.45f) * 1.60f; break;
          }
          keyDir = glm::normalize(keyDir + glm::vec3(0.0f, 0.30f, 0.0f));
        }

        static const glm::vec3 kEngineEmi[4] = {
            {2.40f, 0.50f, 0.20f},
            {0.55f, 1.30f, 2.60f},
            {0.55f, 2.20f, 1.00f},
            {1.90f, 0.85f, 2.60f}};
        static const glm::vec3 kGlowTint[4] = {
            {1.00f, 0.22f, 0.10f},
            {0.35f, 0.60f, 1.00f},
            {0.25f, 1.00f, 0.50f},
            {0.90f, 0.55f, 1.00f}};
        static const glm::vec3 kTrailBase[4] = {
            {0.25f, 0.45f, 0.70f},
            {0.30f, 0.50f, 1.00f},
            {0.25f, 0.85f, 0.55f},
            {0.70f, 0.45f, 1.00f}};
        const int pal = std::min(std::max(m_settings.enginePalette, 0), 3);
        const glm::vec3 engineEmi = kEngineEmi[pal];
        const int style = warpdrive::shipStyle();

        static ObjModel s_warpTunnelTubeModel;
        static ObjModel s_warpTunnelScrapModel;
        static ObjModel s_warpTunnelCloudModel;
        static bool s_warpTunnelLayersTried = false;
        if (!s_warpTunnelLayersTried) {
          s_warpTunnelLayersTried = true;
          s_warpTunnelTubeModel.load("res/models/warp_tunnel_tube.obj");
          s_warpTunnelTubeModel.loadTextures("res/models/warp_tunnel_tube");

          s_warpTunnelScrapModel.load("res/models/warp_tunnel_scrap.obj");
          s_warpTunnelScrapModel.loadTextures("res/models/warp_tunnel_scrap");

          s_warpTunnelCloudModel.load("res/models/warp_tunnel_cloud.obj");
          s_warpTunnelCloudModel.loadTextures("res/models/warp_tunnel_cloud");
        }

        auto drawStationObjModel = [&](ObjModel* siteModel, const glm::mat4& stModel,
                                       float customMetal, float customRough,
                                       const glm::vec3& emOverride, float keyMult = 16.5f,
                                       float isStationPbr = 1.0f,
                                       const glm::vec3& keyDir = glm::vec3(0.55f, 0.45f, 0.70f),
                                       float contactGround = 0.0f) {
          if (!siteModel || !siteModel->ready() || !s_shipShader) return;
          const glm::vec3 stKeyDir = glm::normalize(keyDir);
          s_shipShader->bind();
          s_shipShader->setUniformMat4f("u_MVP", mvp);
          s_shipShader->setUniformMat4f("u_Model", stModel);
          s_shipShader->setUniformMat4f("u_ShipInv", glm::inverse(stModel));
          s_shipShader->setUniform3f("u_CamPos", eye);
          s_shipShader->setUniform3f("u_KeyDir", stKeyDir.x, stKeyDir.y, stKeyDir.z);
          s_shipShader->setUniform3f("u_KeyColor", keyCol * keyMult);
          s_shipShader->setUniform1i("u_Env", 0);
          s_shipShader->setUniform1i("u_Albedo", 1);
          s_shipShader->setUniform1i("u_NormalTex", 2);
          s_shipShader->setUniform1i("u_RoughTex", 3);
          s_shipShader->setUniform1i("u_MetalTex", 4);
          s_shipShader->setUniform1i("u_EmissiveTex", 5);
          s_shipShader->setUniform1i("u_SkinAlbedo", 6);
          s_shipShader->setUniform1i("u_SkinRough", 7);
          s_shipShader->setUniform1f("u_EnvMaxLod", 9.0f);
          s_shipShader->setUniform1f("u_ReflK", m_settings.shipReflections ? 1.0f : 0.0f);
          s_shipShader->setUniform3f("u_InvScale", 1.0f, 1.0f, 1.0f);
          s_shipShader->setUniform1i("u_FlatNormal", 0);
          s_shipShader->setUniform1f("u_RingSpin", 0.0f);
          s_shipShader->setUniform1i("u_SkinOn", 0);
          s_shipShader->setUniform3f("u_BaseColor", glm::vec3(1.0f));
          s_shipShader->setUniform3f("u_HullTint", glm::vec3(1.0f));
          s_shipShader->setUniform3f("u_AccentTint", glm::vec3(1.0f));
          s_shipShader->setUniform3f("u_EmissiveTint", glm::vec3(1.0f));
          s_shipShader->setUniform1f("u_StationPbr", isStationPbr);
          s_shipShader->setUniform1f("u_ContactGround", contactGround);
          s_shipShader->setUniform1f("u_HullWear", -1.0f);
          s_shipShader->setUniform1f("u_EntryPlasma", 0.0f);
          s_shipShader->setUniform1f("u_Metal", customMetal);
          s_shipShader->setUniform1f("u_Rough", customRough);

          glActiveTexture(GL_TEXTURE0);
          if (m_skyboxLocal) m_skyboxLocal->bind(0);

          const bool texOn = siteModel->textured();
          s_shipShader->setUniform1i("u_TexOn", texOn ? 1 : 0);
          if (texOn) {
            s_shipShader->setUniform1i("u_Albedo", 1);
            s_shipShader->setUniform1i("u_NormalTex", 2);
            s_shipShader->setUniform1i("u_RoughTex", 3);
            s_shipShader->setUniform1i("u_MetalTex", 4);
            siteModel->bindTextures(1);
          }
          const bool emOn = siteModel->emissive();
          s_shipShader->setUniform1i("u_EmissiveOn", (emOn || glm::length(emOverride) > 0.01f) ? 1 : 0);
          s_shipShader->setUniform1i("u_EmissiveTex", 5);
          s_shipShader->setUniform3f("u_Emissive", emOverride);

          siteModel->draw();
          if (texOn) glActiveTexture(GL_TEXTURE0);
          s_shipShader->unbind();
        };

        // Pass 1: Solid ship exterior (visible only when shipVisible is true)
        if (warpdrive::shipVisible()) {
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        // Часть корпуса: {pos, scale, baseColor, ring?, metal, rough, emissive?}
        // S5/S8: emissive — линейный HDR-довесок (сопла, навигационные огни).
        struct ShipPart {
          glm::vec3 pos;
          glm::vec3 scale;
          glm::vec3 color;
          int ring;
          float metal;
          float rough;
          glm::vec3 emissive{0.0f, 0.0f, 0.0f};
        };
        const glm::vec3 hullCol(0.84f, 0.88f, 0.94f);
        const glm::vec3 glassCol(0.35f, 0.55f, 0.80f);
        const glm::vec3 wingCol(0.62f, 0.70f, 0.82f);
        const glm::vec3 nozzleCol(0.16f, 0.17f, 0.20f);  // тёмный металл сопла
        const glm::vec3 navRed(1.80f, 0.16f, 0.12f);
        const glm::vec3 navGreen(0.16f, 1.60f, 0.55f);
        static thread_local std::vector<ShipPart> s_shipParts;
        s_shipParts.clear();
        if (s_shipParts.capacity() < 32) s_shipParts.reserve(32);
        auto& parts = s_shipParts;
        // v4.0.0: износ OBJ-корпуса. -1 = состояние не применяется
        // (Dart/Ring Ship/Shuttle сохраняют эталонный вид байт-в-байт).
        const float hullWear = (style == 3) ? (1.0f - warpdrive::shipHull()) : -1.0f;
        // Стиль 3 (Model OBJ) при недоступном файле откатывается на процедурный
        // Ring Ship: разделы ниже строят тот же parts-набор, что и style 1.
        const int styleParts = (style == 3) ? 1 : style;
        if (styleParts == 1) {
          // Ring Ship v2 (v3.6.0): по образцу владельца (Tripo) — три кольца,
          // носовое копьё, многодюзовый кластер кормы. Всё из единичных сфер
          // и плоских колец: детерминизм, без новых мешей и текстур.
          parts.push_back({{0.0f, 0.0f, -0.02f}, {0.095f, 0.095f, 0.72f}, hullCol, 0, 0.90f, 0.32f});
          // Носовое копьё: база, стержень, острие (нос = -z).
          parts.push_back({{0.0f, 0.0f, -0.82f}, {0.075f, 0.075f, 0.20f}, hullCol, 0, 0.90f, 0.32f});
          parts.push_back({{0.0f, 0.0f, -1.10f}, {0.030f, 0.030f, 0.30f}, hullCol, 0, 0.90f, 0.32f});
          parts.push_back({{0.0f, 0.0f, -1.38f}, {0.013f, 0.013f, 0.10f}, wingCol, 0, 0.72f, 0.45f});
          // v4.1: каждый варп-обруч крепится к корпусу двумя статическими
          // пилонами (тонкие эллипсоиды, конец у внутренней кромки кольца).
          // Ориентация чередуется: кольца 1/3 — по X, кольцо 2 — по Y, чтобы
          // пилоны не выстраивались в продольные «рельсы» и не сшивали три
          // кольца в клетку.
          for (int ri = 0; ri < 3; ++ri) {
            const float ringZ = -0.50f + 0.50f * static_cast<float>(ri);
            const bool horizontal = (ri != 1);
            for (int s = -1; s <= 1; s += 2) {
              const float off = 0.19f * static_cast<float>(s);
              const glm::vec3 pos = horizontal
                                        ? glm::vec3(off, 0.0f, ringZ)
                                        : glm::vec3(0.0f, off, ringZ);
              const glm::vec3 sc = horizontal
                                       ? glm::vec3(0.14f, 0.013f, 0.013f)
                                       : glm::vec3(0.013f, 0.14f, 0.013f);
              parts.push_back({pos, sc, wingCol, 0, 0.82f, 0.34f});
            }
            parts.push_back({{0.0f, 0.0f, ringZ}, {1.0f, 1.0f, 1.0f}, wingCol, 1, 0.78f, 0.28f});
          }
          // Корма: обтекатель + центральное сопло с горлом + венец из 6 сопел.
          parts.push_back({{0.0f, 0.0f, 0.62f}, {0.135f, 0.135f, 0.16f}, hullCol, 0, 0.90f, 0.32f});
          parts.push_back({{0.0f, 0.0f, 0.76f}, {0.060f, 0.060f, 0.10f}, nozzleCol, 0, 0.95f, 0.30f});
          parts.push_back({{0.0f, 0.0f, 0.85f}, {0.040f, 0.040f, 0.022f}, engineEmi, 0, 0.0f, 0.60f, engineEmi});
          for (int k = 0; k < 6; ++k) {
            const float a = static_cast<float>(k) * 1.0471976f;  // 60 градусов
            const float cx = 0.088f * std::cos(a);
            const float cy = 0.088f * std::sin(a);
            parts.push_back({{cx, cy, 0.74f}, {0.030f, 0.030f, 0.055f}, nozzleCol, 0, 0.95f, 0.30f});
            parts.push_back({{cx, cy, 0.80f}, {0.019f, 0.019f, 0.014f}, engineEmi, 0, 0.0f, 0.60f, engineEmi});
          }
          // Навогни на кормовом кольце (z+ = корма).
          parts.push_back({{-0.44f, 0.0f, 0.44f}, {0.020f, 0.020f, 0.020f}, navRed, 0, 0.0f, 0.60f, navRed});
          parts.push_back({{0.44f, 0.0f, 0.44f}, {0.020f, 0.020f, 0.020f}, navGreen, 0, 0.0f, 0.60f, navGreen});
        } else if (styleParts == 2) {
          // Shuttle: широкий корпус + кабина + 2 мотогондолы.
          parts.push_back({{0.0f, 0.0f, 0.0f}, {0.48f, 0.10f, 0.55f}, hullCol, 0, 0.90f, 0.32f});
          parts.push_back({{0.0f, 0.07f, -0.32f}, {0.11f, 0.08f, 0.15f}, glassCol, 0, 0.70f, 0.08f});
          parts.push_back({{-0.52f, 0.0f, 0.10f}, {0.07f, 0.07f, 0.28f}, wingCol, 0, 0.72f, 0.45f});
          parts.push_back({{0.52f, 0.0f, 0.10f}, {0.07f, 0.07f, 0.28f}, wingCol, 0, 0.72f, 0.45f});
          // S5: сопла мотогондол + S8 навогни на законцовках.
          parts.push_back({{-0.52f, 0.0f, 0.40f}, {0.058f, 0.058f, 0.055f}, nozzleCol, 0, 0.95f, 0.30f});
          parts.push_back({{0.52f, 0.0f, 0.40f}, {0.058f, 0.058f, 0.055f}, nozzleCol, 0, 0.95f, 0.30f});
          parts.push_back({{-0.52f, 0.0f, 0.46f}, {0.036f, 0.036f, 0.018f}, engineEmi, 0, 0.0f, 0.60f, engineEmi});
          parts.push_back({{0.52f, 0.0f, 0.46f}, {0.036f, 0.036f, 0.018f}, engineEmi, 0, 0.0f, 0.60f, engineEmi});
          parts.push_back({{-0.585f, 0.0f, -0.10f}, {0.018f, 0.018f, 0.018f}, navRed, 0, 0.0f, 0.60f, navRed});
          parts.push_back({{0.585f, 0.0f, -0.10f}, {0.018f, 0.018f, 0.018f}, navGreen, 0, 0.0f, 0.60f, navGreen});
          // Shuttle v2 (v3.6.0): боковые окна кабины (слабое свечение),
          // хвостовой киль, входные патрубки гондол, шов грузового люка.
          parts.push_back({{0.0f, 0.14f, 0.40f}, {0.018f, 0.12f, 0.16f}, wingCol, 0, 0.72f, 0.45f});
          for (int s = -1; s <= 1; s += 2) {
            for (float wz : {-0.34f, -0.22f}) {
              parts.push_back({{0.35f * static_cast<float>(s), 0.05f, wz},
                               {0.012f, 0.020f, 0.045f}, glassCol, 0, 0.70f, 0.08f,
                               glm::vec3(0.03f, 0.05f, 0.08f)});
            }
            parts.push_back({{0.52f * static_cast<float>(s), 0.0f, -0.16f},
                             {0.045f, 0.045f, 0.030f}, nozzleCol, 0, 0.95f, 0.30f});
          }
          parts.push_back({{0.0f, 0.055f, 0.50f}, {0.30f, 0.010f, 0.018f}, nozzleCol, 0, 0.95f, 0.30f});
        } else {
          // Dart: заострённый фюзеляж + крыло + киль + кабина.
          parts.push_back({{0.0f, 0.0f, -0.10f}, {0.13f, 0.11f, 0.82f}, hullCol, 0, 0.90f, 0.32f});
          parts.push_back({{0.0f, 0.02f, -0.48f}, {0.09f, 0.08f, 0.16f}, glassCol, 0, 0.70f, 0.08f, glm::vec3(0.045f, 0.06f, 0.09f)});
          parts.push_back({{0.0f, -0.02f, 0.22f}, {0.78f, 0.035f, 0.34f}, wingCol, 0, 0.72f, 0.45f});
          parts.push_back({{0.0f, 0.15f, 0.28f}, {0.035f, 0.22f, 0.30f}, wingCol, 0, 0.72f, 0.45f});
          // S5: сопло фюзеляжа + раскалённое горло; S8 навогни на законцовках.
          parts.push_back({{0.0f, 0.0f, 0.74f}, {0.085f, 0.085f, 0.10f}, nozzleCol, 0, 0.95f, 0.30f});
          parts.push_back({{0.0f, 0.0f, 0.83f}, {0.050f, 0.050f, 0.022f}, engineEmi, 0, 0.0f, 0.60f, engineEmi});
          parts.push_back({{-0.79f, -0.02f, 0.22f}, {0.018f, 0.018f, 0.018f}, navRed, 0, 0.0f, 0.60f, navRed});
          parts.push_back({{0.79f, -0.02f, 0.22f}, {0.018f, 0.018f, 0.018f}, navGreen, 0, 0.0f, 0.60f, navGreen});
          // Dart v2 (v3.6.0): дорсальный гребень, подфюзеляжный
          // воздухозаборник, хвостовые стабилизаторы на крыле.
          parts.push_back({{0.0f, 0.095f, -0.04f}, {0.028f, 0.030f, 0.34f}, hullCol, 0, 0.90f, 0.32f});
          parts.push_back({{0.0f, -0.10f, -0.34f}, {0.055f, 0.038f, 0.14f}, nozzleCol, 0, 0.95f, 0.30f});
          parts.push_back({{-0.15f, 0.03f, 0.50f}, {0.012f, 0.12f, 0.16f}, wingCol, 0, 0.72f, 0.45f});
          parts.push_back({{0.15f, 0.03f, 0.50f}, {0.012f, 0.12f, 0.16f}, wingCol, 0, 0.72f, 0.45f});
        }
        // Key lighting (keyDir, keyCol) already computed above.
        if (s_shipShader) {
          s_shipShader->bind();
          s_shipShader->setUniformMat4f("u_MVP", mvp);
          // Скин Ring Ship живёт в пространстве корабля: передаём обратную
          // матрицу один раз на кадр (для остальных стилей она не нужна).
          s_shipShader->setUniformMat4f("u_ShipInv", glm::inverse(shipModel));
          s_shipShader->setUniform3f("u_CamPos", eye);
          s_shipShader->setUniform3f("u_KeyDir", keyDir.x, keyDir.y, keyDir.z);
          s_shipShader->setUniform3f("u_KeyColor", keyCol.x, keyCol.y, keyCol.z);
          // IBL: мипованный локальный скайбокс (S1), 512 => 9 мипов.
          s_shipShader->setUniform1i("u_Env", 0);
          s_shipShader->setUniform1i("u_Albedo", 1);
          s_shipShader->setUniform1i("u_NormalTex", 2);
          s_shipShader->setUniform1i("u_RoughTex", 3);
          s_shipShader->setUniform1i("u_MetalTex", 4);
          s_shipShader->setUniform1i("u_EmissiveTex", 5);
          s_shipShader->setUniform1i("u_SkinAlbedo", 6);
          s_shipShader->setUniform1i("u_SkinRough", 7);
          s_shipShader->setUniform1f("u_EnvMaxLod", 9.0f);
          // v3.6.0: тумблер зеркальных отражений из настроек (по умолчанию 1.0
          // — эталон ship.png не меняется, умножение на 1.0f точное).
          s_shipShader->setUniform1f("u_ReflK", m_settings.shipReflections ? 1.0f : 0.0f);
          s_shipShader->setUniform1f("u_StationPbr", 0.0f);
          s_shipShader->setUniform1f("u_HullWear", hullWear);
          s_shipShader->setUniform1f("u_EntryPlasma", warpdrive::entryPlasma());
          const ShipCustomization& shipCust = warpdrive::shipCustomization();
          s_shipShader->setUniform3f("u_HullTint", shipCust.primaryColor[0], shipCust.primaryColor[1], shipCust.primaryColor[2]);
          s_shipShader->setUniform3f("u_AccentTint", shipCust.accentColor[0], shipCust.accentColor[1], shipCust.accentColor[2]);
          s_shipShader->setUniform3f("u_EmissiveTint", shipCust.emissiveColor[0], shipCust.emissiveColor[1], shipCust.emissiveColor[2]);
          glActiveTexture(GL_TEXTURE0);
          m_skyboxLocal->bind(0);
          // Фаза спина интегрируется раз за кадр: кольца процедурного
          // корпуса и кольца OBJ-модели (u_RingSpin) делят одну фазу.
          static float s_spinVar = 0.0f;
          static float s_spinPrev = time;
          const float dtS = time - s_spinPrev;
          s_spinPrev = time;
          if (dtS > 0.0f && dtS < 0.5f)
            s_spinVar += (2.6f * thrW + 8.0f * warpVis) * dtS;
          const float spinRateMult = (shipCust.ringSpinSpeed > 0.0f) ? shipCust.ringSpinSpeed : 1.0f;
          const float spinPhase = 0.55f * time * spinRateMult + s_spinVar;
          bool meshDrawn = false;
          ObjModel* activeModel = nullptr;
          float modelRingSpin = 0.0f;
          if (style == 3) {
            // Model hull (Alcubierre warp cruiser): меш из res/models/warp_ship.obj
            static ObjModel s_shipModel;
            static bool s_shipTried = false;
            if (!s_shipTried) {
              s_shipTried = true;
              s_shipModel.load("res/models/warp_ship.obj");
              s_shipModel.loadTextures("res/models/warp_ship");
            }
            if (s_shipModel.ready()) {
              activeModel = &s_shipModel;
              modelRingSpin = spinPhase;
            }
          } else if (style == 0) {
            // Dart interceptor: меш из res/models/dart.obj
            static ObjModel s_dartModel;
            static bool s_dartTried = false;
            if (!s_dartTried) {
              s_dartTried = true;
              s_dartModel.load("res/models/dart.obj");
              s_dartModel.loadTextures("res/models/dart");
            }
            if (s_dartModel.ready()) {
              activeModel = &s_dartModel;
            }
          } else if (style == 1) {
            // Ring ship (Alcubierre Tri-Ring cruiser): меш из res/models/ring_ship.obj
            static ObjModel s_ringShipModel;
            static bool s_ringShipTried = false;
            if (!s_ringShipTried) {
              s_ringShipTried = true;
              s_ringShipModel.load("res/models/ring_ship.obj");
              s_ringShipModel.loadTextures("res/models/ring_ship");
            }
            if (s_ringShipModel.ready()) {
              activeModel = &s_ringShipModel;
              modelRingSpin = spinPhase;
            }
          } else if (style == 4) {
            // Mining Dreadnought (тяжёлый колониальный транспорт):
            // меш из res/models/mining_dreadnought.obj. Длина на Z, нос на -Z -
            // та же конвенция, что у dart/shuttle/ring_ship (#195).
            static ObjModel s_dreadnoughtModel;
            static bool s_dreadnoughtTried = false;
            if (!s_dreadnoughtTried) {
              s_dreadnoughtTried = true;
              s_dreadnoughtModel.load("res/models/mining_dreadnought.obj");
              s_dreadnoughtModel.loadTextures("res/models/mining_dreadnought");
            }
            if (s_dreadnoughtModel.ready()) {
              activeModel = &s_dreadnoughtModel;
            }
          } else if (style == 2) {
            // Shuttle explorer: меш из res/models/shuttle.obj
            static ObjModel s_shuttleModel;
            static bool s_shuttleTried = false;
            if (!s_shuttleTried) {
              s_shuttleTried = true;
              s_shuttleModel.load("res/models/shuttle.obj");
              s_shuttleModel.loadTextures("res/models/shuttle");
            }
            if (s_shuttleModel.ready()) {
              activeModel = &s_shuttleModel;
            }
          }

          if (activeModel) {
            s_shipShader->setUniformMat4f("u_Model", shipHullModel);
            s_shipShader->setUniform3f("u_InvScale", 1.0f, 1.0f, 1.0f);
            s_shipShader->setUniform1i("u_FlatNormal", 0);
            s_shipShader->setUniform1f("u_RingSpin", modelRingSpin);
            s_shipShader->setUniform1i("u_SkinOn", 0);
            s_shipShader->setUniform3f("u_BaseColor", glm::vec3(1.0f));
            s_shipShader->setUniform1f("u_Metal", 0.78f);
            s_shipShader->setUniform1f("u_Rough", 0.42f);
            const bool texOn = activeModel->textured();
            s_shipShader->setUniform1i("u_TexOn", texOn ? 1 : 0);
            if (texOn) {
              s_shipShader->setUniform1i("u_Albedo", 1);
              s_shipShader->setUniform1i("u_NormalTex", 2);
              s_shipShader->setUniform1i("u_RoughTex", 3);
              s_shipShader->setUniform1i("u_MetalTex", 4);
              activeModel->bindTextures(1);
            }
            const bool emOn = activeModel->emissive();
            s_shipShader->setUniform1i("u_EmissiveOn", emOn ? 1 : 0);
            s_shipShader->setUniform1i("u_EmissiveTex", 5);
            const float wk =
                std::min(std::max(warpdrive::warpK(), 0.0f), 1.0f);
            s_shipShader->setUniform3f(
                "u_Emissive", glm::vec3(0.010f, 0.028f, 0.052f) * wk);
            activeModel->draw();
            if (texOn) glActiveTexture(GL_TEXTURE0);
            meshDrawn = true;
          }
          if (!meshDrawn) {
          // Процедурные части: плоский u_BaseColor, текстуры выключены
          // (у них нет атрибута UV — location 2 не включён).
          s_shipShader->setUniform1i("u_TexOn", 0);
          // Процедурным частям спин OBJ не нужен: кольца крутятся на CPU.
          s_shipShader->setUniform1f("u_RingSpin", 0.0f);
          s_shipShader->setUniform1i("u_EmissiveOn", 0);  // не утекать из Model-пути
          // Сэмплеры карт всё равно обязаны смотреть в СВОИ юниты: если два
          // сэмплера разного типа делят юнит 0 (кубмап скайбокса), драйвер
          // вправе отбросить draw — корпус рисовался чёрным.
          s_shipShader->setUniform1i("u_Albedo", 1);
          s_shipShader->setUniform1i("u_NormalTex", 2);
          s_shipShader->setUniform1i("u_RoughTex", 3);
          s_shipShader->setUniform1i("u_MetalTex", 4);
          // И emissive-сэмплер прочь от юнита 0: его дефолт делит кубмапу
          // IBL (юнит 0) с samplerCube → драйвер отбрасывает silhouette.
          s_shipShader->setUniform1i("u_EmissiveTex", 5);
          // Тайловый скин Ring Ship (панели, заклёпки, потёртости):
          // tools/make_ring_skin.mjs -> res/models/ring_skin_*.bmp.
          static unsigned int s_skinAlbedo = 0;
          static unsigned int s_skinRough = 0;
          static bool s_skinTried = false;
          if (!s_skinTried) {
            s_skinTried = true;
            s_skinAlbedo = loadBmpTexture("res/models/ring_skin_albedo.bmp");
            s_skinRough = loadBmpTexture("res/models/ring_skin_rough.bmp");
          }
          // Панельный скин — у процедурного Ring Ship (стиль 1) и у fallback
          // стиля 3 (когда OBJ-файла нет): так побитый/новый вид работает и в
          // релизе без тяжёлых ассетов. Dart и Shuttle сохраняют эталон.
          const bool skinOn = (style == 1 || style == 3) && s_skinAlbedo != 0;
          s_shipShader->setUniform1i("u_SkinOn", skinOn ? 1 : 0);
          s_shipShader->setUniform1i("u_SkinAlbedo", 5);
          s_shipShader->setUniform1i("u_SkinRough", 6);
          if (skinOn) {
            glActiveTexture(GL_TEXTURE5);
            glBindTexture(GL_TEXTURE_2D, s_skinAlbedo);
            glActiveTexture(GL_TEXTURE6);
            glBindTexture(GL_TEXTURE_2D, s_skinRough);
            glActiveTexture(GL_TEXTURE0);
          }
          int ringIdx = 0;
          for (const ShipPart& p : parts) {
            glm::mat4 model = shipHullModel *
                              glm::translate(glm::mat4(1.0f), p.pos);
            if (p.ring == 1) {
              // RingMesh лежит в XZ (нормаль +Y) — поворот в плоскость XY.
              model = model * glm::rotate(glm::mat4(1.0f),
                                          glm::radians(90.0f),
                                          glm::vec3(1.0f, 0.0f, 0.0f));
              // Спин строго В ПЛОСКОСТИ КОЛЬЦА: ось mesh-Y (нормаль кольца),
              // а не mesh-Z — прежняя ось после rotX(90°) ложилась на
              // вертикаль корабля, и кольца кувыркались сквозь корпус
              // как гироскоп вместо «катания по окружности».
              const float spinDir = (ringIdx % 2 == 0) ? 1.0f : -1.0f;
              model = model * glm::rotate(glm::mat4(1.0f),
                                          spinDir * (0.55f * time + s_spinVar),
                                          glm::vec3(0.0f, 1.0f, 0.0f));
              // Бегущие по ободу огни: радиальная симметрия RingMesh не
              // показывает вращение — скорость читают маркеры с той же
              // фазой (пер-кольцо offset, направление как у спина).
              const float ang = spinDir * (0.55f * time + s_spinVar) +
                                static_cast<float>(ringIdx) * 2.0944f;
              const glm::mat4 ringCenter = model;
              for (int m = 0; m < 3; ++m) {
                const float a = ang + static_cast<float>(m) * 2.0944f;
                // Плоскость кольца после rotX(90°) — локальные XY: маркер
                // катится по ободу вокруг продольной оси. Масштаб обязателен:
                // единичная сфера иначе перекрывает весь корабль.
                glm::mat4 dotM = ringCenter *
                    glm::translate(glm::mat4(1.0f),
                                   glm::vec3(0.37f * std::cos(a),
                                             0.37f * std::sin(a), 0.0f)) *
                    glm::scale(glm::mat4(1.0f),
                               glm::vec3(0.018f, 0.018f, 0.018f));
                s_shipShader->setUniformMat4f("u_Model", dotM);
                s_shipShader->setUniform3f("u_InvScale", 1.0f, 1.0f, 1.0f);
                s_shipShader->setUniform1f("u_FlatNormal", 0.0f);
                s_shipShader->setUniform3f("u_BaseColor", 0.85f, 0.90f, 1.0f);
                s_shipShader->setUniform1f("u_Metal", 0.0f);
                s_shipShader->setUniform1f("u_Rough", 0.60f);
                // Маркеры варпа: цвет палитры выхлопа × (0.55 idle / 1.0+ warp)
                const float glow = 0.55f + 1.45f * warpVis;
                s_shipShader->setUniform3f(
                    "u_Emissive",
                    engineEmi.x * glow, engineEmi.y * glow, engineEmi.z * glow);
                s_shipSphere.draw();
              }
              ++ringIdx;
              // Далее общий хвост цикла: масштаб, юниформы и draw кольца.
            }
            model = model * glm::scale(glm::mat4(1.0f), p.scale);
            s_shipShader->setUniformMat4f("u_Model", model);
            s_shipShader->setUniform3f("u_InvScale", 1.0f / p.scale.x,
                                       1.0f / p.scale.y, 1.0f / p.scale.z);
            s_shipShader->setUniform1i("u_FlatNormal", p.ring);
            s_shipShader->setUniform3f("u_BaseColor", p.color);
            s_shipShader->setUniform1f("u_Metal", p.metal);
            s_shipShader->setUniform1f("u_Rough", p.rough);
            s_shipShader->setUniform3f("u_Emissive", p.emissive.x, p.emissive.y,
                                       p.emissive.z);
            if (p.ring == 1) {
              s_shipRing.draw();
            } else {
              s_shipSphere.draw();
            }
          }
          }  // !meshDrawn (fallback procedural parts)
          s_shipShader->unbind();
        }
        }  // end if (warpdrive::shipVisible()) [solid hull]

        // Shared asteroid meshes used by both deep-space rogue encounters and warp barrage.
        static ObjModel s_asteroidModels[3];
        static bool s_astModelsTried = false;
        if (!s_astModelsTried) {
          s_astModelsTried = true;
          s_asteroidModels[0].load("res/models/asteroid_1.obj");
          s_asteroidModels[0].loadTextures("res/models/asteroid");
          s_asteroidModels[1].load("res/models/asteroid_2.obj");
          s_asteroidModels[1].shareTexturesFrom(s_asteroidModels[0]);
          s_asteroidModels[2].load("res/models/asteroid_3.obj");
          s_asteroidModels[2].shareTexturesFrom(s_asteroidModels[0]);
        }

        // === v3.11.0: Orbital Space Station, Observatory & Probe Rendering ===
        // Decoupled from shipVisible(): rendered in 1st-person cockpit view, 2nd & 3rd-person views!
        if (warpdrive::dockSitesVisible()) {
          static ObjModel s_stationModel;
          static ObjModel s_stationCoreModel;
          static ObjModel s_stationRingModel;
          static ObjModel s_stationPanelsModel;
          static ObjModel s_auroraModel;
          static ObjModel s_auroraCoreModel;
          static ObjModel s_auroraRingModel;
          static ObjModel s_auroraPanelsModel;
          static ObjModel s_telescopeModel;
          static ObjModel s_telescopeMirrorModel;
          static ObjModel s_telescopeBodyModel;
          static ObjModel s_warpCoreModel;
          static ObjModel s_probeModel;
          static ObjModel s_roverModel;
          static ObjModel s_colonyModel;
          static ObjModel s_landerModel;
          static ObjModel s_sailModel;
          static ObjModel s_dragonModel;
          static ObjModel s_soyuzModel;
          static ObjModel s_warpBubbleModel;
          static ObjModel s_warpTunnelModel;
          static ObjModel s_warpDriveVisModel;
          static ObjModel s_jumpgateModel;
          static ObjModel s_reconDroneModel;
          static ObjModel s_deepSentinelModel;
          static ObjModel s_sosBeaconModel;
          static ObjModel s_relicProbeModel;
          // Asset size, runtime model length and functional district share one
          // table with the layout planner and the capture harness.
          const auto& kColonyAssets = colonyAssetSpecs();
          static constexpr int colonyAssetModelCount = astro::kColonyAssetCount;
          // One model slot per table row, loaded once on first use.
          static ObjModel s_colonyAssetModels[colonyAssetModelCount];
          static bool s_spaceAssetsTried = false;
          if (!s_spaceAssetsTried) {
            s_spaceAssetsTried = true;
            s_stationModel.load("res/models/station.obj");
            s_stationModel.loadTextures("res/models/station");
            s_stationCoreModel.load("res/models/station_core.obj");
            s_stationCoreModel.shareTexturesFrom(s_stationModel);
            s_stationRingModel.load("res/models/station_ring.obj");
            s_stationRingModel.shareTexturesFrom(s_stationModel);
            s_stationPanelsModel.load("res/models/station_panels.obj");
            s_stationPanelsModel.shareTexturesFrom(s_stationModel);
            s_auroraModel.load("res/models/station_aurora.obj");
            s_auroraModel.loadTextures("res/models/station_aurora");
            s_auroraCoreModel.load("res/models/station_aurora_core.obj");
            s_auroraCoreModel.shareTexturesFrom(s_auroraModel);
            s_auroraRingModel.load("res/models/station_aurora_ring.obj");
            s_auroraRingModel.shareTexturesFrom(s_auroraModel);
            s_auroraPanelsModel.load("res/models/station_aurora_panels.obj");
            s_auroraPanelsModel.shareTexturesFrom(s_auroraModel);

            s_telescopeModel.load("res/models/telescope.obj");
            s_telescopeModel.loadTextures("res/models/telescope");
            s_telescopeMirrorModel.load("res/models/telescope_mirror.obj");
            s_telescopeMirrorModel.shareTexturesFrom(s_telescopeModel);
            s_telescopeBodyModel.load("res/models/telescope_body.obj");
            s_telescopeBodyModel.shareTexturesFrom(s_telescopeModel);

            s_warpCoreModel.load("res/models/warp_core.obj");
            s_warpCoreModel.loadTextures("res/models/warp_core");

            s_probeModel.load("res/models/probe.obj");
            s_probeModel.loadTextures("res/models/probe");

            s_roverModel.load("res/models/rover.obj");
            s_roverModel.loadTextures("res/models/rover");
            s_colonyModel.load("res/models/colony.obj");
            s_colonyModel.loadTextures("res/models/colony");
            s_landerModel.load("res/models/lander.obj");
            s_landerModel.loadTextures("res/models/lander");
            s_sailModel.load("res/models/sail.obj");
            s_sailModel.loadTextures("res/models/sail");

            s_dragonModel.load("res/models/dragon.obj");
            s_dragonModel.loadTextures("res/models/dragon");

            s_soyuzModel.load("res/models/soyuz.obj");
            s_soyuzModel.loadTextures("res/models/soyuz");

            s_warpBubbleModel.load("res/models/warp_bubble.obj");
            s_warpBubbleModel.loadTextures("res/models/warp_bubble");

            s_warpTunnelModel.load("res/models/warp_tunnel.obj");
            s_warpTunnelModel.loadTextures("res/models/warp_tunnel");

            s_warpDriveVisModel.load("res/models/warp_drive_vis.obj");
            s_warpDriveVisModel.loadTextures("res/models/warp_drive_vis");

            s_jumpgateModel.load("res/models/jumpgate.obj");
            s_jumpgateModel.loadTextures("res/models/jumpgate");

            s_reconDroneModel.load("res/models/recon_drone.obj");
            s_reconDroneModel.loadTextures("res/models/recon_drone");

            s_deepSentinelModel.load("res/models/deep_sentinel.obj");
            s_deepSentinelModel.loadTextures("res/models/deep_sentinel");

            s_sosBeaconModel.load("res/models/sos_beacon.obj");
            s_sosBeaconModel.loadTextures("res/models/sos_beacon");

            s_relicProbeModel.load("res/models/relic_probe.obj");
            s_relicProbeModel.loadTextures("res/models/relic_probe");

            for (int i = 0; i < colonyAssetModelCount; ++i) {
              const std::string base =
                  std::string("res/models/colony_") + kColonyAssets[i].key;
              s_colonyAssetModels[i].load(base + ".obj");
              s_colonyAssetModels[i].loadTextures(base);
            }
          }

          glEnable(GL_DEPTH_TEST);
          glDepthMask(GL_TRUE);
          glDisable(GL_BLEND);

          for (const auto& dock : m_dockSites) {
            if (!m_currentStation || dock.stationId != m_currentStation->id) continue;
            glm::vec3 stPos(static_cast<float>(dock.pos.x), static_cast<float>(dock.pos.y), static_cast<float>(dock.pos.z));

            // The procedural fleet is authored Blender-style (up = +Z), while the
            // game world points up along +Y. Every own-model attitude below starts
            // from this tip so wheels, legs and dish point the right way.
            const glm::mat4 ownUpToY(glm::rotate(glm::mat4(1.0f), -1.5707963f,
                                                 glm::vec3(1.0f, 0.0f, 0.0f)));

            // Adaptive distance-based LOD scale: preserves 100% full scale close up for
            // docking corridors, attitude alignment and latching, while scaling down smoothly
            // at orbital distances so stations appear authentic in scale relative to Moon and Earth.
            const float camDist = glm::length(eye - stPos);
            if (camDist > kStationLodCullDistance) continue;
            const StationLodLevel lodLevel = calculateStationLod(camDist);

            float lodScale = 1.0f;
            if (camDist > 1.8f) {
              const float t = glm::clamp((camDist - 1.8f) / 2.7f, 0.0f, 1.0f);
              const float s = t * t * (3.0f - 2.0f * t);
              lodScale = glm::mix(1.0f, 0.22f, s);
            }

            ObjModel* siteModel = &s_stationModel;
            float stScale = 0.38f;
            glm::mat4 stModel(1.0f);
            glm::vec3 emOverride(0.0f);
            float customMetal = 0.75f;
            float customRough = 0.35f;
            // Docking-target halo. The halo follows the visual size of each
            // asset so a capsule never carries a station-sized marker.
            float dockRingScale = 0.28f;

            if (dock.id == "dock-dragon" && s_dragonModel.ready()) {
              siteModel = &s_dragonModel;
              // Dragon is 2.6 model units long. At 0.28 it was 0.73 world
              // units - 63% of Earth's 1.16-unit diameter and almost twice the
              // ISS model. 0.095 keeps it readable at 0.247 units (~21%),
              // clearly below the station while still visible in Earth orbit.
              stScale = 0.095f;
              dockRingScale = 0.12f;
              const float effScale = stScale * lodScale;
              // SpaceX Crew Dragon: stable orbital attitude holding with subtle drift
              stModel = glm::translate(glm::mat4(1.0f), stPos) *
                        glm::rotate(glm::mat4(1.0f), 0.03f * time + 0.45f, glm::vec3(0.0f, 1.0f, 0.0f)) *
                        glm::rotate(glm::mat4(1.0f), -0.15f, glm::vec3(1.0f, 0.0f, 0.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
              customMetal = 0.82f;
              customRough = 0.35f;
            } else if (dock.id == "dock-soyuz" && s_soyuzModel.ready()) {
              siteModel = &s_soyuzModel;
              // Same compressed-scale rule as Dragon: 2.8 units * 0.085 =
              // 0.238 world units, slightly shorter than the Crew Dragon and
              // well under the orbital station.
              stScale = 0.085f;
              dockRingScale = 0.11f;
              const float effScale = stScale * lodScale;
              // Soyuz MS-25: orbital velocity alignment with solar arrays perpendicular to Sol
              stModel = glm::translate(glm::mat4(1.0f), stPos) *
                        glm::rotate(glm::mat4(1.0f), 0.04f * time - 0.55f, glm::vec3(0.0f, 1.0f, 0.0f)) *
                        glm::rotate(glm::mat4(1.0f), 0.18f, glm::vec3(1.0f, 0.0f, 0.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
              customMetal = 0.70f;
              customRough = 0.42f;
            } else if (dock.id == "dock-warp-bubble" && s_warpBubbleModel.ready()) {
              siteModel = &s_warpBubbleModel;
              stScale = 0.30f;
              dockRingScale = 0.22f;
              const float effScale = stScale * lodScale;
              // Alcubierre Warp Bubble: spinning spacetime distortion field
              stModel = glm::translate(glm::mat4(1.0f), stPos) *
                        glm::rotate(glm::mat4(1.0f), 0.08f * time, glm::vec3(0.0f, 1.0f, 0.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
              customMetal = 0.60f;
              customRough = 0.20f;
              emOverride = glm::vec3(0.1f, 0.4f, 0.9f);
            } else if (dock.id == "dock-warp-tunnel") {
              stScale = 0.25f;
              dockRingScale = 0.20f;
              const float effScale = stScale * lodScale;
              // SpaceDrive Warp Tunnel (tamminen, CC BY 4.0): live differential 3D rotations
              const glm::mat4 dockBase = glm::translate(glm::mat4(1.0f), stPos) *
                                        glm::rotate(glm::mat4(1.0f), 0.05f * time, glm::vec3(0.0f, 1.0f, 0.0f));
              const glm::mat4 alignToZ = glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
              if (s_warpTunnelTubeModel.ready() && s_shipShader) {
                const glm::mat4 mTube = dockBase * alignToZ *
                                        glm::rotate(glm::mat4(1.0f), 0.30f * time, glm::vec3(0.0f, 1.0f, 0.0f)) *
                                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
                drawStationObjModel(&s_warpTunnelTubeModel, mTube, 0.90f, 0.05f, glm::vec3(0.0f), 16.5f, 0.0f);
                if (s_warpTunnelScrapModel.ready()) {
                  const glm::mat4 mScrap = dockBase * alignToZ *
                                          glm::rotate(glm::mat4(1.0f), -0.60f * time, glm::vec3(0.0f, 1.0f, 0.0f)) *
                                          glm::scale(glm::mat4(1.0f), glm::vec3(effScale * 0.96f));
                  drawStationObjModel(&s_warpTunnelScrapModel, mScrap, 0.95f, 0.20f, glm::vec3(0.145f, 0.216f, 1.0f) * 2.0f, 16.5f, 0.0f);
                }
                if (s_warpTunnelCloudModel.ready()) {
                  glEnable(GL_BLEND);
                  glBlendFunc(GL_SRC_ALPHA, GL_ONE);
                  glDepthMask(GL_FALSE);
                  const glm::mat4 mCloud = dockBase * alignToZ *
                                          glm::rotate(glm::mat4(1.0f), 1.20f * time, glm::vec3(0.0f, 1.0f, 0.0f)) *
                                          glm::scale(glm::mat4(1.0f), glm::vec3(effScale * 0.92f));
                  drawStationObjModel(&s_warpTunnelCloudModel, mCloud, 0.10f, 0.10f, glm::vec3(0.559f, 0.512f, 1.0f) * 3.0f, 16.5f, 0.0f);
                  glDisable(GL_BLEND);
                  glDepthMask(GL_TRUE);
                }
                siteModel = nullptr;  // already rendered
              } else if (s_warpTunnelModel.ready()) {
                siteModel = &s_warpTunnelModel;
                stModel = dockBase * glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
                customMetal = 0.30f;
                customRough = 0.50f;
                emOverride = glm::vec3(0.05f, 0.3f, 0.8f);
              }
            } else if (dock.id == "dock-warp-drive-vis" && s_warpDriveVisModel.ready()) {
              siteModel = &s_warpDriveVisModel;
              stScale = 0.30f;
              dockRingScale = 0.22f;
              const float effScale = stScale * lodScale;
              // Warp Drive Visualisation: spacetime grid distortion
              stModel = glm::translate(glm::mat4(1.0f), stPos) *
                        glm::rotate(glm::mat4(1.0f), 0.03f * time, glm::vec3(0.0f, 1.0f, 0.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
              customMetal = 0.20f;
              customRough = 0.60f;
              emOverride = glm::vec3(0.05f, 0.2f, 0.6f);
            } else if ((dock.id == "dock-jumpgate" || dock.id == "dock-jumpgate-sgra") && s_jumpgateModel.ready()) {
              siteModel = &s_jumpgateModel;
              stScale = 0.28f;
              dockRingScale = 0.45f;
              const float effScale = stScale * lodScale;
              // Orbital Quantum Transit Hypergate: subtle stabilizing spin and pitch
              stModel = glm::translate(glm::mat4(1.0f), stPos) *
                        glm::rotate(glm::mat4(1.0f), 0.05f * time, glm::vec3(0.0f, 0.0f, 1.0f)) *
                        glm::rotate(glm::mat4(1.0f), 0.35f, glm::vec3(0.0f, 1.0f, 0.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
              customMetal = 0.85f;
              customRough = 0.30f;
              const float gatePulse = 0.5f + 0.5f * std::sin(time * 3.5f);
              emOverride = glm::vec3(0.0f, 0.65f, 1.0f) * gatePulse;
            } else if (dock.id == "dock-webb" && s_telescopeModel.ready()) {
              // 2.2-unit model * 0.135 = 0.297 world units. The observatory
              // stays below the 0.38 ISS and the 0.35 warp core, but above
              // the 0.247 Dragon, instead of towering over the station.
              stScale = 0.135f;
              dockRingScale = 0.20f;
              const float effScale = stScale * lodScale;
              // Sunshield + bus stay sun-oriented; only the optics head slews.
              const glm::mat4 webbBase = glm::translate(glm::mat4(1.0f), stPos) *
                        glm::rotate(glm::mat4(1.0f), 0.02f * time + 0.785f, glm::vec3(0.0f, 1.0f, 0.0f)) *
                        glm::rotate(glm::mat4(1.0f), 0.25f, glm::vec3(1.0f, 0.0f, 0.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
              customMetal = 0.92f;
              customRough = 0.25f;
              if (s_telescopeMirrorModel.ready() && s_telescopeBodyModel.ready() && s_shipShader &&
                  lodLevel == StationLodLevel::LOD0_Close) {
                const glm::mat4 mBody = webbBase;
                const glm::mat4 mMirror = webbBase *
                    glm::rotate(glm::mat4(1.0f), 0.18f * std::sin(0.10f * time), glm::vec3(1.0f, 0.0f, 0.0f)) *
                    glm::rotate(glm::mat4(1.0f), 0.12f * std::sin(0.07f * time + 1.3f), glm::vec3(0.0f, 0.0f, 1.0f));
                drawStationObjModel(&s_telescopeBodyModel, mBody, customMetal, customRough, emOverride);
                drawStationObjModel(&s_telescopeMirrorModel, mMirror, customMetal, customRough, emOverride);
                siteModel = nullptr;
              } else {
                siteModel = &s_telescopeModel;
                stModel = webbBase;
              }
            } else if ((dock.id == "dock-sgra" || dock.id == "dock-m13") && s_warpCoreModel.ready()) {
              siteModel = &s_warpCoreModel;
              stScale = 0.35f;
              dockRingScale = 0.24f;
              const float effScale = stScale * lodScale;
              // Alcubierre Warp Core / Quantum Singularity Station: concentric rings rotation
              stModel = glm::translate(glm::mat4(1.0f), stPos) *
                        glm::rotate(glm::mat4(1.0f), 0.12f * time, glm::vec3(0.0f, 1.0f, 0.0f)) *
                        glm::rotate(glm::mat4(1.0f), 0.35f, glm::vec3(0.0f, 0.0f, 1.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
              const float pulse = 0.6f + 0.4f * std::sin(time * 3.5f);
              emOverride = glm::vec3(0.18f, 0.55f, 0.95f) * pulse;
              customMetal = 0.85f;
              customRough = 0.30f;
            } else if (dock.id == "dock-probe" && s_probeModel.ready()) {
              siteModel = &s_probeModel;
              // 2.98-unit relay * 0.06 = 0.179 world units: a small robotic
              // craft, clearly below the crew capsules and the observatory.
              stScale = 0.06f;
              dockRingScale = 0.14f;
              const float effScale = stScale * lodScale;
              // Deep Space Science Probe: slow attitude stabilization roll
              stModel = glm::translate(glm::mat4(1.0f), stPos) *
                        glm::rotate(glm::mat4(1.0f), 0.05f * time, glm::vec3(0.0f, 0.0f, 1.0f)) *
                        glm::rotate(glm::mat4(1.0f), -0.30f, glm::vec3(1.0f, 0.0f, 0.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
              const float blink = (std::sin(time * 6.0f) > 0.65f) ? 1.0f : 0.0f;
              emOverride = glm::vec3(0.1f, 0.85f, 0.65f) * blink;
              customMetal = 0.80f;
              customRough = 0.28f;
            } else if (dock.id == "dock-voyager" && m_voyagerRelic.ready()) {
              siteModel = &m_voyagerRelic;
              // 3.0-unit probe * 0.10 = 0.30 world units, slightly larger than the
              // 0.16 sphere it replaces. The LOD squeeze is deliberately skipped
              // here: the relic sits ~55 units out in the Kuiper belt, where the
              // curve would shrink it into a sub-pixel dot long before the player
              // arrives.
              stScale = 0.10f;
              dockRingScale = 0.18f;
              stModel = glm::translate(glm::mat4(1.0f), stPos) * ownUpToY *
                        glm::rotate(glm::mat4(1.0f), 0.04f * time, glm::vec3(0.0f, 0.0f, 1.0f)) *
                        glm::rotate(glm::mat4(1.0f), -0.35f, glm::vec3(1.0f, 0.0f, 0.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(stScale));
              // No flat emOverride here: ship.frag adds it to every pixel of the
              // mesh, so the probe's own emissive atlas carries the RTG glow.
              customMetal = 0.70f;
              customRough = 0.35f;
            } else if (dock.id == "dock-rover" && s_roverModel.ready()) {
              siteModel = &s_roverModel;
              stScale = 0.09f;
              dockRingScale = 0.14f;
              const float effScale = stScale * lodScale;
              stModel = glm::translate(glm::mat4(1.0f), stPos) * ownUpToY *
                        glm::rotate(glm::mat4(1.0f), 0.05f * time, glm::vec3(0.0f, 0.0f, 1.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
              customMetal = 0.55f;
              customRough = 0.45f;
            } else if (dock.id == "dock-colony" && s_colonyModel.ready()) {
              siteModel = &s_colonyModel;
              stScale = 0.06f;
              dockRingScale = 0.24f;
              const float effScale = stScale * lodScale;
              stModel = glm::translate(glm::mat4(1.0f), stPos) * ownUpToY *
                        glm::rotate(glm::mat4(1.0f), 0.10f * time, glm::vec3(0.0f, 0.0f, 1.0f)) *
                        glm::rotate(glm::mat4(1.0f), 0.3f, glm::vec3(1.0f, 0.0f, 0.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
              // Rim windows come from colony_emissive.bmp; a flat override would
              // paint the whole torus cyan.
              customMetal = 0.6f;
              customRough = 0.4f;
            } else if (dock.id == "dock-lander" && s_landerModel.ready()) {
              siteModel = &s_landerModel;
              stScale = 0.08f;
              dockRingScale = 0.16f;
              const float effScale = stScale * lodScale;
              stModel = glm::translate(glm::mat4(1.0f), stPos) * ownUpToY *
                        glm::rotate(glm::mat4(1.0f), 0.04f * time, glm::vec3(0.0f, 0.0f, 1.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
              customMetal = 0.7f;
              customRough = 0.35f;
            } else if (dock.id == "dock-sail" && s_sailModel.ready()) {
              siteModel = &s_sailModel;
              stScale = 0.07f;
              dockRingScale = 0.2f;
              const float effScale = stScale * lodScale;
              stModel = glm::translate(glm::mat4(1.0f), stPos) * ownUpToY *
                        glm::rotate(glm::mat4(1.0f), 0.03f * time, glm::vec3(0.0f, 0.0f, 1.0f)) *
                        glm::rotate(glm::mat4(1.0f), 0.5f, glm::vec3(1.0f, 0.0f, 0.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
              customMetal = 0.85f;
              customRough = 0.15f;
            } else if (dock.id == "dock-aurora") {
              // Aurora ring station: modular core + spinning centrifuge + SARJ wings.
              stScale = 0.045f;
              dockRingScale = 0.22f;
              const float effScale = stScale * lodScale;
              stModel = glm::translate(glm::mat4(1.0f), stPos) *
                        glm::rotate(glm::mat4(1.0f), 0.05f * time, glm::vec3(0.0f, 1.0f, 0.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
              if (s_auroraCoreModel.ready() && s_auroraRingModel.ready() &&
                  s_auroraPanelsModel.ready() && s_shipShader) {
                const glm::mat4 mCore = stModel;
                const glm::mat4 mRing = stModel *
                    glm::rotate(glm::mat4(1.0f), 0.30f * time, glm::vec3(0.0f, 0.0f, 1.0f));
                const glm::mat4 mPanels = stModel *
                    glm::rotate(glm::mat4(1.0f), 0.06f * std::sin(0.05f * time), glm::vec3(0.0f, 1.0f, 0.0f));
                drawStationObjModel(&s_auroraCoreModel, mCore, customMetal, customRough, emOverride);
                drawStationObjModel(&s_auroraRingModel, mRing, customMetal, customRough, emOverride);
                drawStationObjModel(&s_auroraPanelsModel, mPanels, customMetal, customRough, emOverride);
                siteModel = nullptr;
              } else {
                siteModel = s_auroraModel.ready() ? &s_auroraModel : &s_stationModel;
              }
            } else if ((dock.id == "dock-gw170817" || dock.id == "dock-at2019qiz" ||
                        dock.id == "dock-m16" || dock.id == "dock-m1") &&
                       s_deepSentinelModel.ready()) {
              siteModel = &s_deepSentinelModel;
              stScale = 0.22f;
              dockRingScale = 0.28f;
              const float effScale = stScale * lodScale;
              stModel = glm::translate(glm::mat4(1.0f), stPos) *
                        glm::rotate(glm::mat4(1.0f), 0.04f * time, glm::vec3(0.0f, 1.0f, 0.0f)) *
                        glm::rotate(glm::mat4(1.0f), 0.22f, glm::vec3(1.0f, 0.0f, 0.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
              customMetal = 0.84f;
              customRough = 0.28f;
              const float pulse = 0.65f + 0.35f * std::sin(time * 2.8f);
              emOverride = glm::vec3(0.08f, 0.72f, 0.96f) * pulse;
            } else {
              // Standard orbital space station (ISS): modular hierarchy when
              // available (core + spinning centrifuge ring + SARJ solar wings),
              // seamless fallback to the monolithic mesh.
              stScale = 0.38f;
              const float effScale = stScale * lodScale;
              stModel = glm::translate(glm::mat4(1.0f), stPos) *
                        glm::rotate(glm::mat4(1.0f), 0.08f * time, glm::vec3(0.0f, 1.0f, 0.0f)) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(effScale));
              if (s_stationCoreModel.ready() && s_stationRingModel.ready() &&
                  s_stationPanelsModel.ready() && s_shipShader) {
                const glm::mat4 mCore = stModel;
                const glm::mat4 mRing = stModel *
                    glm::rotate(glm::mat4(1.0f), 0.30f * time, glm::vec3(0.0f, 0.0f, 1.0f));
                // Smooth orbital sun-tracking (small SARJ slew, no per-frame sun lookup)
                const float panelSunAngle = 0.06f * std::sin(0.05f * time);
                const glm::mat4 mPanels = stModel *
                    glm::rotate(glm::mat4(1.0f), panelSunAngle, glm::vec3(0.0f, 1.0f, 0.0f));
                drawStationObjModel(&s_stationCoreModel, mCore, customMetal, customRough, emOverride);
                drawStationObjModel(&s_stationRingModel, mRing, customMetal, customRough, emOverride);
                drawStationObjModel(&s_stationPanelsModel, mPanels, customMetal, customRough, emOverride);
                siteModel = nullptr;  // already rendered
              } else {
                siteModel = &s_stationModel;
              }
            }

            if (siteModel && siteModel->ready() && s_shipShader) {
              drawStationObjModel(siteModel, stModel, customMetal, customRough, emOverride);
            } else if (!siteModel) {
              // Model was drawn directly by custom multi-pass block above
            } else {
              // Procedural fallback
              glm::mat4 coreModel = glm::translate(glm::mat4(1.0f), stPos) * glm::scale(glm::mat4(1.0f), glm::vec3(0.22f, 0.95f, 0.22f));
              m_planetShader->bind();
              m_planetShader->setUniformMat4f("u_MVP", mvp);
              m_planetShader->setUniformMat4f("u_Model", coreModel);
              m_planetShader->setUniform1i("u_Type", 2);
              m_planetShader->setUniform1i("u_Body", 0);
              m_planetShader->setUniform1f("u_Seed", 123.0f);
              m_planetShader->setUniform3f("u_ColA", 0.38f, 0.42f, 0.48f);
              m_planetShader->setUniform3f("u_ColB", 0.16f, 0.19f, 0.24f);
              m_planetShader->setUniform1f("u_Radius", 0.95f);
              m_planetShader->setUniform1f("u_Spot", 0.0f);
              m_planetShader->setUniform1f("u_Clouds", 0.0f);
              m_planetShader->setUniform1f("u_SpinAngle", 0.0f);
              m_planetShader->setUniform1i("u_MoonOccN", 0);
              m_planetShader->setUniform1i("u_RingOn", 0);
              m_sphere.draw();
              m_planetShader->unbind();
            }

            // === Batch A2 & Issue #65: 3D Holographic Corridor Gates, IDA-2 Collar & Strobes ===
            glm::mat4 rotM(1.0f);
            float portDistance = 0.40f;
            if (dock.id == "dock-dragon") {
              portDistance = 0.16f;
              rotM = glm::rotate(glm::mat4(1.0f), 0.03f * time + 0.45f, glm::vec3(0.0f, 1.0f, 0.0f)) *
                     glm::rotate(glm::mat4(1.0f), -0.15f, glm::vec3(1.0f, 0.0f, 0.0f));
            } else if (dock.id == "dock-soyuz") {
              portDistance = 0.16f;
              rotM = glm::rotate(glm::mat4(1.0f), 0.04f * time - 0.55f, glm::vec3(0.0f, 1.0f, 0.0f)) *
                     glm::rotate(glm::mat4(1.0f), 0.18f, glm::vec3(1.0f, 0.0f, 0.0f));
            } else if (dock.id == "dock-warp-bubble") {
              portDistance = 0.32f;
              rotM = glm::rotate(glm::mat4(1.0f), 0.08f * time, glm::vec3(0.0f, 1.0f, 0.0f));
            } else if (dock.id == "dock-warp-tunnel") {
              portDistance = 0.30f;
              rotM = glm::rotate(glm::mat4(1.0f), 0.05f * time, glm::vec3(0.0f, 1.0f, 0.0f));
            } else if (dock.id == "dock-webb") {
              portDistance = 0.28f;
              rotM = glm::rotate(glm::mat4(1.0f), 0.02f * time + 0.785f, glm::vec3(0.0f, 1.0f, 0.0f)) *
                     glm::rotate(glm::mat4(1.0f), 0.25f, glm::vec3(1.0f, 0.0f, 0.0f));
            } else if (dock.id == "dock-probe") {
              portDistance = 0.18f;
              rotM = glm::rotate(glm::mat4(1.0f), 0.05f * time, glm::vec3(0.0f, 0.0f, 1.0f)) *
                     glm::rotate(glm::mat4(1.0f), -0.30f, glm::vec3(1.0f, 0.0f, 0.0f));
            } else if (dock.id == "dock-sgra" || dock.id == "dock-m13") {
              portDistance = 0.42f;
              rotM = glm::rotate(glm::mat4(1.0f), 0.12f * time, glm::vec3(0.0f, 1.0f, 0.0f)) *
                     glm::rotate(glm::mat4(1.0f), 0.35f, glm::vec3(0.0f, 0.0f, 1.0f));
            } else {
              portDistance = 0.40f;
              rotM = glm::rotate(glm::mat4(1.0f), 0.08f * time, glm::vec3(0.0f, 1.0f, 0.0f));
            }

            const glm::vec3 portNorm = glm::vec3(rotM * glm::vec4(0.0f, 0.0f, 1.0f, 0.0f));
            const glm::vec3 portPos = stPos + portNorm * portDistance;

            const bool isActiveDock = (dock.id == warpdrive::activeDockIdVisual() ||
                                       (warpdrive::activeDockIdVisual().empty() && warpdrive::dockShipDistVisual() < 4.5f));
            const bool isDocked = (isActiveDock && warpdrive::isDockedVisual());
            const int animPhase = isActiveDock ? warpdrive::dockAnimPhaseVisual() : 0;

            // Align RingMesh normal (+Y) to port normal (+Z in rotM)
            const glm::mat4 ringAlign = rotM * glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));

            m_ringShader->bind();
            m_ringShader->setUniformMat4f("u_MVP", mvp);
            m_ringShader->setUniform1f("u_Seed", 42.0f);
            m_ringShader->setUniform1f("u_Time", time);
            m_ringShader->setUniform1f("u_PlanetR", 0.0f);

            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

            // 1. 3D Holographic Corridor Gates along approach corridor
            if (isActiveDock && warpdrive::dockingVisualActive() && warpdrive::dockShipDistVisual() < 6.0f) {
              for (int k = 0; k < 4; ++k) {
                const float gateD = docking::kCorridorGateDistances[k];
                const glm::vec3 gatePos = portPos + portNorm * gateD;
                const float gateScale = dockRingScale * (1.15f + 0.32f * static_cast<float>(k + 1));
                const bool passed = docking::isGatePassed(warpdrive::dockProjDistVisual(), gateD);

                glm::vec3 gateCol;
                if (passed) {
                  // Confirmed gate passage: emerald green feedback
                  gateCol = glm::vec3(0.25f, 1.0f, 0.45f) * (isDocked ? 0.35f : 0.95f);
                } else {
                  // Forward gate: pulsing cyan guidance
                  const float pulse = 0.80f + 0.20f * std::sin(time * 5.0f - static_cast<float>(k) * 1.4f);
                  gateCol = glm::vec3(0.18f, 0.78f, 1.0f) * pulse * (isDocked ? 0.25f : 0.85f);
                }

                glm::mat4 gateModel = glm::translate(glm::mat4(1.0f), gatePos) *
                                      ringAlign *
                                      glm::scale(glm::mat4(1.0f), glm::vec3(gateScale));
                m_ringShader->setUniformMat4f("u_Model", gateModel);
                m_ringShader->setUniform3f("u_Center", gatePos.x, gatePos.y, gatePos.z);
                m_ringShader->setUniform3f("u_ColA", gateCol.x, gateCol.y, gateCol.z);
                m_saturnRing.draw();
              }
            }

            // 2. Main Port Collar Ring
            glm::vec3 collarCol = (isDocked || animPhase == 2 || animPhase == 3)
                                      ? glm::vec3(0.25f, 1.0f, 0.45f)
                                      : glm::vec3(0.20f, 0.85f, 1.0f);
            glm::mat4 dockRingModel = glm::translate(glm::mat4(1.0f), portPos) *
                                      ringAlign *
                                      glm::scale(glm::mat4(1.0f), glm::vec3(dockRingScale));
            m_ringShader->setUniformMat4f("u_Model", dockRingModel);
            m_ringShader->setUniform3f("u_Center", portPos.x, portPos.y, portPos.z);
            m_ringShader->setUniform3f("u_ColA", collarCol.x, collarCol.y, collarCol.z);
            m_saturnRing.draw();

            m_ringShader->unbind();
            glDisable(GL_BLEND);

            // 3. 3D Mechanical Latching: IDA-2 / NDS Guide Petals & Alignment Strobes
            if (isActiveDock && (warpdrive::dockingVisualActive() || isDocked)) {
              float petalAngleDeg = 18.0f; // Splayed outward during approach
              if (animPhase == 2) {
                // Soft capture latching: smoothly swings inward to 0 deg
                petalAngleDeg = 18.0f * std::clamp(warpdrive::rcsVisualTimer() / 0.8f, 0.0f, 1.0f);
              } else if (animPhase == 3 || isDocked) {
                petalAngleDeg = 0.0f; // Fully latched & locked
              }

              const float collarR = dockRingScale * 0.65f;
              m_planetShader->bind();
              m_planetShader->setUniformMat4f("u_MVP", mvp);
              m_planetShader->setUniform1i("u_Type", 2);
              m_planetShader->setUniform1i("u_Body", 0);
              m_planetShader->setUniform1f("u_Seed", 77.0f);
              m_planetShader->setUniform3f("u_ColA", 0.60f, 0.65f, 0.72f);
              m_planetShader->setUniform3f("u_ColB", 0.32f, 0.36f, 0.42f);
              m_planetShader->setUniform1f("u_Radius", 0.95f);
              m_planetShader->setUniform1f("u_Spot", 0.0f);
              m_planetShader->setUniform1f("u_Clouds", 0.0f);
              m_planetShader->setUniform1f("u_SpinAngle", 0.0f);
              m_planetShader->setUniform1i("u_MoonOccN", 0);
              m_planetShader->setUniform1i("u_RingOn", 0);

              for (int pIdx = 0; pIdx < 3; ++pIdx) {
                const float th = static_cast<float>(pIdx) * 2.0943951f; // 120 deg
                const glm::vec3 localBase(collarR * std::cos(th), collarR * std::sin(th), 0.0f);
                const glm::vec3 worldBase = portPos + glm::vec3(rotM * glm::vec4(localBase, 0.0f));

                glm::mat4 petalMat = glm::translate(glm::mat4(1.0f), worldBase) *
                                     rotM *
                                     glm::rotate(glm::mat4(1.0f), th, glm::vec3(0.0f, 0.0f, 1.0f)) *
                                     glm::rotate(glm::mat4(1.0f), glm::radians(petalAngleDeg), glm::vec3(0.0f, 1.0f, 0.0f)) *
                                     glm::scale(glm::mat4(1.0f), glm::vec3(dockRingScale * 0.12f, dockRingScale * 0.28f, dockRingScale * 0.04f));
                m_planetShader->setUniformMat4f("u_Model", petalMat);
                m_sphere.draw();
              }

              // 4. Laser Alignment Strobe Beacons at 45, 135, 225, 315 deg
              const float strobeR = collarR * 1.18f;
              const bool strobeFlash = (std::fmod(time, 0.30f) < 0.15f);
              const glm::vec3 strobeCol = (isDocked || animPhase == 2 || animPhase == 3)
                                              ? glm::vec3(0.20f, 1.0f, 0.40f)
                                              : (strobeFlash ? glm::vec3(1.0f, 0.85f, 0.25f) : glm::vec3(0.20f, 0.85f, 1.0f));

              m_planetShader->setUniform1i("u_Type", 0);
              m_planetShader->setUniform1i("u_Body", 1);
              m_planetShader->setUniform3f("u_ColA", strobeCol.x, strobeCol.y, strobeCol.z);
              m_planetShader->setUniform3f("u_ColB", strobeCol.x * 1.5f, strobeCol.y * 1.5f, strobeCol.z * 1.5f);

              for (int sIdx = 0; sIdx < 4; ++sIdx) {
                const float sTh = glm::radians(45.0f + static_cast<float>(sIdx) * 90.0f);
                const glm::vec3 localStrobe(strobeR * std::cos(sTh), strobeR * std::sin(sTh), 0.01f);
                const glm::vec3 worldStrobe = portPos + glm::vec3(rotM * glm::vec4(localStrobe, 0.0f));
                glm::mat4 strobeMat = glm::translate(glm::mat4(1.0f), worldStrobe) *
                                      glm::scale(glm::mat4(1.0f), glm::vec3(0.016f));
                m_planetShader->setUniformMat4f("u_Model", strobeMat);
                m_sphere.draw();
              }
              m_planetShader->unbind();
            }
          }

          // === v5.1.0: 3D Flying Autonomous Surface Recon Drone & Anomaly Waypoints ===
          if (warpdrive::g_reconVisual.active &&
              (s_reconDroneModel.ready() || s_probeModel.ready()) && m_planetShader) {
            const auto& rv = warpdrive::g_reconVisual;
            glm::vec3 targetCenter(0.0f);
            float targetR = 0.0f;
            bool bodyMatch = false;
            for (const auto& b : m_lastBodies) {
              if (b.def && b.def->id == rv.bodyId) {
                targetCenter = glm::vec3(static_cast<float>(b.pos.x),
                                         static_cast<float>(b.pos.y),
                                         static_cast<float>(b.pos.z));
                targetR = std::max(b.def->radius, 0.04f);
                bodyMatch = true;
                break;
              }
            }
            if (!bodyMatch && rv.bodyId == "hercules-b" && m_currentStation && m_currentStation->id == "m13") {
              for (const auto& site : m_colonySites) {
                if (site.id == "hercules-b") {
                  targetCenter = glm::vec3(static_cast<float>(site.pos.x),
                                           static_cast<float>(site.pos.y),
                                           static_cast<float>(site.pos.z));
                  targetR = std::max(site.radius, 0.04f);
                  bodyMatch = true;
                  break;
                }
              }
            }
            if (bodyMatch) {
              const ColonySurfaceFrame frame = colonySurfaceFrame(rv.bodyId);
              const glm::vec3 anchor(frame.anchor[0], frame.anchor[1], frame.anchor[2]);
              const glm::vec3 tangentU(frame.tangentU[0], frame.tangentU[1], frame.tangentU[2]);
              const glm::vec3 tangentV(frame.tangentV[0], frame.tangentV[1], frame.tangentV[2]);
              const float kmToRad = 0.028f;
              auto surfacePoint = [&](float xKm, float zKm, float altM) {
                const glm::vec3 tangent = tangentU * (xKm * kmToRad) + tangentV * (zKm * kmToRad);
                const float angle = glm::length(tangent);
                const glm::vec3 dir = (angle > 1e-6f)
                    ? glm::normalize(anchor * std::cos(angle) + (tangent / angle) * std::sin(angle))
                    : anchor;
                const float altOffset = (altM / 1000.0f) * targetR * 0.14f + targetR * 0.012f;
                return targetCenter + dir * (targetR + altOffset);
              };

              const glm::vec3 droneWorld = surfacePoint(rv.posXKm, rv.posZKm, rv.altitudeM);
              const glm::vec3 radialUp = glm::normalize(droneWorld - targetCenter);
              glm::vec3 basisX = glm::normalize(glm::cross(tangentV, radialUp));
              glm::vec3 basisZ = glm::normalize(glm::cross(radialUp, basisX));
              glm::mat4 droneRot(1.0f);
              droneRot[0] = glm::vec4(basisX, 0.0f);
              droneRot[1] = glm::vec4(radialUp, 0.0f);
              droneRot[2] = glm::vec4(basisZ, 0.0f);
              const float droneScale = targetR * 0.026f;
              const glm::mat4 droneM =
                  glm::translate(glm::mat4(1.0f), droneWorld) *
                  droneRot *
                  glm::rotate(glm::mat4(1.0f), glm::radians(-rv.headingDeg), glm::vec3(0.0f, 1.0f, 0.0f)) *
                  glm::scale(glm::mat4(1.0f), glm::vec3(droneScale));
              ObjModel& droneModel = s_reconDroneModel.ready() ? s_reconDroneModel : s_probeModel;
              drawStationObjModel(&droneModel, droneM, 0.85f, 0.25f,
                                  glm::vec3(0.08f, 0.72f, 0.95f), 16.0f, 0.0f);

              // Render glowing waypoint beacons at 10 km perimeter anomalies
              m_planetShader->bind();
              m_planetShader->setUniformMat4f("u_MVP", mvp);
              m_planetShader->setUniform1i("u_Type", 0);
              m_planetShader->setUniform1i("u_Body", 1);
              m_planetShader->setUniform1f("u_Time", time);
              m_planetShader->setUniform1f("u_Exposure", m_exposure);
              m_planetShader->setUniform3f("u_CamPos", eye.x, eye.y, eye.z);
              const float pulse = 0.75f + 0.25f * std::sin(time * 5.0f);
              const size_t nAnom = rv.anomXZ.size() / 2;
              for (size_t ai = 0; ai < nAnom; ++ai) {
                const bool scanned = (ai < rv.anomScanned.size()) ? rv.anomScanned[ai] : false;
                const glm::vec3 ap = surfacePoint(rv.anomXZ[ai * 2], rv.anomXZ[ai * 2 + 1], 18.0f);
                const glm::vec3 col = scanned ? glm::vec3(0.20f, 0.95f, 0.58f)
                                              : glm::vec3(1.00f, 0.72f, 0.18f) * pulse;
                m_planetShader->setUniform3f("u_ColA", col.x, col.y, col.z);
                m_planetShader->setUniform3f("u_ColB", col.x * 1.4f, col.y * 1.4f, col.z * 1.4f);
                glm::mat4 bm = glm::translate(glm::mat4(1.0f), ap) *
                               glm::scale(glm::mat4(1.0f), glm::vec3(targetR * 0.014f));
                m_planetShader->setUniformMat4f("u_Model", bm);
                m_sphere.draw();
              }
              m_planetShader->unbind();
            }
          }

          // === Colony surface infrastructure ===
          // Buildings are grouped into functional districts around a central
          // landing/civic anchor with Z-up local contact grounding (#272) and
          // close-range powerline links. Roads branch from each district hub.
          auto colonyAsset = [&](const std::string& key) -> ObjModel* {
            for (int i = 0; i < colonyAssetModelCount; ++i)
              if (key == kColonyAssets[i].key) return &s_colonyAssetModels[i];
            return nullptr;
          };
          for (const auto& site : m_colonySites) {
            if (!m_currentStation || site.stationId != m_currentStation->id) continue;
            const int stage = colonyStage(m_colonyStages, site.id);
            if (stage <= 0) continue;

            const glm::vec3 planetPos(static_cast<float>(site.pos.x),
                                      static_cast<float>(site.pos.y),
                                      static_cast<float>(site.pos.z));
            const float planetRadius = std::max(static_cast<float>(site.radius), 0.02f);
            const ColonySurfaceFrame frame = colonySurfaceFrame(site.id);
            const glm::vec3 anchor(frame.anchor[0], frame.anchor[1], frame.anchor[2]);
            const auto& layout = colonySurfaceLayout(site.id, stage);
            auto surfaceDir = [&](float theta, float phi) {
              float direction[3] = {};
              colonySurfaceDirection(frame, theta, phi, direction);
              return glm::vec3(direction[0], direction[1], direction[2]);
            };

            const std::string roadKey = site.id + ":" + std::to_string(stage);
            auto& roadMesh = m_colonyRoadMeshes[roadKey];
            if (!roadMesh && !layout.empty()) {
              roadMesh = std::make_unique<LineMesh>();
              std::vector<glm::vec3> roadVertices;
              std::vector<unsigned int> roadIndices;
              std::array<bool, static_cast<size_t>(ColonyDistrict::Count)> hasHub{};
              auto addRoad = [&](const glm::vec3& from, const glm::vec3& to) {
                constexpr int kSegments = 10;
                const unsigned int base = static_cast<unsigned int>(roadVertices.size());
                for (int i = 0; i <= kSegments; ++i) {
                  const float t = static_cast<float>(i) / kSegments;
                  // Store unit-sphere local points so orbital planet motion tracks via u_Model.
                  roadVertices.push_back(glm::normalize(glm::mix(from, to, t)));
                  if (i < kSegments) {
                    roadIndices.push_back(base + i);
                    roadIndices.push_back(base + i + 1);
                  }
                }
              };
              for (const auto& placement : layout) {
                const glm::vec3 direction = surfaceDir(placement.theta, placement.phi);
                const size_t district = static_cast<size_t>(placement.district);
                if (!hasHub[district]) {
                  hasHub[district] = true;
                  addRoad(anchor, direction);
                }
              }
              roadMesh->setGeometry(roadVertices, roadIndices);
            }
            if (m_linesShader && roadMesh && !layout.empty()) {
              const glm::mat4 roadModel =
                  glm::translate(glm::mat4(1.0f), planetPos) *
                  glm::scale(glm::mat4(1.0f), glm::vec3(planetRadius + 0.0015f));
              m_linesShader->bind();
              m_linesShader->setUniformMat4f("u_MVP", mvp);
              m_linesShader->setUniformMat4f("u_Model", roadModel);
              m_linesShader->setUniform3f("u_LineColor", 0.30f, 0.32f, 0.35f);
              glLineWidth(1.6f);
              roadMesh->drawLines();
              glLineWidth(1.0f);
              m_linesShader->unbind();
            }

            bool hasPowerGrid = false;
            for (const auto& placement : layout)
              if (std::string(placement.asset) == "powerline") { hasPowerGrid = true; break; }
            auto isPowerSource = [](const char* key) {
              const std::string s(key);
              return s == "nuclear" || s == "thermal" || s == "hydro" ||
                     s == "diesel" || s == "inverter" || s == "solar" ||
                     s == "wind";
            };
            std::vector<std::pair<glm::vec3, glm::vec3>> powerSources;

            for (const auto& placement : layout) {
              ObjModel* model = colonyAsset(placement.asset);
              const ColonyAssetSpec* spec = colonyAssetSpec(placement.asset);
              if (!model || !model->ready() || !spec) continue;
              const float worldSize = planetRadius * spec->footprint;
              const glm::vec3 dir = surfaceDir(placement.theta, placement.phi);
              const glm::vec3 foot = planetPos + dir * (planetRadius - worldSize * 0.05f);
              const glm::vec3 lightDir = site.stationId == "sol"
                  ? glm::normalize(-planetPos) : dir;
              if (isPowerSource(placement.asset) && powerSources.size() < 3)
                powerSources.emplace_back(foot, dir);

              const float camDist = glm::length(eye - foot);
              if (camDist > 24.0f) continue;
              float lodScale = 1.0f;
              if (camDist > 1.8f) {
                const float t = glm::clamp((camDist - 1.8f) / 6.0f, 0.0f, 1.0f);
                lodScale = glm::mix(1.0f, 0.42f, t * t * (3.0f - 2.0f * t));
              }
              const float eff = (worldSize / spec->modelLength) * lodScale;

              const glm::vec3 localUp = std::abs(dir.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f)
                                                              : glm::vec3(1.0f, 0.0f, 0.0f);
              const glm::vec3 bx = glm::normalize(glm::cross(dir, localUp));
              const glm::vec3 by = glm::cross(dir, bx);
              glm::mat4 align(1.0f);
              align[0] = glm::vec4(bx, 0.0f);
              align[1] = glm::vec4(by, 0.0f);
              align[2] = glm::vec4(dir, 0.0f);

              const glm::mat4 m = glm::translate(glm::mat4(1.0f), foot) * align *
                                  glm::rotate(glm::mat4(1.0f), placement.heading,
                                              glm::vec3(0.0f, 0.0f, 1.0f)) *
                                  glm::scale(glm::mat4(1.0f), glm::vec3(eff));
              drawStationObjModel(model, m, 0.62f, 0.42f, glm::vec3(0.0f),
                                  8.0f, 1.0f, lightDir, 1.0f);
            }

            ObjModel* powerline = colonyAsset("powerline");
            const ColonyAssetSpec* lineSpec = colonyAssetSpec("powerline");
            if (hasPowerGrid && powerline && powerline->ready() && lineSpec) {
              const float lineWorldSize = planetRadius * lineSpec->footprint;
              const glm::vec3 centerFoot =
                  planetPos + anchor * (planetRadius - lineWorldSize * 0.05f);
              for (const auto& source : powerSources) {
                const glm::vec3 sourceDir = glm::normalize(source.first - planetPos);
                const glm::vec3 midDir = glm::normalize(sourceDir + anchor);
                glm::vec3 forward = anchor - sourceDir * glm::dot(anchor, sourceDir);
                if (glm::length(forward) < 1e-5f) continue;
                forward = glm::normalize(forward);
                const glm::vec3 side = glm::normalize(glm::cross(midDir, forward));
                const glm::vec3 midFoot =
                    planetPos + midDir * (planetRadius + 0.002f);
                if (glm::length(eye - midFoot) > 0.32f) continue;
                const float span = glm::distance(centerFoot, source.first);
                if (span < lineWorldSize * 0.35f) continue;
                const float eff = span / lineSpec->modelLength;
                glm::mat4 align(1.0f);
                align[0] = glm::vec4(forward, 0.0f);
                align[1] = glm::vec4(side, 0.0f);
                align[2] = glm::vec4(midDir, 0.0f);
                const glm::mat4 lineModel =
                    glm::translate(glm::mat4(1.0f), midFoot) * align *
                    glm::scale(glm::mat4(1.0f), glm::vec3(eff));
                const glm::vec3 lightDir = site.stationId == "sol"
                    ? glm::normalize(-planetPos) : midDir;
                drawStationObjModel(powerline, lineModel, 0.62f, 0.42f,
                                    glm::vec3(0.0f), 8.0f, 1.0f, lightDir, 1.0f);
              }
            }
          }

          // === v5.2.0: Deep Space Emergent Events (SOS beacons, rogue asteroids, relic probes) ===
          if (!warpdrive::g_spaceEventVisuals.empty() && m_planetShader) {
            for (const auto& ev : warpdrive::g_spaceEventVisuals) {
              const glm::vec3 evPos(ev.x, ev.y, ev.z);
              const float spinAng = time * (0.45f + 0.15f * static_cast<float>(ev.seed % 5u));
              if (ev.type == 1 && s_asteroidModels[0].ready()) {
                // Rogue asteroid: tumbling rocky mass with threat flare
                ObjModel& am = s_asteroidModels[ev.seed % 3u];
                const glm::mat4 astMat =
                    glm::translate(glm::mat4(1.0f), evPos) *
                    glm::rotate(glm::mat4(1.0f), spinAng, glm::vec3(0.55f, 0.80f, 0.25f)) *
                    glm::scale(glm::mat4(1.0f), glm::vec3(0.32f));
                drawStationObjModel(&am, astMat, 0.20f, 0.85f,
                                    glm::vec3(1.0f, 0.35f, 0.12f),
                                    2.5f + 4.0f * ev.progressRatio, 0.0f);
              } else if (ev.type == 2 && (s_relicProbeModel.ready() || s_deepSentinelModel.ready() || s_probeModel.ready())) {
                // Relic Probe: dedicated exotic monolith artifact when present (fallback to sentinel / probe)
                ObjModel& relicMesh = s_relicProbeModel.ready() ? s_relicProbeModel
                                    : (s_deepSentinelModel.ready() ? s_deepSentinelModel : s_probeModel);
                const float sc = s_relicProbeModel.ready() ? 0.145f
                               : (s_deepSentinelModel.ready() ? 0.095f : 0.20f);
                const glm::mat4 prMat =
                    glm::translate(glm::mat4(1.0f), evPos) *
                    glm::rotate(glm::mat4(1.0f), spinAng * 0.5f, glm::vec3(0.2f, 1.0f, 0.1f)) *
                    glm::scale(glm::mat4(1.0f), glm::vec3(sc));
                drawStationObjModel(&relicMesh, prMat, 0.84f, 0.26f,
                                    glm::vec3(0.22f, 0.94f, 0.88f), 8.5f, 0.0f);
              } else if (s_sosBeaconModel.ready() || s_probeModel.ready()) {
                // SOS Beacon: dedicated Forma->Blender hybrid buoy when present
                ObjModel& sosMesh = s_sosBeaconModel.ready() ? s_sosBeaconModel : s_probeModel;
                const float sc = s_sosBeaconModel.ready() ? 0.16f : 0.14f;
                const glm::vec3 tint(1.0f, 0.42f, 0.22f);
                const glm::mat4 prMat =
                    glm::translate(glm::mat4(1.0f), evPos) *
                    glm::rotate(glm::mat4(1.0f), spinAng * 0.6f, glm::vec3(0.2f, 1.0f, 0.1f)) *
                    glm::scale(glm::mat4(1.0f), glm::vec3(sc));
                drawStationObjModel(&sosMesh, prMat, 0.82f, 0.28f, tint, 8.0f, 0.0f);
              }

              // Pulsing tactical locator core glow
              const float pulse = 0.65f + 0.35f * std::sin(time * (ev.type == 0 ? 7.0f : 3.5f));
              const glm::vec3 col =
                  (ev.type == 0) ? glm::vec3(1.0f, 0.28f, 0.18f) * pulse
                                 : ((ev.type == 1) ? glm::vec3(1.0f, 0.58f, 0.15f) * pulse
                                                   : glm::vec3(0.25f, 0.95f, 0.78f) * pulse);
              m_planetShader->bind();
              m_planetShader->setUniformMat4f("u_MVP", mvp);
              m_planetShader->setUniform1i("u_Type", 0);
              m_planetShader->setUniform1i("u_Body", 1);
              m_planetShader->setUniform1f("u_Time", time);
              m_planetShader->setUniform1f("u_Exposure", m_exposure);
              m_planetShader->setUniform3f("u_CamPos", eye.x, eye.y, eye.z);
              m_planetShader->setUniform3f("u_ColA", col.x, col.y, col.z);
              m_planetShader->setUniform3f("u_ColB", col.x * 1.5f, col.y * 1.5f, col.z * 1.5f);
              const float beaconR = 0.09f + 0.04f * ev.progressRatio;
              const glm::mat4 bm = glm::translate(glm::mat4(1.0f), evPos + glm::vec3(0.0f, 0.32f, 0.0f)) *
                                   glm::scale(glm::mat4(1.0f), glm::vec3(beaconR));
              m_planetShader->setUniformMat4f("u_Model", bm);
              m_sphere.draw();
              m_planetShader->unbind();
            }
          }
        } // end if (warpdrive::dockSitesVisible())

        // Pass 3: Exterior Ship Effects & Asteroid Hazard (when shipVisible is true)
        if (warpdrive::shipVisible()) {
          // 3D Asteroid Barrage during warp travel hazard (reuses shared s_asteroidModels)
          const float astFieldK = warpdrive::astK();
          if (astFieldK > 0.01f && s_asteroidModels[0].ready() && s_shipShader) {
            const float lane = warpdrive::astLane();
            s_shipShader->bind();
            s_shipShader->setUniformMat4f("u_MVP", mvp);
            s_shipShader->setUniform3f("u_CamPos", eye);
            s_shipShader->setUniform3f("u_KeyDir", 0.0f, 0.5f, -1.0f);
            s_shipShader->setUniform3f("u_KeyColor", 1.8f, 1.6f, 1.4f);
            s_shipShader->setUniform1i("u_Env", 0);
            s_shipShader->setUniform1f("u_EnvMaxLod", 9.0f);
            s_shipShader->setUniform1f("u_ReflK", 0.0f);
            s_shipShader->setUniform3f("u_InvScale", 1.0f, 1.0f, 1.0f);
            s_shipShader->setUniform1i("u_FlatNormal", 0);
            s_shipShader->setUniform1f("u_RingSpin", 0.0f);
            s_shipShader->setUniform1i("u_SkinOn", 0);
            s_shipShader->setUniform3f("u_BaseColor", glm::vec3(0.6f, 0.58f, 0.55f));
            s_shipShader->setUniform1f("u_StationPbr", 1.0f);
            s_shipShader->setUniform1f("u_EntryPlasma", 0.0f);
            s_shipShader->setUniform1f("u_Metal", 0.20f);
            s_shipShader->setUniform1f("u_Rough", 0.85f);
            s_shipShader->setUniform1i("u_EmissiveOn", 0);

            for (int k = 0; k < 4; ++k) {
              const float zOff = -6.0f + 14.0f * std::fmod(time * 3.5f + k * 0.25f, 1.0f);
              const float xOff = (k % 2 == 0 ? -1.0f : 1.0f) * (0.8f + 0.5f * k) - lane * 0.6f;
              const float yOff = ((k / 2) % 2 == 0 ? 0.35f : -0.35f);

              glm::mat4 astMat = shipModel *
                                 glm::translate(glm::mat4(1.0f), glm::vec3(xOff, yOff, zOff)) *
                                 glm::rotate(glm::mat4(1.0f), time * (1.5f + k), glm::vec3(0.5f, 0.8f, 0.3f)) *
                                 glm::scale(glm::mat4(1.0f), glm::vec3(0.25f * astFieldK));

              s_shipShader->setUniformMat4f("u_Model", astMat);
              s_shipShader->setUniformMat4f("u_ShipInv", glm::inverse(astMat));

              ObjModel& am = s_asteroidModels[k % 3];
              const bool texOn = am.textured();
              s_shipShader->setUniform1i("u_TexOn", texOn ? 1 : 0);
              if (texOn) {
                s_shipShader->setUniform1i("u_Albedo", 1);
                s_shipShader->setUniform1i("u_NormalTex", 2);
                s_shipShader->setUniform1i("u_RoughTex", 3);
                s_shipShader->setUniform1i("u_MetalTex", 4);
                am.bindTextures(1);
              }
              am.draw();
              if (texOn) glActiveTexture(GL_TEXTURE0);
            }
            s_shipShader->unbind();
          }
        // Трейл + движок: без depth, аддитивно поверх корпуса.
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        // v3.9.0: варп-кокон — эллипсоидный ореол из бегущих струй,
        // носовой веер, кормовой хвост и хризалидная оболочка.
        // Аура видна ТОЛЬКО при движении с варп-искажением (warpVis > 0.1f)
        // И при активной тяге (thruster > 0.05f) — не на холостом ходу.
        const float thr0 = warpdrive::thruster();
        if (warpVis > 0.1f && thr0 > 0.05f) {
          const float warpAuraFade = glm::smoothstep(0.01f, 0.20f, warpVis);
          const float thr = thr0 * (1.0f + 0.3f * warpdrive::fuelAccel());
          const float driftK = 1.1f + 5.5f * warpVis + 1.2f * thr;
          const float elongK = 1.0f + 0.35f * warpVis + 0.05f * thr;
          const float energyK = warpAuraFade * (0.30f + 0.75f * warpVis + 0.10f * thr);
          const glm::vec3 cyanCol = kTrailBase[pal] * glm::vec3(2.6f, 2.4f, 2.2f);
          const glm::vec3 redCol = glm::vec3(1.55f, 0.40f, 0.16f) *
                                   (0.8f + 0.8f * thr + 0.9f * warpVis);
          m_trailShader->bind();
          m_trailShader->setUniformMat4f("u_MVP", mvp);
          m_trailShader->setUniformMat4f("u_Model", shipModel);
          m_trailShader->setUniform1f("u_Time", time);
          m_trailShader->setUniform1f("u_Drift", driftK);
          m_trailShader->setUniform1f("u_Elong", elongK);
          m_trailShader->setUniform1f("u_Energy", energyK);
          m_trailShader->setUniform3f("u_CyanCol", cyanCol.x, cyanCol.y,
                                      cyanCol.z);
          m_trailShader->setUniform3f("u_RedCol", redCol.x, redCol.y, redCol.z);
          {
            // v4.0: камера в shell-local для френеля хризалидной оболочки.
            const glm::vec4 camSh =
                glm::inverse(static_cast<glm::mat4>(shipModel)) *
                glm::vec4(eye, 1.0f);
            m_trailShader->setUniform3f("u_CamShell", camSh.x, camSh.y, camSh.z);
          }
          m_trailShader->setUniform1i("u_Mode", 3);  // хризалида (полотно)
          s_warpSheath.draw();
          m_trailShader->setUniform1i("u_Mode", 0);
          s_warpShell.drawLines();
          m_trailShader->setUniform1i("u_Mode", 1);
          s_bowFan.drawLines();
          m_trailShader->setUniform1i("u_Mode", 2);
          s_tailLines.drawLines();
          m_trailShader->unbind();
        }
        // v4.1: топливо обычного форсажа расходует ship::spendBoostFuel()
        // в AppGL; здесь только визуальный отклик, без второго списания.
        // v5.3.0 / Issue #218: Multi-Nozzle Procedural Thrusters & Standing Mach Diamonds
        {
          const float sy = warpdrive::shipYaw();
          const glm::vec3 fw(-std::sin(sy), 0.0f, -std::cos(sy));
          const glm::vec3 rt(std::cos(sy), 0.0f, -std::sin(sy));
          const glm::vec3 thrustUp(0.0f, 1.0f, 0.0f);
          const glm::vec3 sCenter(warpdrive::shipX(), warpdrive::shipY(), warpdrive::shipZ());
          const glm::vec3 aft = -fw;  // Кормовое направление истечения реактивной струи

          const auto nozzles = getShipNozzleLayout(style);
          const float thr2 = warpdrive::thruster();
          const float boost = warpdrive::fuelAccel();

          std::vector<glm::vec3> plumePoints;
          std::vector<float> plumeMags;
          plumePoints.reserve(nozzles.size() * 4);
          plumeMags.reserve(nozzles.size() * 4);

          for (size_t ni = 0; ni < nozzles.size(); ++ni) {
            const auto& n = nozzles[ni];
            const glm::vec3 nozzlePos = sCenter + rt * n.localX + thrustUp * n.localY + aft * n.localZ;
            const float baseFlicker = 0.15f + 0.35f * std::sin(time * 20.0f + static_cast<float>(ni) * 1.57f);
            const float baseMag = baseFlicker * (0.55f + 1.45f * thr2) * (1.0f + 0.95f * boost) * n.scale;

            // 1. Горячая точка среза сопла (Nozzle Throat Core)
            plumePoints.push_back(nozzlePos);
            plumeMags.push_back(baseMag);

            // 2. Периодические стоячие скачки уплотнения (Mach Diamonds / Shock Cones)
            // Длина струи расширяется с уровнем тяги и форсажем (Shift)
            const float plumeLength = (0.28f + 0.72f * thr2) * (1.0f + 0.85f * boost) * n.scale;
            for (int k = 1; k <= 3; ++k) {
              const float shockDist = static_cast<float>(k) * 0.28f * plumeLength;
              const glm::vec3 shockPos = nozzlePos + aft * shockDist;
              const float shockFlicker = 0.80f + 0.20f * std::sin(time * 26.0f + static_cast<float>(k) * 1.7f);
              const float shockMag = baseMag * (1.0f - static_cast<float>(k) * 0.22f) * shockFlicker;
              plumePoints.push_back(shockPos);
              plumeMags.push_back(shockMag);
            }
          }

          s_engine.setStars(plumePoints, plumeMags);
          const float pixelScale = static_cast<float>(fbHeight) /
              (2.0f * std::tan(glm::radians(m_settings.fovDegrees) * 0.5f));
          m_starShader->bind();
          m_starShader->setUniformMat4f("u_MVP", mvp);
          m_starShader->setUniformMat4f("u_MV", view);
          m_starShader->setUniform1f("u_PixelScale", pixelScale);
          m_starShader->setUniform1f("u_SizeK", 0.16f * (0.75f + 0.75f * thr2) *
                                                   (1.0f + 0.65f * boost));
          m_starShader->setUniform1f("u_Time", time);
          m_starShader->setUniform3f("u_Tint", kGlowTint[pal].x, kGlowTint[pal].y,
                                     kGlowTint[pal].z);
          s_engine.draw();
          m_starShader->unbind();
        }

        // === Batch A2 & Issue #65: Procedural RCS Cold-Gas Thruster Plumes ===
        const float rcsTimer = warpdrive::rcsVisualTimer();
        if (rcsTimer > 0.001f) {
          const int rcsMask = warpdrive::rcsVisualMask();
          const float sy = warpdrive::shipYaw();
          const float fwX = -std::sin(sy);
          const float fwZ = -std::cos(sy);
          const float rtX = std::cos(sy);
          const float rtZ = -std::sin(sy);
          const glm::vec3 sCenter(warpdrive::shipX(), warpdrive::shipY(), warpdrive::shipZ());

          struct RcsNozzle {
            float localX, localY, localZ;
            float dirX, dirY, dirZ;
            int maskBit;
          };

          const RcsNozzle nozzles[] = {
            { -0.25f, 0.02f, -0.45f, -1.0f, 0.0f, 0.0f, 1 },   // Bow Left
            {  0.25f, 0.02f, -0.45f,  1.0f, 0.0f, 0.0f, 2 },   // Bow Right
            { -0.32f, 0.02f,  0.45f, -1.0f, 0.0f, 0.0f, 4 },   // Aft Left
            {  0.32f, 0.02f,  0.45f,  1.0f, 0.0f, 0.0f, 8 },   // Aft Right
            { -0.15f, 0.0f,  -0.55f,  0.0f, 0.0f, -1.0f, 16 },  // Retro Bow Left (pushes back)
            {  0.15f, 0.0f,  -0.55f,  0.0f, 0.0f, -1.0f, 16 }   // Retro Bow Right (pushes back)
          };

          static LineMesh s_rcsMesh;
          std::vector<glm::vec3> rcsVerts;
          std::vector<unsigned int> rcsIndices;
          rcsVerts.reserve(48);
          rcsIndices.reserve(48);

          const float plumeLen = 0.16f * std::clamp(rcsTimer / 0.15f, 0.25f, 1.0f);
          const float puffW = 0.045f;

          for (const auto& noz : nozzles) {
            if ((rcsMask & noz.maskBit) || rcsMask == 0) {
              glm::vec3 nPos = sCenter + glm::vec3(rtX * noz.localX + fwX * noz.localZ,
                                                   noz.localY,
                                                   rtZ * noz.localX + fwZ * noz.localZ);
              glm::vec3 nDir = glm::normalize(glm::vec3(rtX * noz.dirX + fwX * noz.dirZ,
                                                        noz.dirY,
                                                        rtZ * noz.dirX + fwZ * noz.dirZ));
              glm::vec3 nPerp(-nDir.z, nDir.y + 0.15f, nDir.x);
              if (glm::length(nPerp) > 0.001f) nPerp = glm::normalize(nPerp);

              unsigned int baseIdx = static_cast<unsigned int>(rcsVerts.size());
              rcsVerts.push_back(nPos);
              rcsVerts.push_back(nPos + nDir * plumeLen + nPerp * puffW);
              rcsVerts.push_back(nPos + nDir * (plumeLen * 1.25f));
              rcsVerts.push_back(nPos + nDir * plumeLen - nPerp * puffW);

              rcsIndices.push_back(baseIdx);
              rcsIndices.push_back(baseIdx + 1);
              rcsIndices.push_back(baseIdx);
              rcsIndices.push_back(baseIdx + 2);
              rcsIndices.push_back(baseIdx);
              rcsIndices.push_back(baseIdx + 3);
            }
          }

          if (!rcsVerts.empty()) {
            s_rcsMesh.setGeometry(rcsVerts, rcsIndices);
            m_linesShader->bind();
            m_linesShader->setUniformMat4f("u_MVP", mvp);
            m_linesShader->setUniformMat4f("u_Model", glm::mat4(1.0f));
            m_linesShader->setUniform1f("u_Time", time);
            const float alpha = std::clamp(rcsTimer / 0.20f, 0.0f, 1.0f);
            m_linesShader->setUniform3f("u_LineColor", 0.85f * alpha, 0.94f * alpha, 1.0f * alpha);
            s_rcsMesh.drawLines();
            m_linesShader->unbind();
          }
        }
        // === v3.6.0 (пасс D): полоса обломков в Travel === конвейер
        // из 24 «камней»: короткие LineMesh-стриики вдоль курса от носа
        // корабля (-4.6 по локальному Z) до точки у ближней кромки (-0.2),
        // где камень «пролетает мимо» и пересортируется на новый пролёт.
        // На старте стриик тонок (около 10+ ед. от камеры), читается как
        // точка глубины; скипается целиком при astK = 0 (харнесс чистый).
        {
          const float astK = warpdrive::astK();
          if (astK > 0.0005f) {
            static LineMesh s_astField;
            std::vector<glm::vec3> ast;
            ast.reserve(48);
            std::vector<unsigned int> astIdx;
            astIdx.reserve(48);
            constexpr int kAstN = 24;
            const float ay = warpdrive::shipYaw();
            // Нос = -localZ: мирный forward (-sin, 0, -cos); правый борт =
            // разворот localX вокруг Y: (cos, 0, -sin).
            const float fwX = -std::sin(ay);
            const float fwZ = -std::cos(ay);
            const float rtX = std::cos(ay);
            const float rtZ = -std::sin(ay);
            const float s0 = warpdrive::shipX();
            const float s1 = warpdrive::shipY();
            const float s2 = warpdrive::shipZ();
            auto hOF = [](float n) -> float {
              return std::fmod(std::sin(n) * 43758.5453f, 1.0f) < 0.0f
                         ? std::fmod(std::sin(n) * 43758.5453f, 1.0f) + 1.0f
                         : std::fmod(std::sin(n) * 43758.5453f, 1.0f);
            };
            const float lane = warpdrive::astLane();  // -1..1 сглаженный
            for (int i = 0; i < kAstN; ++i) {
              const float fi = static_cast<float>(i);
              const float off = hOF(fi * 13.79f + 17.0f);
              const float rate = 0.8f + 0.6f * hOF(fi * 21.31f + 5.0f);
              const float len = 2.0f + 1.5f * hOF(fi * 7.23f + 29.0f);
              const float lat0 = (hOF(fi * 9.77f + 41.0f) - 0.5f) * 4.0f;
              const float yOff = (hOF(fi * 11.47f + 61.0f) - 0.5f) * 1.8f;
              // Уклонение D (lane > 0) сдвигает камни влево: проплевший
              // между ними манёвр читается как прыжок в сторону.
              const float lat = lat0 - lane * 1.35f;
              const float ph = std::fmod(time * 0.36f * rate + off, 1.0f);
              if (ph < 0.04f || ph > 0.96f) continue;  // «миг» на краях скип
              const float zHead = -4.6f + 4.4f * ph;
              const float zTail = zHead + len;  // хвост дальше от носа
              const glm::vec3 head(s0 + fwX * zHead + rtX * lat,
                                   s1 + yOff, s2 + fwZ * zHead + rtZ * lat);
              const glm::vec3 tail(s0 + fwX * zTail + rtX * lat,
                                   s1 + yOff, s2 + fwZ * zTail + rtZ * lat);
              astIdx.push_back(static_cast<unsigned int>(ast.size()));
              ast.push_back(head);
              astIdx.push_back(static_cast<unsigned int>(ast.size()));
              ast.push_back(tail);
            }
            m_linesShader->bind();
            m_linesShader->setUniformMat4f("u_MVP", mvp);
            m_linesShader->setUniformMat4f("u_Model", glm::mat4(1.0f));
            m_linesShader->setUniform1f("u_Time", time);
            const glm::vec3 astCol(0.62f * astK, 0.50f * astK, 0.38f * astK);
            m_linesShader->setUniform3f("u_LineColor", astCol.x, astCol.y,
                                        astCol.z);
            s_astField.setGeometry(ast, astIdx);
            s_astField.drawLines();
            m_linesShader->unbind();
          }
        }
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        }  // end if (warpdrive::shipVisible()) [pass 3]

        // =========================================================================
        // Pass 4: 3D SpaceDrive Animated Warp Tunnel (tamminen, CC BY 4.0)
        // Authentic multi-layered wormhole traversal from Sketchfab with differential rotations:
        //   - Outer cylindrical tunnel tube:  omega1 = +0.30 rad/s
        //   - Inner structural scrap rings:   omega2 = -0.60 rad/s (counter-rotation)
        //   - Swirling plasma cloud torus:    omega3 = +1.20 rad/s (energetic glow)
        // Rendered both in chase/overview (shipVisible=true) and 1st-person cockpit view!
        // =========================================================================
        // Pass 4: 3D SpaceDrive Animated Warp Tunnel (tamminen, CC BY 4.0)
        // Authentic multi-layered wormhole traversal with differential rotations:
        //   - Outer cylindrical tunnel tube:  omega1 = +0.30 rad/s (Glossy Obsidian)
        //   - Inner structural scrap rings:   omega2 = -0.60 rad/s (Electric Blue Scaffolding)
        //   - Swirling plasma cloud cylinder: omega3 = +1.20 rad/s (Extracted Image_0 glow)
        // STRICTLY active during Warp Jump cinematic traversal (never during cruise)!
        // =========================================================================
        const float warpTunnelK = warpdrive::warpK();
        const bool warpActive = warpdrive::warpTravelActive() || warpdrive::warpTransitTestActive();
        if (warpActive && s_warpTunnelTubeModel.ready() && s_shipShader) {
          const float tAlpha = glm::clamp(warpTunnelK > 0.01f ? warpTunnelK : (warpdrive::warpTransitTestActive() ? 0.85f : 1.0f), 0.0f, 1.0f);
          if (tAlpha > 0.01f) {
            const float tunnelScaleR = 8.5f;
            const float segLen = 20.0f;
            const float tunnelScaleL = segLen;  // Model length is 1.0f -> seamless tiling
            const float streamSpeed = 60.0f * (0.8f + 0.2f * warpTunnelK);
            const float zStream = std::fmod(time * streamSpeed, segLen);

            glEnable(GL_DEPTH_TEST);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);

            const glm::mat4 tunnelOrient =
                glm::translate(glm::mat4(1.0f), shipPos) *
                glm::rotate(glm::mat4(1.0f), warpdrive::shipYaw(), glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 alignToZ =
                glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));

            for (int seg = -5; seg <= 2; ++seg) {
              const float zPos = zStream + static_cast<float>(seg) * segLen;
              const glm::mat4 segBase = tunnelOrient * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, zPos));

              // Layer 1: Outer cylindrical tunnel wall (omega = +0.30 rad/s, Glossy Obsidian PBR)
              const glm::mat4 mTube = segBase * alignToZ *
                                      glm::rotate(glm::mat4(1.0f), time * 0.30f, glm::vec3(0.0f, 1.0f, 0.0f)) *
                                      glm::scale(glm::mat4(1.0f), glm::vec3(tunnelScaleR, tunnelScaleL, tunnelScaleR));
              drawStationObjModel(&s_warpTunnelTubeModel, mTube, 0.90f, 0.05f, glm::vec3(0.0f), 16.5f, 0.0f);

              // Layer 2: Inner structural scrap / debris rings (omega = -0.60 rad/s, Electric Blue neon)
              if (s_warpTunnelScrapModel.ready()) {
                const glm::mat4 mScrap = segBase * alignToZ *
                                        glm::rotate(glm::mat4(1.0f), -time * 0.60f, glm::vec3(0.0f, 1.0f, 0.0f)) *
                                        glm::scale(glm::mat4(1.0f), glm::vec3(tunnelScaleR * 0.96f, tunnelScaleL, tunnelScaleR * 0.96f));
                drawStationObjModel(&s_warpTunnelScrapModel, mScrap, 0.95f, 0.20f,
                                    glm::vec3(0.145f, 0.216f, 1.0f) * 2.5f * tAlpha, 16.5f, 0.0f);
              }

              // Layer 3: Swirling plasma cloud cylinder (omega = +1.20 rad/s, additive alpha glow)
              if (s_warpTunnelCloudModel.ready()) {
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE);
                glDepthMask(GL_FALSE);
                const glm::mat4 mCloud = segBase * alignToZ *
                                        glm::rotate(glm::mat4(1.0f), time * 1.20f, glm::vec3(0.0f, 1.0f, 0.0f)) *
                                        glm::scale(glm::mat4(1.0f), glm::vec3(tunnelScaleR * 0.92f, tunnelScaleL, tunnelScaleR * 0.92f));
                drawStationObjModel(&s_warpTunnelCloudModel, mCloud, 0.10f, 0.10f,
                                    glm::vec3(0.559f, 0.512f, 1.0f) * 4.0f * tAlpha, 16.5f, 0.0f);
                glDisable(GL_BLEND);
                glDepthMask(GL_TRUE);
              }
            }
          }
        }
      } catch (...) {
        // Корабль и станции никогда не ломают кадр.
      }
    }

  // === Relativity === базис камеры и скорость для доплера-тинта в композите.
  {
    const float camFwd[3] = {static_cast<float>(cf.x), static_cast<float>(cf.y),
                             static_cast<float>(cf.z)};
    const float camRight[3] = {static_cast<float>(cr.x),
                               static_cast<float>(cr.y),
                               static_cast<float>(cr.z)};
    const float camUp[3] = {static_cast<float>(cu.x), static_cast<float>(cu.y),
                            static_cast<float>(cu.z)};
    const float velDir[3] = {static_cast<float>(dirEff.x),
                             static_cast<float>(dirEff.y),
                             static_cast<float>(dirEff.z)};
    m_postFx.setFlight(camFwd, camRight, camUp,
                       glm::radians(m_settings.fovDegrees), aspect, velDir,
                       betaEff);
    // === Warp field === (v3.6.0): экранная позиция корабля + экранное
    // направление курса для линз-эффекта в композите. Скрытый корабль или
    // нулевой варп => u_WarpK = 0 (точный проход, эталоны без изменений).
    // v3.6.0: линза пространства — ЯВЛЕНИЕ ТОЛЬКО ВАРП-ДВИГАТЕЛЯ; обычное
    // ускорение ограничено стриками (u_SpeedK) — намеренно разные эффекты.
    const float lensK = m_warpFx;
    if (warpdrive::shipVisible() && lensK > 0.001f) {
      const glm::vec3 eyeF(static_cast<float>(cp.x), static_cast<float>(cp.y),
                           static_cast<float>(cp.z));
      const glm::vec3 fwdF(static_cast<float>(cf.x), static_cast<float>(cf.y),
                           static_cast<float>(cf.z));
      const glm::vec3 upF(static_cast<float>(cu.x), static_cast<float>(cu.y),
                          static_cast<float>(cu.z));
      const glm::vec3 shipPos(static_cast<float>(warpdrive::shipX()),
                              static_cast<float>(warpdrive::shipY()),
                              static_cast<float>(warpdrive::shipZ()));
      const glm::mat4 lensProj = glm::perspective(
          glm::radians(m_settings.fovDegrees), aspect, 0.1f, 1000.0f);
      const glm::vec4 clip = lensProj * glm::lookAt(eyeF, eyeF + fwdF, upF) *
                             glm::vec4(shipPos, 1.0f);
      const float sdx = static_cast<float>(cr.x * dirEff.x + cr.y * dirEff.y +
                                           cr.z * dirEff.z);
      const float sdy = static_cast<float>(cu.x * dirEff.x + cu.y * dirEff.y +
                                           cu.z * dirEff.z);
      if (clip.w > 0.001f) {
        m_postFx.setWarpLens(clip.x / clip.w * 0.5f + 0.5f,
                             clip.y / clip.w * 0.5f + 0.5f, sdx, sdy, lensK);
      } else {
        m_postFx.setWarpLens(0.5f, 0.5f, sdx, sdy, 0.0f);
      }
    } else {
      m_postFx.setWarpLens(0.5f, 0.5f, 0.0f, 1.0f, 0.0f);
    }
  }
  // === Ship survival === (v3.3.0): 0/0/0 keeps the composite byte-exact.
  m_postFx.setShipFx(m_shipChroma, m_shipStatic, m_shipFlash);
  // === Speed FX === (v3.3.0): стрики скорости в композите (0 = выкл).
  m_postFx.setSpeedFx(m_speedFx);
  // === Cinematography Director & Filmic Grading === (v4.4.0)
  m_postFx.setCinematography(m_settings.colorGrade, m_settings.filmicVignette);
  m_postFx.setTime(time);
  m_postFx.endScene(fbWidth, fbHeight);
}

// renderIntro extracted to src/SceneRenderIntro.cpp

}  // namespace astro
