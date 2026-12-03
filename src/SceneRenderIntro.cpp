#include "SceneManager.h"
#include "Kerr.h"

#include "GLCompat.h"
#include "ObjModel.h"
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

namespace astro {

bool SceneManager::captureEarthCheck(const std::string& outDir) {
  std::filesystem::create_directories(outDir);
  m_planetShader->bind();
  bindEarthMap();
  if (m_earthMapTex == 0 || glIsTexture(m_earthMapTex) != GL_TRUE) return false;
  int width = 0, height = 0;
  glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
  glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
  if (width != 5400 || height != 2700) return false;
  std::vector<unsigned char> map(static_cast<size_t>(width) * height * 4);
  glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, map.data());
  struct Landmark { const char* name; float lat, lon; bool land; };
  const Landmark landmarks[] = {
      {"Sahara", 25.0f, 15.0f, true}, {"Brazil", -12.0f, -52.0f, true},
      {"North America", 40.0f, -100.0f, true}, {"Asia", 45.0f, 100.0f, true},
      {"Australia", -25.0f, 135.0f, true}, {"Greenland", 72.0f, -40.0f, true},
      {"Antarctica", -80.0f, 30.0f, true}, {"Pacific", 0.0f, -140.0f, false},
      {"Atlantic", 0.0f, -30.0f, false}, {"Indian Ocean", -25.0f, 75.0f, false}};
  bool ok = true;
  for (const auto& p : landmarks) {
    const int x = static_cast<int>((p.lon / 360.0f + 0.5f) * width);
    const int y = static_cast<int>((0.5f - p.lat / 180.0f) * height);
    const bool land = map[(static_cast<size_t>(y) * width + x) * 4 + 3] > 127;
    std::cout << "Earth landmark " << p.name << ": " << (land == p.land ? "PASS" : "FAIL") << "\n";
    ok = land == p.land && ok;
  }
  m_planetShader->unbind();

  constexpr int shotWidth = 1600, shotHeight = 1066;
  const glm::vec3 center(0.0f, 0.0f, 25.0f);
  const glm::vec3 eye = center + glm::vec3(0.0f, 0.0f, -4.0f);
  const glm::mat4 model = glm::translate(glm::mat4(1.0f), center);
  const glm::mat4 projection = glm::perspective(glm::radians(35.0f),
      static_cast<float>(shotWidth) / shotHeight, 0.1f, 100.0f);
  const glm::mat4 view = glm::lookAt(eye, center, glm::vec3(0.0f, 1.0f, 0.0f));
  auto capture = [&](float longitude, float clouds, float spinOffset) {
    m_postFx.beginScene(shotWidth, shotHeight);
    glViewport(0, 0, shotWidth, shotHeight);
    glClearColor(0.003f, 0.004f, 0.007f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    m_planetShader->bind();
    bindEarthMap();
    m_planetShader->setUniformMat4f("u_MVP", projection * view);
    m_planetShader->setUniformMat4f("u_Model", model);
    m_planetShader->setUniform1i("u_Type", 2);
    m_planetShader->setUniform1i("u_Body", 4);
    m_planetShader->setUniform1f("u_Time", 0.0f);
    m_planetShader->setUniform1f("u_Seed", 4.0f);
    m_planetShader->setUniform3f("u_CamPos", eye);
    m_planetShader->setUniform1f("u_Exposure", 1.0f);
    m_planetShader->setUniform1f("u_Radius", 1.0f);
    m_planetShader->setUniform1f("u_SpinAngle", glm::radians(longitude - 90.0f) + spinOffset);
    m_planetShader->setUniform1f("u_Spot", 0.0f);
    m_planetShader->setUniform1f("u_Clouds", clouds);
    m_planetShader->setUniform1f("u_Terraform", 0.0f);
    m_planetShader->setUniform4f("u_Wake", 0.0f, 1.0f, 0.0f, 0.0f);
    m_planetShader->setUniform1i("u_RingOn", 0);
    m_planetShader->setUniform1i("u_MoonOccN", 0);
    m_planetShader->setUniform1i("u_PlanetRelief", 1);
    m_planetShader->setUniform1i("u_PlanetAtmosphere", 1);
    m_sphereHiRes.draw();
    m_planetShader->unbind();
    m_postFx.endScene(shotWidth, shotHeight);
    std::vector<unsigned char> pixels(static_cast<size_t>(shotWidth) * shotHeight * 4);
    glReadPixels(0, 0, shotWidth, shotHeight, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    const size_t stride = static_cast<size_t>(shotWidth) * 4;
    for (int y = 0; y < shotHeight / 2; ++y) {
      std::swap_ranges(pixels.begin() + y * stride, pixels.begin() + (y + 1) * stride,
                       pixels.begin() + (shotHeight - 1 - y) * stride);
    }
    return pixels;
  };
  struct Shot { const char* name; float lon; };
  const Shot shots[] = {{"americas", -90.0f}, {"africa_europe", 20.0f}, {"asia_australia", 130.0f}};
  for (const auto& shot : shots) {
    const auto first = capture(shot.lon, 0.0f, 0.0f);
    const auto repeat = capture(shot.lon, 0.0f, 0.0f);
    const auto rotated = capture(shot.lon, 0.0f, 0.25f);
    const auto cloudy = capture(shot.lon, 0.55f, 0.0f);
    const std::string path = outDir + "/earth_" + shot.name + ".png";
    const std::string cloudPath = outDir + "/earth_" + shot.name + "_clouds.png";
    const bool saved = stbi_write_png(path.c_str(), shotWidth, shotHeight, 4, first.data(), shotWidth * 4) &&
                       stbi_write_png(cloudPath.c_str(), shotWidth, shotHeight, 4, cloudy.data(), shotWidth * 4);
    const bool pass = saved && first == repeat && first != rotated && first != cloudy;
    std::cout << "Earth view " << shot.name << ": " << (pass ? "PASS" : "FAIL") << "\n";
    ok = pass && ok;
  }
  ok = glGetError() == GL_NO_ERROR && ok;
  std::cout << "Earth check: " << (ok ? "PASS" : "FAIL") << ", map=" << width << "x" << height << "\n";
  return ok;
}

void SceneManager::renderIntro(const IntroRenderParams& params, int fbWidth, int fbHeight, float time) {
  if (fbWidth <= 0 || fbHeight <= 0) return;

  m_postFx.beginScene(fbWidth, fbHeight);
  glViewport(0, 0, fbWidth, fbHeight);
  glClearColor(0.002f, 0.004f, 0.008f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

  const float aspect = static_cast<float>(fbWidth) / static_cast<float>(fbHeight);
  const glm::vec3 eye(params.cameraPosition.x, params.cameraPosition.y, params.cameraPosition.z);
  const glm::vec3 target(params.cameraTarget.x, params.cameraTarget.y, params.cameraTarget.z);
  glm::vec3 fwd = glm::normalize(target - eye);
  glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(params.cameraUp.x, params.cameraUp.y, params.cameraUp.z)));
  glm::vec3 camUp = glm::normalize(glm::cross(right, fwd));
  if (std::abs(params.roll) > 1e-5f) {
    const glm::mat3 rollMat = glm::mat3(glm::rotate(glm::mat4(1.0f), params.roll, fwd));
    right = glm::normalize(rollMat * right);
    camUp = glm::normalize(rollMat * camUp);
  }
  const float fovY = glm::radians(std::clamp(params.fovDegrees, 20.0f, 120.0f));
  const glm::mat4 view = glm::lookAt(eye, eye + fwd, camUp);
  const glm::mat4 proj = glm::perspective(fovY, aspect, 0.05f, 10000.0f);
  const glm::mat4 viewProj = proj * view;

  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);

  static Shader s_introSkyShader("shaders/quad.vert", "shaders/sky.frag");
  s_introSkyShader.bind();
  s_introSkyShader.setUniform3f("u_CamFwd", fwd.x, fwd.y, fwd.z);
  s_introSkyShader.setUniform3f("u_CamRight", right.x, right.y, right.z);
  s_introSkyShader.setUniform3f("u_CamUp", camUp.x, camUp.y, camUp.z);
  s_introSkyShader.setUniform1f("u_Aspect", aspect);
  s_introSkyShader.setUniform1f("u_FovY", fovY);
  s_introSkyShader.setUniform1i("u_Sky", 0);
  s_introSkyShader.setUniform1f("u_Exposure", m_exposure);
  s_introSkyShader.setUniform1f("u_BandK", 1.3f);
  s_introSkyShader.setUniform3f("u_VelDir", 0.0f, 0.0f, 1.0f);
  s_introSkyShader.setUniform1f("u_Beta", 0.0f);
  m_skyboxDeep->bind(0);
  m_screenQuad->draw();
  s_introSkyShader.unbind();

  const float introRs = 3.2f;
  const float introShell = std::max(m_settings.shellRadius * 2.5f, glm::length(eye) + 45.0f);
  m_bhShader->bind();
  m_bhShader->setUniform3f("u_CameraPosition", eye.x, eye.y, eye.z);
  m_bhShader->setUniform3f("u_CameraForward", fwd.x, fwd.y, fwd.z);
  m_bhShader->setUniform3f("u_CameraRight", right.x, right.y, right.z);
  m_bhShader->setUniform3f("u_CameraUp", camUp.x, camUp.y, camUp.z);
  m_bhShader->setUniform1f("u_Aspect", aspect);
  m_bhShader->setUniform1f("u_FovY", fovY);
  m_bhShader->setUniform1f("u_Rs", introRs);
  m_bhShader->setUniform1f("u_ShellRadius", introShell);
  m_bhShader->setUniform1f("u_StepSize", std::min(m_settings.stepSize, 0.045f));
  m_bhShader->setUniform1i("u_MaxSteps", std::max(m_settings.maxSteps, 700));
  m_bhShader->setUniform1i("u_DiskOn", 1);
  m_bhShader->setUniform1i("u_JetOn", 0);
  m_bhShader->setUniform1f("u_Time", time);
  m_bhShader->setUniform1f("u_Exposure", m_exposure);
  m_bhShader->setUniform1f("u_BHRingK", 1.8f);
  m_bhShader->setUniform1f("u_ThinDisk", 1.0f);
  m_bhShader->setUniform1f("u_BandK", 1.3f);
  m_bhShader->setUniform1f("u_RedshiftK", m_settings.gravRedshift ? 1.0f : 0.0f);
  m_bhShader->setUniform1f("u_RelK", 0.0f);
  m_bhShader->setUniform1f("u_Rkf45K", 0.0f);
  constexpr float kIntroKerrSpin = 0.85f;
  const KerrShaderPrecomp kerrPre =
      computeKerrShaderPrecomp(kIntroKerrSpin, introRs, eye.x, eye.y, eye.z);
  m_bhShader->setUniform1f("u_KerrSpin", kerrPre.spin);
  m_bhShader->setUniform4f("u_KerrPrecomp", kerrPre.rPlus, kerrPre.rInKerr,
                           kerrPre.fCamKerr, kerrPre.active);
  m_bhShader->setUniform1f("u_CamDist", static_cast<float>(glm::length(eye) / introRs));
  m_bhShader->setUniform1f("u_CompK", 0.0f);
  m_bhShader->setUniform1f("u_CompRs", 0.0f);
  m_bhShader->setUniform1f("u_CompR", 0.0f);
  m_bhShader->setUniform1f("u_CompInc", 0.0f);
  m_bhShader->setUniform1f("u_CompOmega", 0.0f);
  m_bhShader->setUniform1f("u_CompPhase0", 0.0f);
  m_bhShader->setUniform1f("u_DiskInK", 0.0f);
  m_bhShader->setUniform1f("u_DiskOutK", 0.0f);
  m_bhShader->setUniform1f("u_DiskGain", 1.0f);
  m_bhShader->setUniform3f("u_VelDir", 0.0f, 0.0f, 1.0f);
  m_bhShader->setUniform1f("u_Beta", 0.0f);
  m_bhShader->setUniform1i("u_Skybox", 0);
  m_skyboxDeep->bind(0);
  m_screenQuad->draw();
  m_bhShader->unbind();

  static Shader s_introPbrShader("shaders/ship.vert", "shaders/ship.frag");
  static ObjModel s_introShip;
  static ObjModel s_introMegastructure;
  static ObjModel s_introBridge;
  static bool s_introModelsTried = false;
  if (!s_introModelsTried) {
    s_introModelsTried = true;
    s_introShip.load("res/models/warp_ship.obj");
    s_introShip.loadTextures("res/models/warp_ship");
    s_introMegastructure.load("res/models/station_megastructure.obj");
    s_introMegastructure.loadTextures("res/models/station_megastructure");
    s_introBridge.load("res/models/bridge_interior.obj");
    s_introBridge.loadTextures("res/models/bridge_interior");
  }

  glClear(GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);

  auto drawIntroActor = [&](ObjModel& model, const glm::mat4& modelMatrix,
                            float metal, float rough, float stationPbr,
                            const glm::vec3& keyDir, const glm::vec3& keyColor,
                            const glm::vec3& emissiveTint) {
    if (!model.ready()) return;
    s_introPbrShader.bind();
    s_introPbrShader.setUniformMat4f("u_MVP", viewProj * modelMatrix);
    s_introPbrShader.setUniformMat4f("u_Model", modelMatrix);
    s_introPbrShader.setUniformMat4f("u_ShipInv", glm::inverse(modelMatrix));
    s_introPbrShader.setUniform3f("u_CamPos", eye);
    s_introPbrShader.setUniform3f("u_KeyDir", glm::normalize(keyDir));
    s_introPbrShader.setUniform3f("u_KeyColor", keyColor);
    s_introPbrShader.setUniform1f("u_Metal", metal);
    s_introPbrShader.setUniform1f("u_Rough", rough);
    s_introPbrShader.setUniform3f("u_Emissive", glm::vec3(0.0f));
    s_introPbrShader.setUniform1i("u_Env", 0);
    s_introPbrShader.setUniform1f("u_EnvMaxLod", 9.0f);
    s_introPbrShader.setUniform1f("u_ReflK", m_settings.shipReflections ? 1.0f : 0.0f);
    s_introPbrShader.setUniform1i("u_Albedo", 1);
    s_introPbrShader.setUniform1i("u_NormalTex", 2);
    s_introPbrShader.setUniform1i("u_RoughTex", 3);
    s_introPbrShader.setUniform1i("u_MetalTex", 4);
    s_introPbrShader.setUniform1i("u_EmissiveTex", 5);
    s_introPbrShader.setUniform1i("u_SkinAlbedo", 6);
    s_introPbrShader.setUniform1i("u_SkinRough", 7);
    s_introPbrShader.setUniform3f("u_InvScale", 1.0f, 1.0f, 1.0f);
    s_introPbrShader.setUniform1i("u_FlatNormal", 0);
    s_introPbrShader.setUniform1f("u_RingSpin", 0.0f);
    s_introPbrShader.setUniform1i("u_SkinOn", 0);
    s_introPbrShader.setUniform3f("u_BaseColor", glm::vec3(1.0f));
    s_introPbrShader.setUniform3f("u_HullTint", glm::vec3(1.0f));
    s_introPbrShader.setUniform3f("u_AccentTint", glm::vec3(1.0f));
    s_introPbrShader.setUniform3f("u_EmissiveTint", emissiveTint);
    s_introPbrShader.setUniform1f("u_StationPbr", stationPbr);
    s_introPbrShader.setUniform1f("u_HullWear", -1.0f);
    s_introPbrShader.setUniform1f("u_RimFill", 0.55f);
    s_introPbrShader.setUniform1i("u_TexOn", model.textured() ? 1 : 0);
    s_introPbrShader.setUniform1i("u_EmissiveOn", model.emissive() ? 1 : 0);
    glActiveTexture(GL_TEXTURE0);
    m_skyboxLocal->bind(0);
    if (model.textured()) model.bindTextures(1);
    model.draw();
    s_introPbrShader.unbind();
  };

  // Warm key light from the Kerr accretion disk at the origin + subtle elevation.
  const glm::vec3 diskKeyCol = glm::vec3(1.0f, 0.82f, 0.58f) * 14.0f;
  if (params.showShip) {
    const glm::vec3 shipPos(params.shipModel[3]);
    drawIntroActor(s_introShip, params.shipModel, 0.85f, 0.28f, 0.0f,
                   glm::vec3(0.0f, 3.0f, 0.0f) - shipPos, diskKeyCol,
                   glm::vec3(1.45f, 1.55f, 1.75f));
  }
  if (params.showMegastructure) {
    const glm::vec3 megaPos(params.megastructureModel[3]);
    drawIntroActor(s_introMegastructure, params.megastructureModel, 0.82f, 0.34f, 0.0f,
                   glm::vec3(0.0f, 4.0f, 0.0f) - megaPos, diskKeyCol,
                   glm::vec3(1.30f, 1.30f, 1.45f));
  }
  if (params.showBridge) {
    drawIntroActor(s_introBridge, params.bridgeModel, 0.72f, 0.36f, 0.0f,
                   glm::vec3(-0.15f, 0.35f, -0.95f),
                   glm::vec3(1.0f, 0.85f, 0.65f) * 10.0f,
                   glm::vec3(1.35f, 1.50f, 1.65f));
  }

  const float camFwd[3] = {fwd.x, fwd.y, fwd.z};
  const float camRight[3] = {right.x, right.y, right.z};
  const float camUpArr[3] = {camUp.x, camUp.y, camUp.z};
  m_postFx.setFlight(camFwd, camRight, camUpArr, fovY, aspect, camFwd, 0.0f);
  m_postFx.setShipFx(0.0f, 0.0f, 0.0f);
  m_postFx.setHorizonFx(0.0f, 0.0f);
  const float lensK =
      (params.showShip && params.speedFx > 0.01f)
          ? std::clamp(params.speedFx * 1.15f, 0.0f, 0.85f)
          : 0.0f;
  if (lensK > 0.005f) {
    const glm::vec3 shipPos(params.shipModel[3]);
    const glm::vec4 clip = viewProj * glm::vec4(shipPos, 1.0f);
    const glm::vec3 shipFwd = glm::normalize(glm::vec3(params.shipModel[2]));
    const float dirX = glm::dot(shipFwd, right);
    const float dirY = glm::dot(shipFwd, camUp);
    if (clip.w > 0.05f) {
      m_postFx.setWarpLens(clip.x / clip.w * 0.5f + 0.5f,
                           clip.y / clip.w * 0.5f + 0.5f, dirX, dirY, lensK);
    } else {
      m_postFx.setWarpLens(0.5f, 0.5f, dirX, dirY, 0.0f);
    }
  } else {
    m_postFx.setWarpLens(0.5f, 0.5f, 0.0f, 1.0f, 0.0f);
  }
  m_postFx.setSpeedFx(std::clamp(params.speedFx, 0.0f, 1.0f));
  m_postFx.setCinematography(m_settings.colorGrade, std::max(m_settings.filmicVignette, 0.42f));
  m_postFx.setTime(time);
  m_postFx.endScene(fbWidth, fbHeight);
}

}  // namespace astro
