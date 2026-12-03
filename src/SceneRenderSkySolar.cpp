#include "SceneManager.h"
#include "Types.h"

#include "GLCompat.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

namespace astro {

namespace {
// M31 spiral pattern speed: rad per sim-second. Barely visible live
// (a full turn takes ~20 min at 1x), clearly alive at high time pace.
constexpr float kM31SpinRate = 0.005f;
}  // namespace

void SceneManager::renderAstrophysicsAndSolarPass(
    const Vec3& cp, const Vec3& cf, const Vec3& cr, const Vec3& cu,
    float aspect, int fbHeight, float time, float betaEff, const Vec3& dirEff,
    float impNdcX, float impNdcY, float impParX, float impParY,
    float impParZ) {
  if (m_currentStation->type == StationType::BlackHole) {
    // Sgr A* Schwarzschild Raytracing
    m_bhShader->bind();
    m_bhShader->setUniform3f("u_CameraPosition", static_cast<float>(cp.x),
                             static_cast<float>(cp.y), static_cast<float>(cp.z));
    m_bhShader->setUniform3f("u_CameraForward", static_cast<float>(cf.x),
                             static_cast<float>(cf.y), static_cast<float>(cf.z));
    m_bhShader->setUniform3f("u_CameraRight", static_cast<float>(cr.x),
                             static_cast<float>(cr.y), static_cast<float>(cr.z));
    m_bhShader->setUniform3f("u_CameraUp", static_cast<float>(cu.x),
                             static_cast<float>(cu.y), static_cast<float>(cu.z));
    m_bhShader->setUniform1f("u_Aspect", aspect);
    m_bhShader->setUniform1f("u_FovY", glm::radians(m_settings.fovDegrees));
    m_bhShader->setUniform1f("u_Rs", m_settings.rs);
    m_bhShader->setUniform1f("u_ShellRadius", m_settings.shellRadius);
    m_bhShader->setUniform1f("u_StepSize", m_settings.stepSize);
    m_bhShader->setUniform1i("u_MaxSteps", m_settings.maxSteps);
    m_bhShader->setUniform1i("u_DiskOn", m_settings.diskOn ? 1 : 0);
    m_bhShader->setUniform1i("u_JetOn", (m_currentStation->id == "m87" ? 1 : 0));
    const bool isSgra = (m_currentStation->id == "sgra");
    const bool isM87 = (m_currentStation->id == "m87");
    m_bhShader->setUniform1f("u_BHRingK", isSgra ? 1.8f : (isM87 ? 1.25f : 1.0f));
    m_bhShader->setUniform1f("u_ThinDisk", isSgra ? 1.0f : 0.0f);
    m_bhShader->setUniform1f("u_BandK", isSgra ? 1.3f : 1.0f);
    m_bhShader->setUniform1f("u_RedshiftK", m_settings.gravRedshift ? 1.0f : 0.0f);
    // F4/I1: physical invariant-based frequency shifts (0 = legacy harness).
    m_bhShader->setUniform1f("u_RelK", m_physicalRel ? 1.0f : 0.0f);
    // v3.10: RKF45 адаптивный шаг марша предметно-LID (0 = legacy rk4+step law).
    m_bhShader->setUniform1f("u_Rkf45K", m_settings.rkf45Adaptive ? 1.0f : 0.0f);
    // v5.2.0: Спин вращающейся черной дыры Керра a/M (0 = legacy Шварцшильд) + CPU прекомпьют.
    const float spinK = std::clamp(m_settings.kerrSpin, 0.0f, 0.998f);
    m_bhShader->setUniform1f("u_KerrSpin", spinK);
    if (spinK > 0.001f) {
      const double rsD = static_cast<double>(m_settings.rs);
      const double aD = static_cast<double>(spinK);
      const double rPlus = 0.5 * rsD * (1.0 + std::sqrt(std::max(1.0 - aD * aD, 0.0)));
      const double c1 = std::cbrt(std::max(1.0 - aD * aD, 1e-6));
      const double c2 = std::cbrt(1.0 + aD) + std::cbrt(std::max(1.0 - aD, 1e-6));
      const double z1 = 1.0 + c1 * c2;
      const double z2 = std::sqrt(3.0 * aD * aD + z1 * z1);
      const double rInKerr = 0.5 * rsD *
          (3.0 + z2 - std::sqrt(std::max((3.0 - z1) * (3.0 + z1 + 2.0 * z2), 0.0)));
      const double rCam = std::max(
          std::sqrt(cp.x * cp.x + cp.y * cp.y + cp.z * cp.z), rPlus * 1.001);
      const double cosCam = std::clamp(cp.y / rCam, -1.0, 1.0);
      const double aCam = aD * 0.5 * rsD;
      const double fCamKerr = std::clamp(
          1.0 - (rsD * rCam) / std::max(rCam * rCam + aCam * aCam * cosCam * cosCam, 1e-5),
          0.0, 1.0);
      m_bhShader->setUniform4f("u_KerrPrecomp", static_cast<float>(rPlus),
                               static_cast<float>(rInKerr), static_cast<float>(fCamKerr), 1.0f);
    } else {
      m_bhShader->setUniform4f("u_KerrPrecomp", 0.0f, 0.0f, 0.0f, 0.0f);
    }
    // Close-camera distance in Rs: drives disk-detail smoothing and pole
    // damping in bh.frag (u_CamDist <= 0 means far/legacy on shader side).
    {
      double camLen =
          std::sqrt(cp.x * cp.x + cp.y * cp.y + cp.z * cp.z);
      float camDistRs = static_cast<float>(
          camLen / std::max(static_cast<double>(m_settings.rs), 1e-3));
      m_bhShader->setUniform1f("u_CamDist", camDistRs);
    }
    // v3.9.1: OJ 287 companion BH + hyperdisk radii (id-gated neutrals).
    const bool isOj = (m_currentStation->id == "oj287");
    m_bhShader->setUniform1f("u_CompK", isOj ? 1.0f : 0.0f);
    m_bhShader->setUniform1f("u_CompRs", isOj ? 0.45f : 0.0f);
    m_bhShader->setUniform1f("u_CompR", isOj ? 4.8f : 0.0f);
    m_bhShader->setUniform1f("u_CompInc", isOj ? 0.22f : 0.0f);
    m_bhShader->setUniform1f("u_CompOmega",
                             isOj ? (6.2831853f / 12.5f) : 0.0f);
    m_bhShader->setUniform1f("u_CompPhase0", isOj ? 0.7f : 0.0f);
    const bool isHyper = (m_currentStation->id == "hyperdisk");
    m_bhShader->setUniform1f("u_DiskInK", isHyper ? 3.0f : 0.0f);
    m_bhShader->setUniform1f("u_DiskOutK", isHyper ? 26.0f : 0.0f);
    m_bhShader->setUniform1f("u_DiskGain", isHyper ? 2.6f : 1.0f);
    m_bhShader->setUniform1f("u_Time", time);
    m_bhShader->setUniform1f("u_Exposure", m_exposure);
    m_bhShader->setUniform1i("u_Skybox", 0);
    // === Relativity === абберация направления на звёзды при быстром полёте.
    m_bhShader->setUniform3f("u_VelDir", static_cast<float>(dirEff.x),
                             static_cast<float>(dirEff.y),
                             static_cast<float>(dirEff.z));
    m_bhShader->setUniform1f("u_Beta", betaEff);

    m_skyboxDeep->bind(0);
    m_screenQuad->draw();
    m_bhShader->unbind();

    if (isSgra) {
      // S-star swarm: ~250 fast white-blue points orbiting the center
      // (r 0.8-2.5, angle from u_Time). Separate additive star-billboard
      // pass on top of the raytraced frame, depth write off.
      if (!m_sStarsInit) {
        initSStars();
        m_sStarsInit = true;
      }
      std::vector<glm::vec3> sPos;
      std::vector<float> sMags;
      sPos.reserve(m_sStarParams.size());
      sMags.reserve(m_sStarParams.size());
      for (const auto& s : m_sStarParams) {
        float th = s.phase + time * s.omega;
        float c = std::cos(th);
        float si = std::sin(th);
        sPos.emplace_back(s.r * (c * s.u.x + si * s.v.x),
                          s.r * (c * s.u.y + si * s.v.y),
                          s.r * (c * s.u.z + si * s.v.z));
        sMags.push_back(s.mag);
      }
      m_sStars.setStars(sPos, sMags);
      // PH: far plane 1e7 (was 1000): the swarm must not clip when the
      // camera pulls far back; near kept, spawn framing pixel-identical.
      glm::mat4 sProj =
          glm::perspective(glm::radians(m_settings.fovDegrees), aspect, 0.1f, 1e7f);
      glm::vec3 sEye(cp.x, cp.y, cp.z);
      glm::vec3 sFwd(cf.x, cf.y, cf.z);
      glm::vec3 sUp(cu.x, cu.y, cu.z);
      glm::mat4 sView = glm::lookAt(sEye, sEye + sFwd, sUp);
      glm::mat4 sMvp = sProj * sView;
      const float sPixelScale = static_cast<float>(fbHeight) /
          (2.0f * std::tan(glm::radians(m_settings.fovDegrees) * 0.5f));
      m_starShader->bind();
      m_starShader->setUniformMat4f("u_MVP", sMvp);
      m_starShader->setUniformMat4f("u_MV", sView);
      m_starShader->setUniform1f("u_PixelScale", sPixelScale);
      m_starShader->setUniform1f("u_SizeK", 0.045f);
      m_starShader->setUniform1f("u_Time", time);
      m_starShader->setUniform3f("u_Tint", 1.0f, 1.0f, 1.0f);
      glDepthMask(GL_FALSE);
      glDisable(GL_DEPTH_TEST);
      m_sStars.draw();
      glDepthMask(GL_TRUE);
      m_starShader->unbind();
    }
  } else if (m_currentStation->type == StationType::Quasar) {
    // 3C 273 Quasar disk + jets + glow
    m_quasarShader->bind();
    m_quasarShader->setUniform3f("u_CoreColor", 1.0f, 0.85f, 0.65f);
    m_quasarShader->setUniform1f("u_Time", time);
    m_quasarShader->setUniform1f("u_Exposure", m_exposure);
    // Bright star-like core dominates the host, structure preserved (host x0.875).
    m_quasarShader->setUniform1f("u_QCoreK",
                                 (m_currentStation->id == "qso-3c273" ? 1.5f : 1.0f));
    // Close-up zoom from camera distance: spawn -> 1.0 (neutral framing),
    // closer -> magnified shadow for inspection (qso_close helper frame).
    {
      double qd = std::sqrt(cp.x * cp.x + cp.y * cp.y + cp.z * cp.z);
      double qs = m_currentStation->spawnDistanceRs;
      if (qs <= 0.0) qs = 25.0;
      float qzoom =
          static_cast<float>(std::clamp(qs / std::max(qd, 1e-3), 1.0, 40.0));
      m_quasarShader->setUniform1f("u_QZoom", qzoom);
      m_quasarShader->setUniform2f("u_ObjNdc", impNdcX, impNdcY);
      m_quasarShader->setUniform3f("u_CamPar", impParX, impParY, impParZ);
    }

    m_screenQuad->draw();
    m_quasarShader->unbind();
  } else if (m_currentStation->type == StationType::Constellation) {
    // Orion or Ursa Major Constellation lines
    // v3.0.0: clear color is linear (sRGB 0.01/0.015/0.03 decoded with
    // pow(c, 2.2)); the composite applies the single gamma on top.
    glClearColor(0.00004f, 0.00010f, 0.00045f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glm::mat4 proj = glm::perspective(glm::radians(m_settings.fovDegrees), aspect, 0.1f, 1000.0f);
    glm::vec3 eye(cp.x, cp.y, cp.z);
    glm::vec3 fwd(cf.x, cf.y, cf.z);
    glm::vec3 up(cu.x, cu.y, cu.z);
    glm::mat4 view = glm::lookAt(eye, eye + fwd, up);
    glm::mat4 mvp = proj * view;

    const float pixelScale = static_cast<float>(fbHeight) /
        (2.0f * std::tan(glm::radians(m_settings.fovDegrees) * 0.5f));
    m_starShader->bind();
    m_starShader->setUniformMat4f("u_MVP", mvp);
    m_starShader->setUniformMat4f("u_MV", view);
    m_starShader->setUniform1f("u_PixelScale", pixelScale);
    m_starShader->setUniform1f("u_SizeK", 0.22f);
    m_starShader->setUniform1f("u_Time", time);
    m_starShader->setUniform3f("u_Tint", 1.0f, 1.0f, 1.0f);
    m_bgStars.draw();
    m_starShader->unbind();

    m_linesShader->bind();
    m_linesShader->setUniformMat4f("u_MVP", mvp);
    m_linesShader->setUniformMat4f("u_Model", glm::mat4(1.0f));
    m_linesShader->setUniform1f("u_Time", time);

    if (m_currentStation->id == "ori") {
      // Orion: bright cyan lines
      m_linesShader->setUniform3f("u_LineColor", 0.45f, 0.85f, 1.0f);
      m_orionMesh.drawLines();
    } else {
      // Big Dipper: cyan-amber lines
      m_linesShader->setUniform3f("u_LineColor", 0.50f, 0.90f, 1.0f);
      m_umaMesh.drawLines();
    }

    m_linesShader->unbind();

    m_starShader->bind();
    m_starShader->setUniformMat4f("u_MVP", mvp);
    m_starShader->setUniformMat4f("u_MV", view);
    m_starShader->setUniform1f("u_PixelScale", pixelScale);
    m_starShader->setUniform1f("u_SizeK", 0.22f);
    m_starShader->setUniform1f("u_Time", time);
    m_starShader->setUniform3f("u_Tint", 1.0f, 1.0f, 1.0f);
    if (m_currentStation->id == "ori") {
      m_orionStars.draw();
    } else {
      m_umaStars.draw();
    }
    m_starShader->unbind();
  } else if (m_currentStation->type == StationType::Galaxy) {
    // M31 Andromeda Galaxy impostor sprite
    tickSimTime(time);
    m_galaxyShader->bind();
    m_galaxyShader->setUniform1f("u_Time", time);
    m_galaxyShader->setUniform1f("u_SpinAngle", m_simTime * kM31SpinRate);
    m_galaxyShader->setUniform1f("u_Aspect", aspect);

    double dist = std::sqrt(cp.x * cp.x + cp.y * cp.y + cp.z * cp.z);
    double spawn = m_currentStation->spawnDistanceRs;
    float zoom = static_cast<float>(std::clamp(spawn / std::max(dist, 1e-3), 0.2, 4.0));
    m_galaxyShader->setUniform1f("u_Zoom", zoom);
    m_galaxyShader->setUniform1f("u_M31Dist", static_cast<float>(dist));
    m_galaxyShader->setUniform1f("u_Exposure", m_exposure);

    // Per-galaxy look by station id. Defaults = M31 constants 1:1, so an
    // unknown id (and m31 itself) renders exactly as before.
    float galSeed = 0.0f, galArms = 2.0f, galPitch = 3.5f;
    float galBulge = 8.5f, galDust = 1.0f, galArmGain = 1.0f;
    const std::string& galId = m_currentStation->id;
    if (galId == "m51") {
      galSeed = 3.7f; galArms = 2.0f; galPitch = 2.2f;
      galBulge = 4.5f; galDust = 0.7f; galArmGain = 1.2f;
    } else if (galId == "m104") {
      galSeed = 9.1f; galArms = 2.0f; galPitch = 4.2f;
      galBulge = 12.0f; galDust = 1.6f; galArmGain = 0.45f;
    } else if (galId == "mw") {
      // Milky Way from outside: tighter dusty arms, modest bulge.
      galSeed = 5.3f; galArms = 2.0f; galPitch = 2.5f;
      galBulge = 5.0f; galDust = 1.8f; galArmGain = 0.8f;
    }
    m_galaxyShader->setUniform1f("u_GalSeed", galSeed);
    m_galaxyShader->setUniform1f("u_GalArms", galArms);
    m_galaxyShader->setUniform1f("u_GalPitch", galPitch);
    m_galaxyShader->setUniform1f("u_GalBulge", galBulge);
    m_galaxyShader->setUniform1f("u_GalDust", galDust);
    m_galaxyShader->setUniform1f("u_GalArmGain", galArmGain);

    m_screenQuad->draw();
    m_galaxyShader->unbind();

    // Galaxy LOD: NEAR (18 -> 6) volumetric disk starfield, alpha = near.
    // Additive points, no depth write, drawn over the faded impostor.
    // v3.1.0: every galaxy (m31 pattern); buffers are per-station seeds.
    StarPoints* lodStars = nullptr;
    const std::string& lodId = m_currentStation->id;
    if (lodId == "m31") lodStars = &m_m31Stars;
    else if (lodId == "m51") lodStars = &m_m51Stars;
    else if (lodId == "m104") lodStars = &m_m104Stars;
    else if (lodId == "mw") lodStars = &m_mwStars;
    if (lodStars) {
      float dF = static_cast<float>(dist);
      float near = 1.0f - glm::smoothstep(6.0f, 18.0f, dF);
      if (near > 0.003f) {
        glm::mat4 proj = glm::perspective(glm::radians(m_settings.fovDegrees), aspect, 0.1f, 1000.0f);
        glm::vec3 eye(static_cast<float>(cp.x), static_cast<float>(cp.y),
                      static_cast<float>(cp.z));
        glm::vec3 fwd(static_cast<float>(cf.x), static_cast<float>(cf.y),
                      static_cast<float>(cf.z));
        glm::vec3 up(static_cast<float>(cu.x), static_cast<float>(cu.y),
                     static_cast<float>(cu.z));
        glm::mat4 view = glm::lookAt(eye, eye + fwd, up);
        glm::mat4 mvp = proj * view;

        const float pixelScale = static_cast<float>(fbHeight) /
            (2.0f * std::tan(glm::radians(m_settings.fovDegrees) * 0.5f));
        m_m31StarShader->bind();
        m_m31StarShader->setUniformMat4f("u_MVP", mvp);
        m_m31StarShader->setUniformMat4f("u_MV", view);
        m_m31StarShader->setUniform1f("u_PixelScale", pixelScale);
        m_m31StarShader->setUniform1f("u_SizeK", 0.08f);
        m_m31StarShader->setUniform1f("u_GlobalAlpha", near);
        glDepthMask(GL_FALSE);
        glDisable(GL_DEPTH_TEST);
        lodStars->draw();
        glDepthMask(GL_TRUE);
        m_m31StarShader->unbind();
      }
    }
  } else if (m_currentStation->type == StationType::Nebula) {
    if (m_currentStation->id == "m16") {
      // M16 Pillars of Creation in Eagle Nebula
      m_pillarsShader->bind();
      m_pillarsShader->setUniform1f("u_Time", time);
      m_pillarsShader->setUniform1f("u_Aspect", aspect);
      m_pillarsShader->setUniform1f("u_Exposure", m_exposure);
      m_pillarsShader->setUniform2f("u_ObjNdc", impNdcX, impNdcY);
      double kd = std::sqrt(cp.x * cp.x + cp.y * cp.y + cp.z * cp.z);
      double ks = m_currentStation->spawnDistanceRs;
      if (ks <= 0.0) ks = 35.0;
      float kzoom = static_cast<float>(std::clamp(ks / std::max(kd, 1e-3), 0.5, 30.0));
      m_pillarsShader->setUniform1f("u_ObjZoom", kzoom);
      m_pillarsShader->setUniform3f("u_CamPar", impParX, impParY, impParZ);
      m_pillarsShader->setUniform1f("u_InfraredBlend", m_pillarsInfrared);
      m_pillarsShader->setUniform1f("u_PhotoEvapRate", m_pillarsPhotoEvap);
      m_screenQuad->draw();
      m_pillarsShader->unbind();
    } else {
      // M1 Crab Nebula Pulsar Wind Nebula (PWN)
      m_nebulaShader->bind();
      m_nebulaShader->setUniform1f("u_Time", time);
      m_nebulaShader->setUniform1f("u_Aspect", aspect);
      m_nebulaShader->setUniform1f("u_Exposure", m_exposure);
      m_nebulaShader->setUniform2f("u_ObjNdc", impNdcX, impNdcY);
      m_nebulaShader->setUniform1f("u_ObjZoom", 1.0f);
      m_nebulaShader->setUniform3f("u_CamPar", impParX, impParY, impParZ);
      m_nebulaShader->setUniform1f("u_PwnMode", m_crabPwnMode);
      m_nebulaShader->setUniform1f("u_TerminationShock", m_crabTerminationShock);
      m_screenQuad->draw();
      m_nebulaShader->unbind();
    }
  } else if (m_currentStation->type == StationType::Pulsar) {
    // Pulsar impostor sprite + per-pulsar preset. Defaults = Vela 1:1, so
    // psr-vela renders exactly as before (harness byte-identical).
    m_pulsarShader->bind();
    m_pulsarShader->setUniform1f("u_Time", time);
    m_pulsarShader->setUniform1f("u_Aspect", aspect);
    m_pulsarShader->setUniform1f("u_Exposure", m_exposure);
    float psrSpin = 2.5f, psrTilt = 0.38f, psrHalo = 1.0f, psrArcs = 1.0f;
    float psrTintR = 1.0f, psrTintG = 1.0f, psrTintB = 1.0f;
    const std::string& psrId = m_currentStation->id;
    if (psrId == "psr-crab") {
      // Crab: faster, tighter beams, cooler tint (pairs with station m1).
      psrSpin = 6.0f; psrTilt = 0.30f; psrHalo = 1.2f; psrArcs = 0.9f;
      psrTintR = 0.85f; psrTintG = 0.95f; psrTintB = 1.10f;
    } else if (psrId == "sgr-1806") {
      // Magnetar SGR 1806-20: slow rotator, huge loops, amber flare halo.
      psrSpin = 1.1f; psrTilt = 0.55f; psrHalo = 2.2f; psrArcs = 1.7f;
      psrTintR = 1.15f; psrTintG = 0.75f; psrTintB = 0.45f;
    } else if (psrId == "psr-b1913") {
      // Hulse-Taylor binary: brisk spin, rose-violet tint, wide loops.
      psrSpin = 4.2f; psrTilt = 0.62f; psrHalo = 1.3f; psrArcs = 1.2f;
      psrTintR = 1.08f; psrTintG = 0.82f; psrTintB = 1.18f;
    }
    m_pulsarShader->setUniform1f("u_SpinRate", psrSpin);
    m_pulsarShader->setUniform1f("u_MagTilt", psrTilt);
    m_pulsarShader->setUniform3f("u_BeamTint", psrTintR, psrTintG, psrTintB);
    m_pulsarShader->setUniform1f("u_HaloGain", psrHalo);
    m_pulsarShader->setUniform1f("u_ArcScale", psrArcs);
    m_screenQuad->draw();
    m_pulsarShader->unbind();
  } else if (m_currentStation->type == StationType::Kilonova) {
    // Kilonova GW170817 / AT 2017gfo: Binary neutron star merger,
    // spacetime gravitational waves, relativistic jet, and r-process fireball.
    float dt = tickSimTime(time);
    if (m_kilonovaAutoPlay && !m_paused && dt > 0.0f) {
      m_kilonovaPhase += (dt * m_timeScale) * 0.04f;
      if (m_kilonovaPhase > 1.0f) {
        m_kilonovaPhase -= 1.0f;
      }
    }
    m_kilonovaShader->bind();
    m_kilonovaShader->setUniform1f("u_Time", time);
    m_kilonovaShader->setUniform1f("u_Aspect", aspect);
    m_kilonovaShader->setUniform1f("u_Exposure", m_exposure);
    m_kilonovaShader->setUniform1f("u_Phase", m_kilonovaPhase);
    m_kilonovaShader->setUniform2f("u_ObjNdc", impNdcX, impNdcY);
    m_kilonovaShader->setUniform3f("u_CamPar", impParX, impParY, impParZ);
    double kd = std::sqrt(cp.x * cp.x + cp.y * cp.y + cp.z * cp.z);
    double ks = m_currentStation->spawnDistanceRs;
    if (ks <= 0.0) ks = 28.0;
    float kzoom = static_cast<float>(std::clamp(ks / std::max(kd, 1e-3), 0.5, 30.0));
    m_kilonovaShader->setUniform1f("u_ObjZoom", kzoom);
    m_screenQuad->draw();
    m_kilonovaShader->unbind();
  } else if (m_currentStation->type == StationType::Supernova) {
    // Supernova SN 1987A (LMC): Glowing triple rings, hot spot pearls,
    // keyhole debris ejecta, and expanding blast shock wave.
    float dt = tickSimTime(time);
    if (m_supernovaAutoPlay && !m_paused && dt > 0.0f) {
      m_supernovaPhase += (dt * m_timeScale) * 0.035f;
      if (m_supernovaPhase > 1.0f) {
        m_supernovaPhase -= 1.0f;
      }
    }
    m_supernovaShader->bind();
    m_supernovaShader->setUniform1f("u_Time", time);
    m_supernovaShader->setUniform1f("u_Aspect", aspect);
    m_supernovaShader->setUniform1f("u_Exposure", m_exposure);
    m_supernovaShader->setUniform1f("u_Phase", m_supernovaPhase);
    m_supernovaShader->setUniform2f("u_ObjNdc", impNdcX, impNdcY);
    m_supernovaShader->setUniform3f("u_CamPar", impParX, impParY, impParZ);
    double kd = std::sqrt(cp.x * cp.x + cp.y * cp.y + cp.z * cp.z);
    double ks = m_currentStation->spawnDistanceRs;
    if (ks <= 0.0) ks = 26.0;
    float kzoom = static_cast<float>(std::clamp(ks / std::max(kd, 1e-3), 0.5, 30.0));
    m_supernovaShader->setUniform1f("u_ObjZoom", kzoom);
    m_screenQuad->draw();
    m_supernovaShader->unbind();
  } else if (m_currentStation->type == StationType::TidalDisruption) {
    // Tidal Disruption Event AT2019qiz: Relativistic spaghettification stream,
    // apsidal shock collisions, super-Eddington accretion flare, and t^-5/3 fallback cooling.
    float dt = tickSimTime(time);
    if (m_tdeAutoPlay && !m_paused && dt > 0.0f) {
      m_tdePhase += (dt * m_timeScale) * 0.035f;
      if (m_tdePhase > 1.0f) {
        m_tdePhase -= 1.0f;
      }
    }
    m_tdeShader->bind();
    m_tdeShader->setUniform1f("u_Time", time);
    m_tdeShader->setUniform1f("u_Aspect", aspect);
    m_tdeShader->setUniform1f("u_Exposure", m_exposure);
    m_tdeShader->setUniform1f("u_Phase", m_tdePhase);
    m_tdeShader->setUniform2f("u_ObjNdc", impNdcX, impNdcY);
    m_tdeShader->setUniform3f("u_CamPar", impParX, impParY, impParZ);
    double kd = std::sqrt(cp.x * cp.x + cp.y * cp.y + cp.z * cp.z);
    double ks = m_currentStation->spawnDistanceRs;
    if (ks <= 0.0) ks = 28.0;
    float kzoom = static_cast<float>(std::clamp(ks / std::max(kd, 1e-3), 0.5, 30.0));
    m_tdeShader->setUniform1f("u_ObjZoom", kzoom);
    m_screenQuad->draw();
    m_tdeShader->unbind();
  } else if (m_currentStation->type == StationType::StarCluster) {
    // v3.1.0 Deep Field: globular cluster ball (m13). Points only over a
    // linear-space dark clear (same triple as the constellation branch);
    // bloom gives the core its glow. Fly between the stars by hand.
    glClearColor(0.00004f, 0.00010f, 0.00045f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glm::mat4 proj = glm::perspective(glm::radians(m_settings.fovDegrees), aspect, 0.1f, 1000.0f);
    glm::vec3 eye(cp.x, cp.y, cp.z);
    glm::vec3 fwd(cf.x, cf.y, cf.z);
    glm::vec3 up(cu.x, cu.y, cu.z);
    glm::mat4 view = glm::lookAt(eye, eye + fwd, up);
    glm::mat4 mvp = proj * view;

    const float pixelScale = static_cast<float>(fbHeight) /
        (2.0f * std::tan(glm::radians(m_settings.fovDegrees) * 0.5f));
    m_starShader->bind();
    m_starShader->setUniformMat4f("u_MVP", mvp);
    m_starShader->setUniformMat4f("u_MV", view);
    m_starShader->setUniform1f("u_PixelScale", pixelScale);
    m_starShader->setUniform1f("u_MaxPx", 24.0f);
    m_starShader->setUniform1f("u_SizeK", 0.14f);
    m_starShader->setUniform3f("u_Tint", 1.0f, 1.0f, 1.0f);
    m_clusterStars.draw();
    // v3.6.0: яркие гиганты ядра (тёплый оттенок, поменьше).
    m_starShader->setUniform1f("u_MaxPx", 34.0f);
    m_starShader->setUniform1f("u_SizeK", 0.26f);
    m_starShader->setUniform3f("u_Tint", 1.0f, 0.88f, 0.70f);
    m_clusterBright.draw();
      // v3.6.0: Hercules Prime (M13) — основная звезда + планета на орбите.
      // Масштаб согласован с кластером: орбита 4.6, планета 0.22 — мелкая
      // экзопланета, а не «тело крупнее скопления».
      if (m_currentStation->id == "m13") {
        double sim = m_simTime;
        double a = sim * 0.06 + 0.4;
        Vec3 hbPos(4.6 * std::cos(a), 0.9 * std::sin(a * 0.7),
                   4.6 * std::sin(a));
      auto drawPlanet = [&](const Vec3& p, double radius, int type, int body,
                            float seed, const Vec3& ca, const Vec3& cb) {
        glm::vec3 bpos(static_cast<float>(p.x), static_cast<float>(p.y),
                       static_cast<float>(p.z));
        glm::mat4 model =
            glm::translate(glm::mat4(1.0f), bpos) *
            glm::scale(glm::mat4(1.0f), glm::vec3(static_cast<float>(radius)));
        m_planetShader->setUniformMat4f("u_Model", model);
        m_planetShader->setUniform1i("u_Type", type);
        m_planetShader->setUniform1i("u_Body", body);
        m_planetShader->setUniform1f("u_Seed", seed);
        m_planetShader->setUniform3f("u_ColA", static_cast<float>(ca.x),
                                     static_cast<float>(ca.y),
                                     static_cast<float>(ca.z));
        m_planetShader->setUniform3f("u_ColB", static_cast<float>(cb.x),
                                     static_cast<float>(cb.y),
                                     static_cast<float>(cb.z));
        m_planetShader->setUniform1f("u_Spot", 0.0f);
        m_planetShader->setUniform1f("u_Clouds", body == 12 ? 0.45f : 0.0f);
        m_planetShader->setUniform1f("u_SpinAngle", 0.0f);
        m_planetShader->setUniform1f("u_Radius", static_cast<float>(radius));
        m_planetShader->setUniform1f("u_Terraform", body == 12 ? 1.0f : 0.0f);
        m_planetShader->setUniform4f("u_Wake", 0.0f, 1.0f, 0.0f, 0.0f);
        m_planetShader->setUniform1i("u_RingOn", 0);
        m_planetShader->setUniform1f("u_RingInner", 0.0f);
        m_planetShader->setUniform1f("u_RingOuter", 0.0f);
        m_planetShader->setUniform1f("u_RingTilt", 0.0f);
        m_planetShader->setUniform1i("u_MoonOccN", 0);
        m_sphere.draw();
      };
      m_planetShader->bind();
      m_planetShader->setUniformMat4f("u_MVP", mvp);
      m_planetShader->setUniform1f("u_Time", time);
      m_planetShader->setUniform1f("u_Exposure", m_exposure);
      m_planetShader->setUniform3f("u_CamPos", static_cast<float>(cp.x),
                                   static_cast<float>(cp.y),
                                   static_cast<float>(cp.z));
      // v5.1.0: Hercules-b exoplanet rendered with turquoise archipelagos, flora and clouds
      drawPlanet(hbPos, 0.22, 2, 12, 3.0f, Vec3(0.04, 0.18, 0.40),
                 Vec3(0.18, 0.56, 0.30));
      // v3.6.0: сайт колонии на Hercules b — каталог + кольцо-маркер.
      m_colonySites.push_back(ColonySite{"hercules-b", "Hercules b", "m13", hbPos,
                                         1.5f});
      if (hasColony("hercules-b")) {
        m_ringShader->bind();
        m_ringShader->setUniformMat4f("u_MVP", mvp);
        glm::vec3 hbp(static_cast<float>(hbPos.x), static_cast<float>(hbPos.y),
                      static_cast<float>(hbPos.z));
        glm::mat4 ringModel =
            glm::translate(glm::mat4(1.0f), hbp) *
            glm::scale(glm::mat4(1.0f), glm::vec3(1.0f / 2.7f));
        m_ringShader->setUniformMat4f("u_Model", ringModel);
        m_ringShader->setUniform1f("u_Seed", 2.0f);
        m_ringShader->setUniform1f("u_Time", time);
        m_ringShader->setUniform3f("u_Center", hbp.x, hbp.y, hbp.z);
        m_ringShader->setUniform3f("u_ColA", 1.0f, 0.8f, 0.5f);
        m_ringShader->setUniform1f("u_PlanetR", 0.0f);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        m_saturnRing.draw();
        glDisable(GL_BLEND);
        m_planetShader->bind();
      }
      m_planetShader->unbind();
    }
    m_starShader->unbind();
  } else if (m_currentStation->type == StationType::SolarSystem) {
    float dt = tickSimTime(time);
    m_sol.update(m_simTime);
    m_lastBodies = m_sol.bodies();
    if (!m_voyagerRelicTried) {
      m_voyagerRelicTried = true;
      m_voyagerRelic.load("res/models/voyager.obj");
      m_voyagerRelic.loadTextures("res/models/voyager");
    }
    if (!m_paused && dt > 0.0f) updateCustom(dt * m_timeScale);

    glm::mat4 proj = glm::perspective(glm::radians(m_settings.fovDegrees), aspect, 0.1f, 1000.0f);
    glm::vec3 eye(cp.x, cp.y, cp.z);
    glm::vec3 fwd(cf.x, cf.y, cf.z);
    glm::vec3 up(cu.x, cu.y, cu.z);
    glm::mat4 view = glm::lookAt(eye, eye + fwd, up);
    glm::mat4 mvp = proj * view;

    glClearColor(0.004f, 0.005f, 0.009f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);

    m_skyShader->bind();
    m_skyShader->setUniform3f("u_CamFwd", static_cast<float>(cf.x),
                              static_cast<float>(cf.y), static_cast<float>(cf.z));
    m_skyShader->setUniform3f("u_CamRight", static_cast<float>(cr.x),
                              static_cast<float>(cr.y), static_cast<float>(cr.z));
    m_skyShader->setUniform3f("u_CamUp", static_cast<float>(cu.x),
                              static_cast<float>(cu.y), static_cast<float>(cu.z));
    m_skyShader->setUniform1f("u_Aspect", aspect);
    m_skyShader->setUniform1f("u_FovY", glm::radians(m_settings.fovDegrees));
    m_skyShader->setUniform1i("u_Sky", 0);
    // === Relativity === абберация направления на звёзды при быстром полёте.
    m_skyShader->setUniform3f("u_VelDir", static_cast<float>(dirEff.x),
                              static_cast<float>(dirEff.y),
                              static_cast<float>(dirEff.z));
    m_skyShader->setUniform1f("u_Beta", betaEff);
    m_skyShader->setUniform1f("u_Exposure", m_exposure);
    m_skyboxLocal->bind(0);
    glDepthMask(GL_FALSE);
    m_screenQuad->draw();
    glDepthMask(GL_TRUE);
    m_skyShader->unbind();

    m_linesShader->bind();
    m_linesShader->setUniformMat4f("u_MVP", mvp);
    m_linesShader->setUniformMat4f("u_Model", glm::mat4(1.0f));
    m_linesShader->setUniform3f("u_LineColor", 0.45f, 0.55f, 0.75f);
    if (m_showOrbits) {
      m_orbits.drawLines();
    }

    if (m_showBelt) {
      m_linesShader->setUniformMat4f("u_Model", glm::rotate(glm::mat4(1.0f), time * 0.02f,
                                                            glm::vec3(0.0f, 1.0f, 0.0f)));
      // Belt shimmer: subtle per-frame glint of the whole belt
      // (fixed phase at fixed time, screenshots stay deterministic).
      // v3.2.0: per-point colour dimmed to match the 5200-point density.
      float beltTw = 0.85f + 0.15f * std::sin(time * 2.3f);
      m_linesShader->setUniform3f("u_LineColor", 0.30f * beltTw, 0.25f * beltTw, 0.20f * beltTw);
      glEnable(GL_BLEND);
      glBlendFunc(GL_ONE, GL_ONE);
      m_belt.draw();
      glDisable(GL_BLEND);
    }
    m_linesShader->unbind();

    if (m_showPlanets) {
    m_frameStats = FrameStats{};
    m_planetShader->bind();
    m_planetShader->setUniformMat4f("u_MVP", mvp);
    m_planetShader->setUniform1f("u_Time", time);
    m_planetShader->setUniform1f("u_Exposure", m_exposure);
    m_planetShader->setUniform3f("u_CamPos", static_cast<float>(cp.x),
                                 static_cast<float>(cp.y), static_cast<float>(cp.z));
    m_planetShader->setUniform1i("u_PlanetAtmosphere", m_settings.planetAtmosphere ? 1 : 0);
    bindEarthMap();
    const float fovHalfRad = glm::radians(m_settings.fovDegrees) * 0.5f;
    const float tanFovHalf = std::max(std::tan(fovHalfRad), 1e-4f);
    const float screenProjK = static_cast<float>(fbHeight) / (2.0f * tanFovHalf);

    for (const auto& body : m_lastBodies) {
      const PlanetDef* def = body.def;
      if (!def) continue;
      // Voyager 1 is a probe, not a planet: the relic mesh drawn at dock-voyager
      // replaces the gold placeholder sphere whenever it is on screen.
      if (def->id == "voyager1" && m_voyagerRelic.ready() && warpdrive::dockSitesVisible()) {
        continue;
      }
      glm::vec3 bpos(static_cast<float>(body.pos.x),
                     static_cast<float>(body.pos.y),
                     static_cast<float>(body.pos.z));
      glm::vec3 toBody = bpos - eye;
      float dist = glm::length(toBody);
      float forwardDist = glm::dot(toBody, fwd);

      // Frustum culling: sphere strictly behind the camera near plane
      if (forwardDist < -def->radius - 0.1f) {
        m_frameStats.culledBodies++;
        continue;
      }

      // Projected screen size in pixels
      float projPixels = (def->radius / std::max(dist, 0.01f)) * screenProjK;

      // Sub-pixel culling: if diameter is under 0.25 pixels and distant, cull drawing
      if (projPixels < 0.25f && dist > 150.0f) {
        m_frameStats.culledBodies++;
        continue;
      }

      m_frameStats.drawnBodies++;

      glm::mat4 model = glm::translate(glm::mat4(1.0f), bpos) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(def->radius));
      m_planetShader->setUniformMat4f("u_Model", model);
      m_planetShader->setUniform1i("u_Type", def->type);
      m_planetShader->setUniform1i("u_Body", def->detail);
      m_planetShader->setUniform1f("u_Seed", def->seed);
      glm::vec3 colA = glm::vec3(static_cast<float>(def->colA.x),
                                 static_cast<float>(def->colA.y),
                                 static_cast<float>(def->colA.z));
      glm::vec3 colB = glm::vec3(static_cast<float>(def->colB.x),
                                 static_cast<float>(def->colB.y),
                                 static_cast<float>(def->colB.z));
      // Terraformed worlds visibly greening, developing shorelines & cloud cover (v5.1.0).
      float atmo = 0.0f, bio = 0.0f;
      colonyTerraformState(colonyStage(m_colonyStages, def->id), atmo, bio);
      colA = glm::mix(colA, glm::vec3(0.22f, 0.46f, 0.24f), bio * 0.75f);
      colB = glm::mix(colB, glm::vec3(0.08f, 0.30f, 0.58f), atmo * 0.70f);
      const float terraform = std::clamp(0.55f * bio + 0.45f * atmo, 0.0f, 1.0f);
      const float baseClouds = (def->id == "earth") ? 0.55f : 0.0f;
      const float clouds = std::max(baseClouds, atmo * 0.58f);
      const float spinAngle = def->spinRate * m_simTime;
      m_planetShader->setUniform3f("u_ColA", colA.x, colA.y, colA.z);
      m_planetShader->setUniform3f("u_ColB", colB.x, colB.y, colB.z);
      m_planetShader->setUniform1f("u_Spot", def->id == "jupiter" ? 1.0f : 0.0f);
      m_planetShader->setUniform1f("u_Clouds", clouds);
      m_planetShader->setUniform1f("u_SpinAngle", spinAngle);
      m_planetShader->setUniform1f("u_Terraform", terraform);
      // Low-altitude flight wake over liquid worlds (Earth, Titan methane seas, terraformed ocean worlds)
      glm::vec4 wakeParam(0.0f, 1.0f, 0.0f, 0.0f);
      const bool hasLiquidSurface =
          (def->id == "earth" || def->id == "titan" || terraform > 0.20f);
      if (hasLiquidSurface && warpdrive::shipVisible()) {
        const glm::vec3 shipRel(warpdrive::shipX() - bpos.x,
                                warpdrive::shipY() - bpos.y,
                                warpdrive::shipZ() - bpos.z);
        const float shipDist = glm::length(shipRel);
        const float skimBand = def->radius * 0.22f;
        if (shipDist > 1e-4f && shipDist < def->radius + skimBand) {
          const float altK = 1.0f - std::clamp((shipDist - def->radius) / std::max(skimBand, 1e-4f), 0.0f, 1.0f);
          glm::vec3 localDir = shipRel / shipDist;
          if (spinAngle != 0.0f) {
            const float c = std::cos(spinAngle);
            const float s = std::sin(spinAngle);
            localDir = glm::vec3(c * localDir.x + s * localDir.z, localDir.y,
                                 -s * localDir.x + c * localDir.z);
          }
          wakeParam = glm::vec4(localDir, altK);
        }
      }
      m_planetShader->setUniform4f("u_Wake", wakeParam.x, wakeParam.y, wakeParam.z, wakeParam.w);
      // Relief bump mapping LOD: skip multi-tap procedural noise when body is small on screen
      bool enableRelief = m_settings.planetRelief && (projPixels >= 32.0f);
      m_planetShader->setUniform1i("u_PlanetRelief", enableRelief ? 1 : 0);
      // v3.2.0 ring-shadow set (only Saturn has u_RingOn == 1).
      m_planetShader->setUniform1f("u_Radius", def->radius);
      m_planetShader->setUniform1i("u_RingOn", def->hasRing ? 1 : 0);
      m_planetShader->setUniform1f("u_RingInner", def->ringInner);
      m_planetShader->setUniform1f("u_RingOuter", def->ringOuter);
      m_planetShader->setUniform1f("u_RingTilt", def->ringTilt);
      // v3.2.0: moon transit shadows — collect this body's moons from the
      // same snapshot the moon spheres are drawn from (Jupiter: 4
      // Galileans, Saturn: Titan). Sun-at-origin convention, see
      // planet.frag moonShadow().
      int occN = 0;
      for (const auto& mb : m_lastBodies) {
        if (occN >= 5) break;
        if (!mb.def || mb.def->parentId != def->id) continue;
        const std::string occName = "u_MoonOcc[" + std::to_string(occN) + "]";
        m_planetShader->setUniform4f(occName.c_str(),
                                     static_cast<float>(mb.pos.x - bpos.x),
                                     static_cast<float>(mb.pos.y - bpos.y),
                                     static_cast<float>(mb.pos.z - bpos.z),
                                     mb.def->radius);
        ++occN;
      }
      m_planetShader->setUniform1i("u_MoonOccN", occN);
      if (m_settings.planetHiResMesh && m_sphereHiRes.ready() && def->type != 0 && (projPixels >= 28.0f)) {
        m_frameStats.hiResBodies++;
        m_sphereHiRes.draw();
      } else {
        m_frameStats.standardBodies++;
        m_sphere.draw();
      }
      if (def->hasRing) {
        m_ringShader->bind();
        m_ringShader->setUniformMat4f("u_MVP", mvp);
        // v3.2.0: per-body ring tilt (Saturn 0.45 default, Uranus ~vertical
        // at 1.5) and mesh scale so ringOuter lands on the def value:
        // Saturn 2.7/2.7 = 1.0 (bit-identical), Uranus 1.80/2.7 = 0.667.
        glm::mat4 ringModel = glm::translate(glm::mat4(1.0f), bpos) *
                              glm::rotate(glm::mat4(1.0f), def->ringTilt, glm::vec3(1.0f, 0.0f, 0.0f)) *
                              glm::scale(glm::mat4(1.0f), glm::vec3(def->ringOuter / 2.7f));
        // Rings ride with the planet spin (purely visual: stripes are
        // radial). Skipped at zero angle to keep the matrix bit-exact.
        float ringSpin = def->spinRate * m_simTime;
        if (ringSpin != 0.0f) {
          ringModel = ringModel *
                      glm::rotate(glm::mat4(1.0f), ringSpin, glm::vec3(0.0f, 1.0f, 0.0f));
        }
        m_ringShader->setUniformMat4f("u_Model", ringModel);
        m_ringShader->setUniform1f("u_Seed", def->seed);
        m_ringShader->setUniform1f("u_Time", time);
        m_ringShader->setUniform3f("u_Center", static_cast<float>(bpos.x),
                                  static_cast<float>(bpos.y),
                                  static_cast<float>(bpos.z));
        if (def->id == "uranus") {
          m_ringShader->setUniform3f("u_ColA", 0.55f, 0.62f, 0.68f);
        } else {
          m_ringShader->setUniform3f("u_ColA", 0.8f, 0.72f, 0.6f);
        }
        // v3.2.0: planet eclipse on the ring (sun at the world origin).
        m_ringShader->setUniform1f("u_PlanetR", def->radius);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        m_saturnRing.draw();
        glDisable(GL_BLEND);
        m_planetShader->bind();
      }
    }
    for (const auto& custom : m_custom) {
      glm::vec3 cpos(static_cast<float>(custom.pos.x),
                     static_cast<float>(custom.pos.y),
                     static_cast<float>(custom.pos.z));
      glm::vec3 toCustom = cpos - eye;
      float dist = glm::length(toCustom);
      float forwardDist = glm::dot(toCustom, fwd);
      if (forwardDist < -custom.radius - 0.1f) {
        m_frameStats.culledBodies++;
        continue;
      }
      float projPixels = (custom.radius / std::max(dist, 0.01f)) * screenProjK;
      if (projPixels < 0.25f && dist > 150.0f) {
        m_frameStats.culledBodies++;
        continue;
      }
      m_frameStats.drawnBodies++;

      glm::mat4 model = glm::translate(glm::mat4(1.0f), cpos) *
                        glm::scale(glm::mat4(1.0f), glm::vec3(custom.radius));
      m_planetShader->setUniformMat4f("u_Model", model);
      // v3.2.0 editor: surface type from the palette (rock/rocky/moon/gas/
      // star), secondary colour, world radius (ring shadow + close detail).
      m_planetShader->setUniform1i("u_Type", custom.type);
      m_planetShader->setUniform1i("u_Body", custom.detail);
      m_planetShader->setUniform1f("u_Seed", custom.seed);
      m_planetShader->setUniform3f("u_ColA", static_cast<float>(custom.color.x),
                                   static_cast<float>(custom.color.y),
                                   static_cast<float>(custom.color.z));
      m_planetShader->setUniform3f("u_ColB", static_cast<float>(custom.colorB.x),
                                   static_cast<float>(custom.colorB.y),
                                   static_cast<float>(custom.colorB.z));
      m_planetShader->setUniform1f("u_Radius", custom.radius);
      m_planetShader->setUniform1f("u_Spot", 0.0f);
      m_planetShader->setUniform1f("u_Clouds", 0.0f);
      m_planetShader->setUniform1f("u_SpinAngle", 0.0f);
      m_planetShader->setUniform1i("u_MoonOccN", 0);
      bool enableRelief = m_settings.planetRelief && (projPixels >= 32.0f);
      m_planetShader->setUniform1i("u_PlanetRelief", enableRelief ? 1 : 0);
      bool customRing = custom.ringOuter > 0.0f;
      m_planetShader->setUniform1i("u_RingOn", customRing ? 1 : 0);
      if (customRing) {
        float ringScale = custom.ringOuter / 2.7f;
        m_planetShader->setUniform1f("u_RingInner", 1.7f * ringScale);
        m_planetShader->setUniform1f("u_RingOuter", custom.ringOuter);
        m_planetShader->setUniform1f("u_RingTilt", 0.45f);
      }
      if (m_settings.planetHiResMesh && m_sphereHiRes.ready() && custom.type != 0 && (projPixels >= 28.0f)) {
        m_frameStats.hiResBodies++;
        m_sphereHiRes.draw();
      } else {
        m_frameStats.standardBodies++;
        m_sphere.draw();
      }
      if (customRing) {
        m_ringShader->bind();
        m_ringShader->setUniformMat4f("u_MVP", mvp);
        glm::mat4 ringModel = glm::translate(glm::mat4(1.0f), cpos) *
                              glm::rotate(glm::mat4(1.0f), 0.45f, glm::vec3(1.0f, 0.0f, 0.0f)) *
                              glm::scale(glm::mat4(1.0f), glm::vec3(custom.ringOuter / 2.7f));
        m_ringShader->setUniformMat4f("u_Model", ringModel);
        m_ringShader->setUniform1f("u_Seed", custom.seed);
        m_ringShader->setUniform1f("u_Time", time);
        m_ringShader->setUniform3f("u_Center", cpos.x, cpos.y, cpos.z);
        m_ringShader->setUniform3f("u_ColA",
                                   static_cast<float>(custom.color.x) * 0.9f + 0.08f,
                                   static_cast<float>(custom.color.y) * 0.9f + 0.08f,
                                   static_cast<float>(custom.color.z) * 0.9f + 0.08f);
        m_ringShader->setUniform1f("u_PlanetR", custom.radius);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        m_saturnRing.draw();
        glDisable(GL_BLEND);
        m_planetShader->bind();
      }
    }
    m_planetShader->unbind();

    // v3.6.0: сайт колонии на Марсе — кольцо-маркер (виден при сближении;
    // AppGL показывает подсказку [C] в hint-радиусе radius*8+2.5).
    // Registered colony sites in catalog: {"mars", "Mars", "sol"} and {"hercules-b", "Hercules b", "m13"}
    for (const auto& body : m_lastBodies) {
      if (body.def && colonyWorld(body.def->id)) {
        const std::string stId = (body.def->id == "hercules-b") ? "m13" : "sol";
        m_colonySites.push_back(ColonySite{body.def->id, body.def->name, stId, body.pos, body.def->radius});
      }
    }
    if (hasColony("mars") || !m_colonies.empty() || !m_colonyStages.empty()) {
      for (const auto& site : m_colonySites) {
        if (!hasColony(site.id)) continue;
      for (const auto& body : m_lastBodies) {
        if (body.def && body.def->id == site.id) {
          glm::vec3 mpos(static_cast<float>(body.pos.x),
                         static_cast<float>(body.pos.y),
                         static_cast<float>(body.pos.z));
          m_ringShader->bind();
          m_ringShader->setUniformMat4f("u_MVP", mvp);
          glm::mat4 ringModel =
              glm::translate(glm::mat4(1.0f), mpos) *
              glm::scale(glm::mat4(1.0f), glm::vec3(1.0f / 2.7f));
          m_ringShader->setUniformMat4f("u_Model", ringModel);
          m_ringShader->setUniform1f("u_Seed", 1.0f);
          m_ringShader->setUniform1f("u_Time", time);
          m_ringShader->setUniform3f("u_Center", mpos.x, mpos.y, mpos.z);
          glm::vec3 ringCol(1.0f, 0.8f, 0.5f);
          if (site.id == "moon") ringCol = glm::vec3(0.7f, 0.9f, 1.0f);
          else if (site.id == "europa") ringCol = glm::vec3(0.3f, 0.95f, 1.0f);
          else if (site.id == "titan") ringCol = glm::vec3(1.0f, 0.85f, 0.25f);
          else if (site.id == "mercury") ringCol = glm::vec3(1.0f, 0.55f, 0.20f);
          else if (site.id == "ganymede") ringCol = glm::vec3(0.75f, 0.55f, 1.0f);
          else if (site.id == "callisto") ringCol = glm::vec3(0.85f, 0.90f, 0.85f);
          else if (site.id == "hercules-b") ringCol = glm::vec3(1.0f, 0.35f, 0.95f);
          m_ringShader->setUniform3f("u_ColA", ringCol.x, ringCol.y, ringCol.z);
          m_ringShader->setUniform1f("u_PlanetR", 0.0f);
          glEnable(GL_BLEND);
          glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
          m_saturnRing.draw();
          glDisable(GL_BLEND);
          break;
        }
      }
    }
  }

    // Halley ion tail: additive ellipsoid oriented anti-sunward.
    {
      glm::vec3 cometPos(0.0f);
      const PlanetDef* cometDef = nullptr;
      for (const auto& body : m_lastBodies) {
        if (body.def && body.def->id == "halley") {
          cometPos = glm::vec3(static_cast<float>(body.pos.x),
                               static_cast<float>(body.pos.y),
                               static_cast<float>(body.pos.z));
          cometDef = body.def;
          break;
        }
      }
      if (cometDef != nullptr) {
        float distToSun = glm::length(cometPos);
        glm::vec3 tailDir(1.0f, 0.0f, 0.0f);
        if (distToSun > 1e-3f) {
          tailDir = cometPos / distToSun;
        }
        glm::vec3 tmpUp(0.0f, 1.0f, 0.0f);
        if (std::abs(glm::dot(tailDir, tmpUp)) > 0.99f) {
          tmpUp = glm::vec3(1.0f, 0.0f, 0.0f);
        }
        glm::vec3 bx = tailDir;
        glm::vec3 by = glm::normalize(glm::cross(tmpUp, bx));
        glm::vec3 bz = glm::cross(bx, by);
        float len = 2.0f + 40.0f / std::max(distToSun, 1.0f);
        glm::mat4 basis(1.0f);
        basis[0] = glm::vec4(bx, 0.0f);
        basis[1] = glm::vec4(by, 0.0f);
        basis[2] = glm::vec4(bz, 0.0f);
        m_cometShader->bind();
        m_cometShader->setUniformMat4f("u_MVP", mvp);
        m_cometShader->setUniform1f("u_Seed", cometDef->seed);
        m_cometShader->setUniform1f("u_Exposure", m_exposure);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        // Ion tail: long straight thin blue spike anti-sunward.
        glm::mat4 ionModel = glm::translate(glm::mat4(1.0f), cometPos) *
                             basis *
                             glm::scale(glm::mat4(1.0f), glm::vec3(len, 0.5f, 0.5f));
        m_cometShader->setUniformMat4f("u_Model", ionModel);
        m_cometShader->setUniform3f("u_ColA", 0.45f, 0.70f, 1.0f);
        m_sphere.draw();
        // Dust tail: shorter warm-white fan, tilted off the ion axis.
        glm::vec3 dustDir = glm::normalize(tailDir * 0.92f + glm::vec3(0.0f, 0.28f, 0.14f));
        glm::vec3 dby = glm::normalize(glm::cross(tmpUp, dustDir));
        glm::vec3 dbz = glm::cross(dustDir, dby);
        glm::mat4 dustBasis(1.0f);
        dustBasis[0] = glm::vec4(dustDir, 0.0f);
        dustBasis[1] = glm::vec4(dby, 0.0f);
        dustBasis[2] = glm::vec4(dbz, 0.0f);
        glm::mat4 dustModel = glm::translate(glm::mat4(1.0f), cometPos) *
                              dustBasis *
                              glm::scale(glm::mat4(1.0f), glm::vec3(len * 0.45f, 1.6f, 0.9f));
        m_cometShader->setUniformMat4f("u_Model", dustModel);
        m_cometShader->setUniform3f("u_ColA", 1.0f, 0.93f, 0.80f);
        m_sphere.draw();
        glDisable(GL_BLEND);
        m_cometShader->unbind();
      }
    }
    // Sun corona shell: additive 1.5x-radius halo with prominence tongues
    // (sun_corona.frag, centre transparent so the disc shows through).
    {
      glm::vec3 sunPos(0.0f);
      float sunR = 0.0f;
      for (const auto& body : m_lastBodies) {
        if (body.def && body.def->id == "sun") {
          sunPos = glm::vec3(static_cast<float>(body.pos.x),
                             static_cast<float>(body.pos.y),
                             static_cast<float>(body.pos.z));
          sunR = body.def->radius;
          break;
        }
      }
      if (sunR > 0.0f) {
        static std::unique_ptr<Shader> s_sunCorona;
        if (!s_sunCorona) {
          s_sunCorona = std::make_unique<Shader>("shaders/planet.vert",
                                                 "shaders/sun_corona.frag");
        }
        glm::mat4 coronaModel =
            glm::translate(glm::mat4(1.0f), sunPos) *
            glm::scale(glm::mat4(1.0f), glm::vec3(sunR * 1.5f));
        s_sunCorona->bind();
        s_sunCorona->setUniformMat4f("u_MVP", mvp);
        s_sunCorona->setUniformMat4f("u_Model", coronaModel);
        s_sunCorona->setUniform1f("u_Time", time);
        s_sunCorona->setUniform3f("u_CamPos", static_cast<float>(cp.x),
                                  static_cast<float>(cp.y),
                                  static_cast<float>(cp.z));
        s_sunCorona->setUniform1f("u_Exposure", m_exposure);
        s_sunCorona->setUniform1f("u_Seed", 1.0f);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        m_sphere.draw();
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        s_sunCorona->unbind();
      }
    }
    }
    glDisable(GL_DEPTH_TEST);
  }
}

}  // namespace astro
