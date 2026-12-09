#pragma once

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <glm/glm.hpp>

#include "Camera.h"
#include "ColonySystem.h"
#include "Catalog.h"
#include "Cubemap.h"
#include "Mesh.h"
#include "ObjModel.h"
#include "PostFX.h"
#include "Shader.h"
#include "SolarSystem.h"
#include "LodSystem.h"

namespace astro {

struct RenderSettings {
  float rs = 1.0f;
  float shellRadius = 30.0f;
  float stepSize = 0.05f;
  int maxSteps = 600;
  float fovDegrees = 60.0f;
  bool diskOn = true;  // accretion disk visible by default (harness overrides)
  // === v3.6.0: расширенные настройки (вкладка Settings) ===
  bool shipReflections = true;  // зеркальные IBL-отражения на корпусе корабля
  // v3.9.0: грав-красное смещение скайбокса (bh-станция). Дефолт OFF —
  // референсы байт-в-байт (шейдер умножает на 1.0f).
  bool gravRedshift = false;    // v3.9.0: грав. красное смещение скайбокса
  // v3.10: RKF45 (Fehlberg 5(4)) адаптивный шаг марша черной дыры.
  // Дефолт OFF — референсы байт-в-байт (RK4 + степенной закон шага).
  bool rkf45Adaptive = false;
  int enginePalette = 0;        // палитра выхлопа двигателя (0..3)
  // v4.3.0: Рельеф и атмосфера планет (Beta Stage)
  bool planetRelief = true;       // микрорельеф и нормальный бамп поверхности
  bool planetAtmosphere = true;   // физическое рэлеевское рассеяние атмосферы
  bool planetHiResMesh = true;    // 128x256 HiRes сфера для планет
  // v4.4.0: Режим кинорежиссёра и цветокоррекция (Beta Stage)
  int colorGrade = 0;             // 0: Neutral, 1: Interstellar Amber, 2: Cyberpunk Neon, 3: NASA Mono Tri-X, 4: Technicolor Vintage
  float filmicVignette = 0.0f;    // 0.0..1.0 smooth lens vignette
  // v5.2.0: Вращающаяся метрика Керра (0.0 = Шварцшильд для детерминированных эталонов, 0.0..0.998 = спин a/M)
  float kerrSpin = 0.0f;
  bool autoKerrSpin = false;
};

// User-spawned object (flexible object editor, v3.2.0).
// v3.2.0 adds a surface palette: type/detail select the planet-shader look
// (rock / rocky planet / moon / gas giant / star), colorB is the secondary
// palette colour and ringOuter > 0 draws a scaled ring around the body.
struct CustomBody {
  std::string id;
  std::string name;
  Vec3 pos;
  Vec3 vel;
  float radius = 0.3f;
  Vec3 color{0.62, 0.58, 0.52};
  Vec3 colorB{0.37, 0.35, 0.31};  // secondary palette colour (bands/maria)
  int type = 2;                   // u_Type: 0 star, 1 gas, 2 rocky, 3 ice
  int detail = 0;                 // u_Body: 0 rock, 2 rocky, 5 moon, 7 gas, 1 star
  float ringOuter = 0.0f;         // > 0 draws a ring (world units, outer edge)
  float seed = 1.0f;
};

enum class PerfPreset {
  Low = 0,
  Med = 1,
  Ultra = 2,
  Custom = 3
};

inline RenderSettings getPresetSettings(PerfPreset preset) {
  RenderSettings s;
  switch (preset) {
    case PerfPreset::Low:
      s.rs = 1.0f;
      s.shellRadius = 20.0f;
      s.stepSize = 0.08f;
      s.maxSteps = 300;
      s.fovDegrees = 60.0f;
      break;
    case PerfPreset::Med:
    default:
      s.rs = 1.0f;
      s.shellRadius = 30.0f;
      s.stepSize = 0.05f;
      s.maxSteps = 600;
      s.fovDegrees = 60.0f;
      break;
    case PerfPreset::Ultra:
      s.rs = 1.0f;
      s.shellRadius = 45.0f;
      s.stepSize = 0.025f;
      s.maxSteps = 1200;
      s.fovDegrees = 60.0f;
      break;
  }
  return s;
}

namespace {
// Adjustable time-pace presets (sim-seconds per wall-second).
// Keys -/= step through this list; the log slider spans 1..1000.
constexpr float kTimePacePresets[] = {1.0f, 10.0f, 60.0f, 300.0f, 1000.0f};
constexpr int kTimePacePresetCount = 5;
}  // namespace

struct IntroRenderParams {
  Vec3 cameraPosition;
  Vec3 cameraTarget;
  Vec3 cameraUp{0.0, 1.0, 0.0};
  float fovDegrees = 60.0f;
  float roll = 0.0f;
  glm::mat4 shipModel{1.0f};
  glm::mat4 megastructureModel{1.0f};
  glm::mat4 bridgeModel{1.0f};
  bool showShip = false;
  bool showMegastructure = false;
  bool showBridge = false;
  float speedFx = 0.0f;
};

class SceneManager {
 public:
  SceneManager();
  ~SceneManager();

  SceneManager(const SceneManager&) = delete;
  SceneManager& operator=(const SceneManager&) = delete;

  void teleportTo(const std::string& stationId, Camera& camera);
  void render(const Camera& camera, int fbWidth, int fbHeight, float time);
  void renderIntro(const IntroRenderParams& params, int fbWidth, int fbHeight, float time);
  bool captureEarthCheck(const std::string& outDir);

  const Station* getCurrentStation() const { return m_currentStation; }
  const std::vector<BodyState>& getBodies() const { return m_lastBodies; }
  const SolarSystem& getSolarSystem() const { return m_sol; }

  // M31 named bright stars for close-range labels / fly-to (m31 only).
  // v3.1.0: reused as hero-star records for every galaxy (mag custom).
  struct M31BrightStar {
    glm::vec3 pos{0.0f};
    std::string name;
    std::string fact;
    float mag = 0.0f;
  };
  const std::vector<M31BrightStar>& m31BrightStars() const { return m_m31Bright; }
  // v3.1.0: hero stars for the current galaxy station (fly-to + labels);
  // empty unless a galaxy station with heroes is active.
  const std::vector<M31BrightStar>& galaxyBrightStars() const;
  // v3.1.0 Sun-link: world position of the Sun inside the Milky Way
  // station; true only there. AppGL flies the camera to it by hand and
  // auto-jumps to "sol" on proximity.
  bool sunWorldPos(glm::vec3& out) const;
  RenderSettings& getSettings() { return m_settings; }
  const RenderSettings& getSettings() const { return m_settings; }

  // v4.5.0: Telemetry & culling metrics for frame diagnostics
  struct FrameStats {
    int drawnBodies = 0;
    int culledBodies = 0;
    int hiResBodies = 0;
    int standardBodies = 0;
  };
  const FrameStats& getLastFrameStats() const { return m_frameStats; }

  PerfPreset getPreset() const { return m_preset; }
  void applyPreset(PerfPreset preset);
  void setPreset(PerfPreset preset) { m_preset = preset; }

  void setExposure(float e) {
    // Кламп против выжженного кадра: фото-слайдер позволял до 4.0, после
    // чего сцена уходила в бело-голубую пересветку на всю сессию.
    m_exposure = std::clamp(e, 0.15f, 2.0f);
  }
  float getExposure() const { return m_exposure; }
  // === v3.6.0: сглаживание из настроек (Off/FXAA у пост-стека).
  void setFxaa(bool on) { m_postFx.setFxaa(on); }
  void setShowOrbits(bool on) { m_showOrbits = on; }
  bool showOrbits() const { return m_showOrbits; }
  void setShowBelt(bool on) { m_showBelt = on; }
  bool showBelt() const { return m_showBelt; }
  void setShowPlanets(bool on) { m_showPlanets = on; }
  bool showPlanets() const { return m_showPlanets; }
  bool voyagerRelicReady() const { return m_voyagerRelic.ready(); }
  void bindEarthMap();

  // === Ship survival === (v3.3.0): low-shield postfx amounts (0 = off;
  // the screenshot harness never calls this, so its PNGs stay byte-exact).
  void setShipFx(float chromaK, float staticK, float flashK = 0.0f) {
    m_shipChroma = chromaK;
    m_shipStatic = staticK;
    m_shipFlash = flashK;
  }

  // === Speed FX === (v3.3.0): gameplay speed boost for relativity
  // (варп/разгон не двигают камеру). beta 0..0.95, k 0..1, dir — нормаль.
  // v3.6.0: warpK 0..1 — отдельная «варпность» для линз-эффекта у корабля.
  // Ноль по умолчанию => харнесс байт-в-байт.
  void setSpeedFx(float beta, float k, float dx, float dy, float dz,
                  float warpK = 0.0f) {
    m_speedBeta = beta;
    m_speedFx = k;
    m_speedDir = Vec3(dx, dy, dz);
    m_warpFx = warpK < 0.0f ? 0.0f : (warpK > 1.0f ? 1.0f : warpK);
  }
  // Сброс релятивистской скорости (смена вида камеры/телепорт):
  // следующий render() не даёт ложного скачка beta от сноса камеры.
  void resetRelativity() {
    m_relTime = -1.0f;
    m_relVel = Vec3(0.0, 0.0, 0.0);
    m_relBeta = 0.0f;
  }

  // === Relativity === (F4): the physical static-observer frequency shift in
  // bh.frag is on in the interactive game. The screenshot harness flips this
  // off so reference PNGs stay byte-exact. The crew-frame tint in post_comp
  // uses the same linear invariant for every station (beta == 0 disables it).
  void setPhysicalRelativity(bool on) { m_physicalRel = on; }

  void togglePause() { m_paused = !m_paused; }
  bool isPaused() const { return m_paused; }
  void setTimeScale(float s) {
    m_timeScale = (s < 0.0f) ? 0.0f : (s > 1000.0f ? 1000.0f : s);
  }
  float getTimeScale() const { return m_timeScale; }

  // === Cosmic Events: Kilonova GW170817 ===
  float getKilonovaPhase() const { return m_kilonovaPhase; }
  void setKilonovaPhase(float phase) { m_kilonovaPhase = phase; }
  bool isKilonovaAutoPlay() const { return m_kilonovaAutoPlay; }
  void setKilonovaAutoPlay(bool a) { m_kilonovaAutoPlay = a; }
  void triggerKilonovaExplosion() { m_kilonovaPhase = 0.0f; m_kilonovaAutoPlay = true; }

  // === Cosmic Events: Supernova SN 1987A ===
  float getSupernovaPhase() const { return m_supernovaPhase; }
  void setSupernovaPhase(float phase) { m_supernovaPhase = phase; }
  bool isSupernovaAutoPlay() const { return m_supernovaAutoPlay; }
  void setSupernovaAutoPlay(bool a) { m_supernovaAutoPlay = a; }
  void triggerSupernovaExplosion() { m_supernovaPhase = 0.0f; m_supernovaAutoPlay = true; }

  // === Cosmic Events: Tidal Disruption Event (TDE AT2019qiz) ===
  float getTdePhase() const { return m_tdePhase; }
  void setTdePhase(float phase) { m_tdePhase = phase; }
  bool isTdeAutoPlay() const { return m_tdeAutoPlay; }
  void setTdeAutoPlay(bool a) { m_tdeAutoPlay = a; }
  void triggerTdeExplosion() { m_tdePhase = 0.0f; m_tdeAutoPlay = true; }

  // === Cosmic Events: Pillars of Creation (M16) & Crab PWN (M1) ===
  float getPillarsInfrared() const { return m_pillarsInfrared; }
  void setPillarsInfrared(float ir) { m_pillarsInfrared = ir; }
  float getPillarsPhotoEvap() const { return m_pillarsPhotoEvap; }
  void setPillarsPhotoEvap(float pe) { m_pillarsPhotoEvap = pe; }

  float getCrabPwnMode() const { return m_crabPwnMode; }
  void setCrabPwnMode(float mode) { m_crabPwnMode = mode; }
  float getCrabTerminationShock() const { return m_crabTerminationShock; }
  void setCrabTerminationShock(float r) { m_crabTerminationShock = r; }

  // Object editor (custom bodies, sol station only).
  void spawnRockAt(const Vec3& p, const Vec3& v);
  // v3.2.0 editor: spawn from a full template (id/name auto-numbered by
  // palette prefix), live mutable access for the selected object.
  void spawnCustom(const CustomBody& templ, const Vec3& p, const Vec3& v);
  // v3.4.0 (save system): восстановление объекта из профиля — id/name/seed
  // сохраняются как есть, m_customSeq поднимается выше занятых номеров,
  // чтобы новые объекты редактора не столкнулись с загруженными id.
  void addLoadedCustom(const CustomBody& b);
  CustomBody* findCustom(const std::string& id);
  void deleteSelected();
  void clearCustom();
  void setCollisions(bool on) { m_collisions = on; }
  bool collisionsOn() const { return m_collisions; }
  void updateCustom(float dt);
  void setSelected(const std::string& id) { m_selectedId = id; }
  const std::string& getSelected() const { return m_selectedId; }
  const std::vector<CustomBody>& getCustoms() const { return m_custom; }

 private:
  void initConstellationOrion();
  void initConstellationUma();
  // S-star swarm (sgra only): deterministic Kepler-ish orbit params,
  // advected on CPU by render time, drawn as a separate additive pass.
  struct SStarParam {
    float r = 1.0f;
    float phase = 0.0f;
    float omega = 0.0f;
    glm::vec3 u{1.0f, 0.0f, 0.0f};
    glm::vec3 v{0.0f, 0.0f, 1.0f};
    float mag = 1.5f;
  };
  void initSStars();
  std::vector<SStarParam> m_sStarParams;
  bool m_sStarsInit = false;
  void initM31Disk();
  // v3.1.0: shared deterministic disk generator (initM31Disk calls it with
  // the legacy constants, so m31 output is bit-identical); cluster ball.
  static void genDiskPoints(uint32_t seed, int count, float rMin, float rMax,
                            float thick, float armPull,
                            const std::vector<M31BrightStar>& heroes,
                            std::vector<glm::vec3>& pos,
                            std::vector<float>& mags);
  void initGalaxyDisks();
  void initCluster();

  // Advances m_simTime from wall-clock time (pause/timeScale aware,
  // dt clamped to 0.5s). Returns the clamped dt. The harness passes a
  // constant time so simTime stays 0 and frames stay deterministic.
  float tickSimTime(float time);

  const Station* m_currentStation = nullptr;
  RenderSettings m_settings;
  PerfPreset m_preset = PerfPreset::Med;
  float m_exposure = 1.0f;
  bool m_showOrbits = true;
  bool m_showBelt = true;
  bool m_showPlanets = true;

  // Simulation clock for animated stations (solar system orbits).
  // Advanced from wall time inside render(); harness passes constant
  // time so screenshots stay deterministic.
  float m_simTime = 0.0f;
  float m_lastTime = -1.0f;
  float m_timeScale = 1.0f;
  bool m_paused = false;

  // Cosmic Event phase (GW170817)
  float m_kilonovaPhase = 0.45f;
  bool m_kilonovaAutoPlay = true;

  // Cosmic Event phase (SN 1987A)
  float m_supernovaPhase = 0.65f;
  bool m_supernovaAutoPlay = true;

  // Cosmic Event phase (TDE AT2019qiz)
  float m_tdePhase = 0.55f;
  bool m_tdeAutoPlay = true;

  // Cosmic Event: Pillars of Creation (M16)
  float m_pillarsInfrared = 0.35f;
  float m_pillarsPhotoEvap = 1.0f;

  // Cosmic Event: Crab Nebula PWN (M1)
  float m_crabPwnMode = 0.50f;
  float m_crabTerminationShock = 0.12f;

  // === Relativity === скорость наблюдателя (дельта позиции камеры за кадр,
  // сглаженная). Харнесс передаёт константный time => dt == 0 => beta == 0
  // => шейдерные ветки выключены, PNG байт-в-байт.
  Vec3 m_relVel{0.0, 0.0, 0.0};
  Vec3 m_relPos{0.0, 0.0, 0.0};
  Vec3 m_relDir{0.0, 0.0, 1.0};
  float m_relTime = -1.0f;
  float m_relBeta = 0.0f;
  bool m_physicalRel = true;  // F4/I1 gate; harness sets false (see above)

  // === Ship survival === (v3.3.0) low-shield FX amounts (см. setShipFx).
  float m_shipChroma = 0.0f;
  float m_shipStatic = 0.0f;
  float m_shipFlash = 0.0f;  // вспышка щита при уроне

  // === Speed FX === (v3.3.0): boost поверх рел. скорости (0 = выкл).
  float m_speedBeta = 0.0f;
  float m_speedFx = 0.0f;
  // v3.6.0: варпность для линз-эффекта пространства у корабля (0 = выкл).
  float m_warpFx = 0.0f;
  Vec3 m_speedDir{0.0, 0.0, 1.0};
  FrameStats m_frameStats;

  // === Colonies === (v3.6.0): заселённые сайты.
  public:
  struct ColonySite {
    std::string id;
    std::string name;
    std::string stationId;
    Vec3 pos;
    float radius;
  };
  std::vector<ColonySite> m_colonySites;   // каталог сайтов (заполняется в render())
  std::vector<std::string> m_colonies;     // основанные (id)
  const std::vector<ColonySite>& colonySites() const { return m_colonySites; }
  void setColonies(const std::vector<std::string>& ids) { m_colonies = ids; }
  void setColonyStages(const ColonyStages& stages) { m_colonyStages = stages; }
  ColonyStages m_colonyStages;
  bool hasColony(const std::string& id) const;
  // === Orbital Stations & Docks === (v3.11.0)
  struct DockSite {
    std::string id;
    std::string name;
    std::string stationId;
    Vec3 pos;
    float dockRadius = 4.5f;
  };
  std::vector<DockSite> m_dockSites;
  const std::vector<DockSite>& dockSites() const { return m_dockSites; }
  void updateDockSites();
  void renderAstrophysicsAndSolarPass(const Vec3& cp, const Vec3& cf,
                                      const Vec3& cr, const Vec3& cu,
                                      float aspect, int fbHeight, float time,
                                      float betaEff, const Vec3& dirEff,
                                      float impNdcX, float impNdcY,
                                      float impParX, float impParY,
                                      float impParZ);

  // === Horizon capture === (v3.6.0): приливная линза + вспышка post-composite.
  void setHorizonFx(float k, float flash) { m_postFx.setHorizonFx(k, flash); }
  private:
  std::unique_ptr<ScreenQuad> m_screenQuad;
  // === PostFX === scene FBO + композит (см. PostFX.h).
  PostFX m_postFx;
  std::unique_ptr<Shader> m_bhShader;
  std::unique_ptr<Shader> m_quasarShader;
  std::unique_ptr<Shader> m_linesShader;
  std::unique_ptr<Shader> m_trailShader;
  std::unique_ptr<Shader> m_starShader;
  std::unique_ptr<Shader> m_m31StarShader;
  std::unique_ptr<Shader> m_galaxyShader;
  std::unique_ptr<Shader> m_nebulaShader;
  std::unique_ptr<Shader> m_pillarsShader;
  std::unique_ptr<Shader> m_pulsarShader;
  std::unique_ptr<Shader> m_kilonovaShader;
  std::unique_ptr<Shader> m_supernovaShader;
  std::unique_ptr<Shader> m_tdeShader;
  std::unique_ptr<Shader> m_planetShader;
  unsigned int m_earthMapTex = 0;
  bool m_earthMapTried = false;
  // Kuiper-belt Voyager 1 relic: the mesh replaces the placeholder sphere, so
  // the body loop needs to know whether it is loaded before that loop runs.
  ObjModel m_voyagerRelic;
  bool m_voyagerRelicTried = false;
  std::unique_ptr<Shader> m_ringShader;
  std::unique_ptr<Shader> m_cometShader;
  std::unique_ptr<Shader> m_skyShader;
  std::unique_ptr<Cubemap> m_skyboxDeep;
  std::unique_ptr<Cubemap> m_skyboxLocal;

  LineMesh m_orionMesh;
  LineMesh m_umaMesh;
  StarPoints m_orionStars;
  StarPoints m_umaStars;
  StarPoints m_bgStars;
  StarPoints m_sStars;
  // M31 volumetric disk starfield (m31 NEAR LOD only, alpha = near).
  StarPoints m_m31Stars;
  std::vector<M31BrightStar> m_m31Bright;
  // v3.1.0 Deep Field: approach LOD disks for the other galaxies
  // (same StarPoints infra, per-galaxy seed) + hero stars for fly-to.
  StarPoints m_m51Stars;
  StarPoints m_m104Stars;
  // v3.6.0: яркие гиганты ядра кластера (рисуются отдельно, сбрасываются в
  // начале каждого render()).
  StarPoints m_clusterBright;
  StarPoints m_mwStars;
  std::vector<M31BrightStar> m_m51Bright;
  std::vector<M31BrightStar> m_m104Bright;
  std::vector<M31BrightStar> m_mwBright;
  // v3.1.0: globular cluster ball (m13), deterministic Plummer sphere.
  StarPoints m_clusterStars;

  SolarSystem m_sol;
  SphereMesh m_sphere;
  SphereMesh m_sphereHiRes;  // v4.3.0: 128x256 HiRes планетарная сфера
  RingMesh m_saturnRing;
  BeltPoints m_belt;
  LineMesh m_orbits;
  std::map<std::string, std::unique_ptr<LineMesh>> m_colonyRoadMeshes;
  std::vector<BodyState> m_lastBodies;

  // Object editor state (empty at spawn, only UI spawns).
  std::vector<CustomBody> m_custom;
  bool m_collisions = true;
  int m_customSeq = 0;
  std::string m_selectedId;
};

namespace warpdrive {
bool shipVisible();
float shipX();
float shipY();
float shipZ();
bool dockSitesVisible();
struct SpaceEventVisual {
  int type = 0;  // 0: SosBeacon, 1: RogueAsteroid, 2: RelicProbe
  float x = 0.0f;
  float y = 0.0f;
  float z = 0.0f;
  float vx = 0.0f;
  float vy = 0.0f;
  float vz = 0.0f;
  float progressRatio = 0.0f;
  unsigned int seed = 1u;
};
void setSpaceEventVisuals(const std::vector<SpaceEventVisual>& events);
}  // namespace warpdrive

}  // namespace astro
