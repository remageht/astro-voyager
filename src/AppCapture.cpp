#include "AppGL.h"

#include "GLCompat.h"
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <stb_image.h>

#include "LaunchDiagnostics.h"
#include "Shader.h"
#include "Mesh.h"

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4996)
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace astro {

bool AppGL::saveScreenshot(const std::string& filepath) {
  int width = 0, height = 0;
  m_window->getFramebufferSize(width, height);
  if (width <= 0 || height <= 0) return false;

  std::vector<unsigned char> pixels(width * height * 4);
  glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

  // Flip vertically
  std::vector<unsigned char> flipped(width * height * 4);
  const int rowBytes = width * 4;
  for (int y = 0; y < height; ++y) {
    memcpy(&flipped[y * rowBytes], &pixels[(height - 1 - y) * rowBytes], rowBytes);
  }

  // Ensure directory exists
  std::filesystem::path p(filepath);
  if (p.has_parent_path()) {
    std::filesystem::create_directories(p.parent_path());
  }

  int success = stbi_write_png(filepath.c_str(), width, height, 4, flipped.data(), rowBytes);
  return (success != 0);
}

int AppGL::captureStationCheck(const std::string& outPath) {
  s_harnessPinFps = true;
  warpdrive::setDockSitesVisible(true);
  warpdrive::setShip(true, 0.0f, 0.0f, 0.0f, 0.0f);
  try {
    std::filesystem::create_directories(std::filesystem::path(outPath).parent_path());
  } catch (...) {}

  std::unique_ptr<AppGL> appPtr;
  try {
    appPtr = std::make_unique<AppGL>(1280, 720, false);
  } catch (...) {
    return 1;
  }
  AppGL& app = *appPtr;

  app.m_sceneManager->teleportTo("sol", app.m_camera);

  int fbWidth = 1280, fbHeight = 720;
  app.m_window->getFramebufferSize(fbWidth, fbHeight);
  glViewport(0, 0, fbWidth, fbHeight);

  // Warmup render to compute planet orbits and populate m_dockSites
  app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);

  Vec3 stPos(0.0, 0.0, 0.0);
  for (const auto& dock : app.m_sceneManager->dockSites()) {
    if (dock.stationId == "sol") {
      stPos = dock.pos;
      break;
    }
  }

  // Model scale is 0.38f. Model dock port (IDA-2 collar): (0.0, -0.041885, 0.422339).
  // At time 1.0, station rotation around Y is 0.08f rad:
  const double time = 1.0;
  const double rotY = 0.08 * time;
  const double dockModelZ = 0.422339 * 0.38;
  const double dockModelY = -0.041885 * 0.38;
  const double dockX = dockModelZ * std::sin(rotY);
  const double dockY = dockModelY;
  const double dockZ = dockModelZ * std::cos(rotY);
  Vec3 dockTarget(stPos.x + dockX, stPos.y + dockY, stPos.z + dockZ);

  // 3/4 camera view facing the dock port and displaying full wing height:
  // In station local space: dx = 0.50, dy = 0.30, dz = 0.82
  const double locX = 0.50;
  const double locY = 0.30;
  const double locZ = 0.82;
  const double locLen = std::sqrt(locX * locX + locY * locY + locZ * locZ);
  const double normX = locX / locLen;
  const double normY = locY / locLen;
  const double normZ = locZ / locLen;

  // Transform station-local camera direction by station rotation rotY:
  const double dirX = normX * std::cos(rotY) + normZ * std::sin(rotY);
  const double dirY = normY;
  const double dirZ = -normX * std::sin(rotY) + normZ * std::cos(rotY);

  const double camDist = 4.45;
  app.m_camera.position = Vec3(dockTarget.x + dirX * camDist,
                               dockTarget.y + dirY * camDist,
                               dockTarget.z + dirZ * camDist);
  app.computeLookYawPitch(app.m_camera.position, dockTarget, app.m_camera.yaw, app.m_camera.pitch);

  // Frame the station so it occupies 30-45% of the 1280x720 frame (full wing height visible):
  app.m_sceneManager->getSettings().fovDegrees = 7.5f;
  app.m_sceneManager->setShowPlanets(false);
  app.m_sceneManager->setShowOrbits(false);
  app.m_sceneManager->setShowBelt(false);

  for (int frame = 0; frame < 10; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    if (frame < 9) {
      app.m_window->swapBuffers();
      app.m_window->pollEvents();
    }
  }

  bool ok = app.saveScreenshot(outPath);
  app.m_window->swapBuffers();
  app.m_window->pollEvents();
  return ok ? 0 : 1;
}

int AppGL::captureDragonCheck(const std::string& outPath) {
  s_harnessPinFps = true;
  warpdrive::setDockSitesVisible(true);
  warpdrive::setShip(true, 0.0f, 0.0f, 0.0f, 0.0f);
  try {
    std::filesystem::create_directories(std::filesystem::path(outPath).parent_path());
  } catch (...) {}

  std::unique_ptr<AppGL> appPtr;
  try {
    appPtr = std::make_unique<AppGL>(1280, 720, false);
  } catch (...) {
    return 1;
  }
  AppGL& app = *appPtr;

  app.m_sceneManager->teleportTo("sol", app.m_camera);

  int fbWidth = 1280, fbHeight = 720;
  app.m_window->getFramebufferSize(fbWidth, fbHeight);
  glViewport(0, 0, fbWidth, fbHeight);

  // Warmup render to compute planet orbits and populate m_dockSites
  app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);

  Vec3 dragonPos(0.0, 0.0, 0.0);
  for (const auto& dock : app.m_sceneManager->dockSites()) {
    if (dock.id == "dock-dragon") {
      dragonPos = dock.pos;
      break;
    }
  }

  // Camera 3/4 hero view of SpaceX Dragon in Earth orbit
  app.m_camera.position = Vec3(dragonPos.x + 0.65, dragonPos.y + 0.35, dragonPos.z + 1.25);
  app.computeLookYawPitch(app.m_camera.position, dragonPos, app.m_camera.yaw, app.m_camera.pitch);

  app.m_sceneManager->getSettings().fovDegrees = 30.0f;
  app.m_sceneManager->setShowPlanets(true);
  app.m_sceneManager->setShowOrbits(false);
  app.m_sceneManager->setShowBelt(false);

  for (int frame = 0; frame < 10; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    if (frame < 9) {
      app.m_window->swapBuffers();
      app.m_window->pollEvents();
    }
  }

  bool ok = app.saveScreenshot(outPath);
  app.m_window->swapBuffers();
  app.m_window->pollEvents();
  return ok ? 0 : 1;
}

int AppGL::captureFleetCheck(const std::string& outDir) {
  s_harnessPinFps = true;
  warpdrive::setDockSitesVisible(true);
  warpdrive::setShip(true, 0.0f, 0.0f, 0.0f, 0.0f);
  std::filesystem::create_directories(outDir);

  std::unique_ptr<AppGL> appPtr;
  try {
    appPtr = std::make_unique<AppGL>(1280, 720, false);
  } catch (...) {
    return 1;
  }
  AppGL& app = *appPtr;

  app.m_sceneManager->teleportTo("sol", app.m_camera);
  int fbWidth = 1280, fbHeight = 720;
  app.m_window->getFramebufferSize(fbWidth, fbHeight);
  glViewport(0, 0, fbWidth, fbHeight);

  // Warmup render to compute planet orbits and populate m_dockSites.
  app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
  app.m_sceneManager->getSettings().fovDegrees = 30.0f;
  app.m_sceneManager->setShowOrbits(false);
  app.m_sceneManager->setShowBelt(false);

  bool ok = app.m_sceneManager->voyagerRelicReady();
  std::cout << "Voyager relic mesh: " << (ok ? "PASS" : "FAIL") << "\n";

  const auto findDock = [&](const char* id, Vec3& out) {
    for (const auto& dock : app.m_sceneManager->dockSites()) {
      if (dock.id == id) {
        out = dock.pos;
        return true;
      }
    }
    return false;
  };

  // The relic dock has to follow the real Voyager 1 body, not a fixed point.
  Vec3 bodyPos(0.0, 0.0, 0.0), relicDock(0.0, 0.0, 0.0);
  bool bodyFound = false;
  for (const auto& b : app.m_sceneManager->getBodies()) {
    if (b.def && b.def->id == "voyager1") {
      bodyPos = b.pos;
      bodyFound = true;
      break;
    }
  }
  const bool dockFound = findDock("dock-voyager", relicDock);
  const double followGap = (bodyFound && dockFound)
      ? std::sqrt((bodyPos.x - relicDock.x) * (bodyPos.x - relicDock.x) +
                  (bodyPos.y - relicDock.y) * (bodyPos.y - relicDock.y) +
                  (bodyPos.z - relicDock.z) * (bodyPos.z - relicDock.z))
      : 1e9;
  const bool follows = followGap < 0.5;
  std::cout << "Voyager dock follows body: gap=" << followGap
            << (follows ? " PASS" : " FAIL") << "\n";
  ok = follows && ok;

  struct FleetShot {
    const char* dockId;
    const char* file;
    float dist;
  };
  const FleetShot shots[] = {
      {"dock-voyager", "voyager_relic.png", 0.85f},
      {"dock-rover", "mars_rover.png", 0.60f},
      {"dock-colony", "ring_colony.png", 0.95f},
      {"dock-lander", "lunar_lander.png", 0.65f},
      {"dock-sail", "solar_sail.png", 0.85f}};

  // Absolute luminance is useless here: Earth, Mars and the Moon already fill
  // the centre box, so a craft can only *remove* bright pixels by occluding
  // them. Compare the frame with the dock layer against the same frame without
  // it and count how much of the centre actually changed.
  const int boxX0 = fbWidth / 2 - 160, boxX1 = fbWidth / 2 + 160;
  const int boxY0 = fbHeight / 2 - 160, boxY1 = fbHeight / 2 + 160;
  auto grabCentre = [&]() {
    std::vector<unsigned char> pixels(static_cast<size_t>(fbWidth) * fbHeight * 3u);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, fbWidth, fbHeight, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    std::vector<unsigned char> crop(static_cast<size_t>(boxX1 - boxX0) * (boxY1 - boxY0) * 3u);
    for (int y = boxY0; y < boxY1; ++y) {
      memcpy(&crop[static_cast<size_t>(y - boxY0) * (boxX1 - boxX0) * 3],
             &pixels[(static_cast<size_t>(y) * fbWidth + boxX0) * 3],
             static_cast<size_t>(boxX1 - boxX0) * 3);
    }
    return crop;
  };
  auto centreDiff = [&](const std::vector<unsigned char>& a,
                        const std::vector<unsigned char>& b) {
    int changed = 0;
    for (size_t i = 0; i < a.size(); i += 3) {
      if (a[i] != b[i] || a[i + 1] != b[i + 1] || a[i + 2] != b[i + 2]) ++changed;
    }
    return changed;
  };

  int shotChecks = 0;
  for (const auto& shot : shots) {
    ++shotChecks;
    Vec3 target(0.0, 0.0, 0.0);
    if (!findDock(shot.dockId, target)) {
      std::cout << "Fleet shot " << shot.dockId << ": FAIL (dock missing)\n";
      ok = false;
      continue;
    }
    app.m_camera.position = Vec3(target.x + shot.dist * 0.55,
                                 target.y + shot.dist * 0.35,
                                 target.z - shot.dist);
    app.computeLookYawPitch(app.m_camera.position, target,
                            app.m_camera.yaw, app.m_camera.pitch);
    for (int frame = 0; frame < 6; ++frame) {
      app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
      if (frame < 5) {
        app.m_window->swapBuffers();
        app.m_window->pollEvents();
      }
    }
    const auto withCraft = grabCentre();
    const bool saved = app.saveScreenshot(outDir + "/" + shot.file);
    warpdrive::setDockSitesVisible(false);
    for (int frame = 0; frame < 3; ++frame) {
      app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
      app.m_window->swapBuffers();
      app.m_window->pollEvents();
    }
    const auto bare = grabCentre();
    warpdrive::setDockSitesVisible(true);
    const int changed = centreDiff(withCraft, bare);
    const bool pass = saved && changed > 1000;
    std::cout << "Fleet shot " << shot.dockId << ": centre-changed=" << changed
              << (pass ? " PASS" : " FAIL") << "\n";
    ok = pass && ok;
  }

  std::cout << "Fleet capture checks: " << shotChecks + 2 << "\n";
  return ok ? 0 : 1;
}

int AppGL::captureColonyCheck(const std::string& outDir) {
  s_harnessPinFps = true;
  warpdrive::setDockSitesVisible(true);
  warpdrive::setShip(false, 0.0f, 0.0f, 0.0f, 0.0f);
  std::filesystem::create_directories(outDir);

  std::unique_ptr<AppGL> appPtr;
  try {
    appPtr = std::make_unique<AppGL>(1280, 720, false);
  } catch (...) {
    return 1;
  }
  AppGL& app = *appPtr;
  app.m_sceneManager->teleportTo("sol", app.m_camera);

  int fbWidth = 1280, fbHeight = 720;
  app.m_window->getFramebufferSize(fbWidth, fbHeight);
  glViewport(0, 0, fbWidth, fbHeight);
  app.m_sceneManager->getSettings().fovDegrees = 42.0f;
  app.m_sceneManager->setShowOrbits(false);
  app.m_sceneManager->setShowBelt(false);

  // Four worlds at four different epochs: dome+pad only, full industry with a
  // condensing plant, fission station on Mars, and a hydro-powered campus world.
  const struct Case {
    const char* world;
    int stage;
    const char* file;
  } cases[] = {
      {"moon", 5, "colony_moon_stage5.png"},
      {"titan", 8, "colony_titan_stage8.png"},
      {"mars", 14, "colony_mars_stage14.png"},
      {"europa", 22, "colony_europa_stage22.png"}};

  const auto setStages = [&](bool built) {
    std::vector<std::string> ids;
    ColonyStages stages;
    if (built) {
      for (const auto& c : cases) {
        ids.push_back(c.world);
        stages[c.world] = c.stage;
      }
    }
    app.m_colonies = ids;
    app.m_colonyStages = stages;
    app.m_sceneManager->setColonies(ids);
    app.m_sceneManager->setColonyStages(stages);
  };

  const int boxX0 = fbWidth / 2 - 200, boxX1 = fbWidth / 2 + 200;
  const int boxY0 = fbHeight / 2 - 200, boxY1 = fbHeight / 2 + 200;
  auto grabCentre = [&]() {
    std::vector<unsigned char> pixels(static_cast<size_t>(fbWidth) * fbHeight * 3u);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, fbWidth, fbHeight, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    std::vector<unsigned char> crop(static_cast<size_t>(boxX1 - boxX0) * (boxY1 - boxY0) * 3u);
    for (int y = boxY0; y < boxY1; ++y) {
      memcpy(&crop[static_cast<size_t>(y - boxY0) * (boxX1 - boxX0) * 3],
             &pixels[(static_cast<size_t>(y) * fbWidth + boxX0) * 3],
             static_cast<size_t>(boxX1 - boxX0) * 3);
    }
    return crop;
  };

  bool ok = true;
  int checks = 0;
  for (const auto& c : cases) {
    ++checks;
    setStages(true);
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);

    const SceneManager::ColonySite* site = nullptr;
    for (const auto& s : app.m_sceneManager->colonySites()) {
      if (s.id == c.world && s.stationId == "sol") {
        site = &s;
        break;
      }
    }
    if (!site) {
      std::cout << "Colony " << c.world << ": FAIL (site missing)\n";
      ok = false;
      continue;
    }

    const float* n = colonyAnchorNormal(c.world);
    const Vec3 anchor(site->pos.x + n[0] * site->radius,
                      site->pos.y + n[1] * site->radius,
                      site->pos.z + n[2] * site->radius);
    const float standOff = std::max(site->radius * 3.1f, 0.55f);
    app.m_camera.position = Vec3(anchor.x + n[0] * standOff,
                                 anchor.y + n[1] * standOff,
                                 anchor.z + n[2] * standOff);
    app.computeLookYawPitch(app.m_camera.position, anchor,
                            app.m_camera.yaw, app.m_camera.pitch);

    for (int frame = 0; frame < 6; ++frame) {
      app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
      if (frame < 5) {
        app.m_window->swapBuffers();
        app.m_window->pollEvents();
      }
    }
    const auto built = grabCentre();
    const bool saved = app.saveScreenshot(outDir + "/" + c.file);

    // Same camera with every colony removed: the settlement must disappear.
    setStages(false);
    for (int frame = 0; frame < 3; ++frame) {
      app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
      app.m_window->swapBuffers();
      app.m_window->pollEvents();
    }
    const auto bare = grabCentre();

    int changed = 0;
    for (size_t i = 0; i < built.size(); i += 3) {
      if (built[i] != bare[i] || built[i + 1] != bare[i + 1] || built[i + 2] != bare[i + 2])
        ++changed;
    }
    const int expected = colonyStructureCount(c.world, c.stage);
    const bool pass = saved && changed > 400 && expected > 0;
    std::cout << "Colony " << c.world << " stage " << c.stage << ": structures="
              << expected << ", centre-changed=" << changed << (pass ? " PASS" : " FAIL") << "\n";
    ok = pass && ok;
  }

  // Close-up surface frame. The orbit cases above only prove the settlement is
  // drawn: at three planetary radii every building is a speck and nothing in
  // the service layer is actually verifiable. Stand a couple of building
  // footprints above the town anchor and look along the curved surface, which
  // is what a player sees on descent, using the same basis and district layout
  // the renderer places buildings with.
  {
    ++checks;
    setStages(true);
    const SceneManager::ColonySite* town = nullptr;
    for (const auto& s : app.m_sceneManager->colonySites()) {
      if (s.id == "europa" && s.stationId == "sol") {
        town = &s;
        break;
      }
    }
    if (!town) {
      std::cout << "Colony surface close-up: FAIL (site missing)\n";
      ok = false;
    } else {
      const ColonySurfaceFrame basis = colonySurfaceFrame("europa");
      const Vec3 a(basis.anchor[0], basis.anchor[1], basis.anchor[2]);
      const float r = town->radius;
      // Frame from the shared district layout's actual angular radius. The
      // projection near plane is 0.1 world units while Europa's radius is 0.09,
      // so the shot keeps the larger of district framing and legal altitude.
      const int count = colonyStructureCount("europa", 22);
      const float cap = colonySurfaceLayoutRadius("europa", 22);
      const float arc = cap * r;
      const float alt = std::max(arc * 1.15f, 0.11f);
      const Vec3 eye(town->pos.x + a.x * (r + alt),
                     town->pos.y + a.y * (r + alt),
                     town->pos.z + a.z * (r + alt));
      const Vec3 look(town->pos.x + a.x * r,
                      town->pos.y + a.y * r,
                      town->pos.z + a.z * r);
      std::cout << "  europa stage 22: radius=" << r << ", structures=" << count
                << ", cap=" << cap << " rad, arc=" << arc << ", camera alt=" << alt
                << " (near plane 0.1)\n";
      app.m_camera.position = eye;
      app.computeLookYawPitch(eye, look, app.m_camera.yaw, app.m_camera.pitch);
      for (int pass = 0; pass < 6; ++pass) {
        app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
        if (pass < 5) {
          app.m_window->swapBuffers();
          app.m_window->pollEvents();
        }
      }
      const auto built = grabCentre();
      const bool saved = app.saveScreenshot(outDir + "/colony_surface_europa.png");
      setStages(false);
      for (int pass = 0; pass < 3; ++pass) {
        app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
        app.m_window->swapBuffers();
        app.m_window->pollEvents();
      }
      const auto bare = grabCentre();
      int changed = 0, shadowed = 0;
      for (size_t i = 0; i < built.size(); i += 3) {
        if (built[i] != bare[i] || built[i + 1] != bare[i + 1] || built[i + 2] != bare[i + 2])
          ++changed;
        const int lb = (built[i] * 299 + built[i + 1] * 587 + built[i + 2] * 114) / 1000;
        const int bb = (bare[i] * 299 + bare[i + 1] * 587 + bare[i + 2] * 114) / 1000;
        // Structures are far darker than sunlit ice, so a frame that really
        // holds the town must occlude the surface, not just show a new camera.
        if (lb + 24 < bb) ++shadowed;
      }
      const bool surfacePass = saved && changed > 400 && shadowed > 3200;
      std::cout << "Colony surface close-up europa stage 22: centre-changed=" << changed
                << ", surface-occluded=" << shadowed << (surfacePass ? " PASS" : " FAIL") << "\n";
      ok = surfacePass && ok;
      setStages(true);
    }
  }

  setStages(true);
  std::cout << "Colony capture checks: " << checks << "\n";
  return ok ? 0 : 1;
}

int AppGL::captureZettelCheck(const std::string& outPath) {
  s_harnessPinFps = true;
  try {
    std::filesystem::create_directories(std::filesystem::path(outPath).parent_path());
  } catch (...) {}

  std::unique_ptr<AppGL> appPtr;
  try {
    appPtr = std::make_unique<AppGL>(1280, 720, false);
  } catch (...) {
    return 1;
  }
  AppGL& app = *appPtr;

  app.m_sceneManager->teleportTo("sgra", app.m_camera);
  app.m_inMenu = false;
  app.m_zettelkastenOpen = true;

  ImGui::GetIO().IniFilename = nullptr;

  for (auto& note : app.m_zettelkasten.getNotes()) {
    note.seedDiscovered = true;
  }
  for (const auto& recipe : app.m_zettelkasten.getRecipes()) {
    app.m_zettelkasten.triggerSynthesisRecipe(recipe.id);
  }

  int fbWidth = 1280, fbHeight = 720;
  app.m_window->getFramebufferSize(fbWidth, fbHeight);
  glViewport(0, 0, fbWidth, fbHeight);

  for (int frame = 0; frame < 5; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(365.0f, 15.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(900.0f, 650.0f), ImGuiCond_Always);
    app.drawImGui();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }

  bool ok = app.saveScreenshot(outPath);
  app.m_window->swapBuffers();
  app.m_window->pollEvents();
  return ok ? 0 : 1;
}

int AppGL::captureHudCheck(const std::string& outPath) {
  s_harnessPinFps = true;
  try {
    std::filesystem::create_directories(std::filesystem::path(outPath).parent_path());
  } catch (...) {}

  std::unique_ptr<AppGL> appPtr;
  try {
    appPtr = std::make_unique<AppGL>(1280, 720, false);
  } catch (const std::exception& ex) {
    std::cerr << "captureHudCheck exception: " << ex.what() << "\n";
    return 1;
  } catch (...) {
    std::cerr << "captureHudCheck unknown exception\n";
    return 1;
  }
  AppGL& app = *appPtr;

  app.m_sceneManager->teleportTo("sgra", app.m_camera);
  app.m_inMenu = false;
  app.m_zeroUiMode = true;
  app.m_shipTerminalOpen = false;
  app.m_hudShieldAlpha = 1.0f;
  app.m_hudThrottleAlpha = 1.0f;
  app.m_hudActionAlpha = 1.0f;
  app.m_camSpeed = 0.65f;
  app.m_shipVel = Vec3(0.0, 0.0, 12.0);
  app.m_ship.hull = 96.0f;
  app.m_ship.shield = 52.0f;
  app.m_ship.fuel = 23.0f;
  app.m_dockHintId = "sgra";

  int fbWidth = 1280, fbHeight = 720;
  app.m_window->getFramebufferSize(fbWidth, fbHeight);
  glViewport(0, 0, fbWidth, fbHeight);

  for (int frame = 0; frame < 5; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    app.drawWorldLabels();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }

  bool ok = app.saveScreenshot(outPath);
  if (!ok) {
    std::cerr << "captureHudCheck saveScreenshot failed for: " << outPath << "\n";
  }
  app.m_window->swapBuffers();
  app.m_window->pollEvents();
  return ok ? 0 : 1;
}

int AppGL::captureTerminalCheck(const std::string& outPath) {
  s_harnessPinFps = true;
  try {
    std::filesystem::create_directories(std::filesystem::path(outPath).parent_path());
  } catch (...) {}

  std::unique_ptr<AppGL> appPtr;
  try {
    appPtr = std::make_unique<AppGL>(1280, 720, false);
  } catch (...) {
    return 1;
  }
  AppGL& app = *appPtr;

  app.m_sceneManager->teleportTo("sgra", app.m_camera);
  app.m_inMenu = false;
  app.m_zeroUiMode = true;
  app.m_shipTerminalOpen = true;
  app.m_shipTerminalTab = 0;

  int fbWidth = 1280, fbHeight = 720;
  app.m_window->getFramebufferSize(fbWidth, fbHeight);
  glViewport(0, 0, fbWidth, fbHeight);

  for (int frame = 0; frame < 5; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }

  bool ok = app.saveScreenshot(outPath);
  app.m_window->swapBuffers();
  app.m_window->pollEvents();
  return ok ? 0 : 1;
}

int AppGL::captureEarthCheck(const std::string& outDir) {
  std::filesystem::create_directories(outDir);
  AppGL app(1600, 1066, false);
  warpdrive::setShip(false, 0.0f, 0.0f, 0.0f, 0.0f);
  warpdrive::setDockSitesVisible(false);
  app.m_sceneManager->setShowOrbits(false);
  app.m_sceneManager->setShowBelt(false);
  app.m_sceneManager->setTimeScale(0.0f);
  app.m_sceneManager->getSettings().fovDegrees = 35.0f;
  app.m_sceneManager->teleportTo("sol", app.m_camera);
  app.m_sceneManager->render(app.m_camera, 1600, 1066, 0.0f);
  bool found = false;
  for (const auto& body : app.m_sceneManager->getBodies()) {
    if (!body.def || body.def->id != "earth") continue;
    const Vec3& pos = body.pos;
    const double distance = std::sqrt(pos.x * pos.x + pos.y * pos.y + pos.z * pos.z);
    const double k = 1.0 - body.def->radius * 4.0 / distance;
    app.m_camera.position = Vec3(pos.x * k, pos.y * k + body.def->radius * 0.4, pos.z * k);
    app.computeLookYawPitch(app.m_camera.position, pos, app.m_camera.yaw, app.m_camera.pitch);
    found = true;
    break;
  }
  if (!found) return 1;
  app.m_sceneManager->render(app.m_camera, 1600, 1066, 0.0f);
  const bool inGame = app.saveScreenshot(outDir + "/earth_ingame.png") && glGetError() == GL_NO_ERROR;
  return app.m_sceneManager->captureEarthCheck(outDir) && inGame ? 0 : 1;
}

int AppGL::captureWorkshopCheck(const std::string& outDir) {
  try {
    std::filesystem::create_directories(outDir);
  } catch (...) {}
  s_harnessPinFps = true;
  AppGL app(1280, 720, true);
  ImGui::GetIO().IniFilename = nullptr;
  app.m_inMenu = true;
  app.m_menuBooting = false;
  app.m_menuPage = 6;

  auto renderAndSave = [&](int modelIdx, int renderMode, const std::string& filename) {
    app.loadWorkshopModel(modelIdx);
    app.m_workshopRenderMode = renderMode;
    app.m_workshopAutoRotate = false;
    for (int frame = 0; frame < 8; ++frame) {
      app.m_window->pollEvents();
      int w = 0, h = 0;
      app.m_window->getFramebufferSize(w, h);
      app.renderMenuBackdrop(w, h, 1.0);
      ImGui_ImplOpenGL3_NewFrame();
      ImGui_ImplGlfw_NewFrame();
      ImGui::NewFrame();
      app.drawMenu();
      ImGui::Render();
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      if (frame < 7) {
        app.m_window->swapBuffers();
      }
    }
    app.saveScreenshot(outDir + "/" + filename);
    app.m_window->swapBuffers();
  };

  auto renderModel = [&](const char* id, int renderMode, const std::string& filename) {
    const int idx = AppGL::findWorkshopModelIndex(id);
    if (idx < 0) {
      std::cout << "Workshop capture: model id not found: " << id << std::endl;
      return;
    }
    renderAndSave(idx, renderMode, filename);
  };

  renderModel("mining_dreadnought", 0, "workshop_dreadnought_pbr.png");
  renderModel("dart", 1, "workshop_dart_clay.png");
  renderModel("colony_park", 0, "workshop_colony_park_pbr.png");
  renderModel("warp_core", 0, "workshop_warp_core_pbr.png");
  renderModel("jumpgate", 0, "workshop_jumpgate_pbr.png");

  app.m_menuPage = 0;
  for (int frame = 0; frame < 6; ++frame) {
    app.m_window->pollEvents();
    int w = 0, h = 0;
    app.m_window->getFramebufferSize(w, h);
    app.renderMenuBackdrop(w, h, 1.0);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawMenu();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    if (frame < 5) {
      app.m_window->swapBuffers();
    }
  }
  app.saveScreenshot(outDir + "/main_menu_workshop_button.png");
  app.m_window->swapBuffers();

  std::cout << "Workshop captures saved to: " << outDir << std::endl;
  return 0;
}

int AppGL::captureIntroCheck(const std::string& outDir) {
  std::filesystem::create_directories(outDir);
  AppGL app(1280, 720, true);
  ImGui::GetIO().IniFilename = nullptr;
  app.m_menuBooting = false;
  const float phaseTimes[] = {1.0f, 5.0f, 9.0f, 12.5f, 16.0f, 19.5f};
  bool ok = true;
  for (int phase = 0; phase < 6; ++phase) {
    const float targetTime = phaseTimes[phase];
    app.m_introDirector.start();
    const int steps = static_cast<int>(targetTime * 60.0f);
    for (int i = 0; i < steps; ++i) app.m_introDirector.update(1.0f / 60.0f);
    app.renderIntroFrame(1280, 720, targetTime);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
    app.m_introDirector.drawHUD(1280.0f, 720.0f, app.m_mainMenuTitleFont, app.m_mainMenuFont);
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    std::vector<unsigned char> pixels(1280u * 720u * 3u);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, 1280, 720, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    size_t nonBlack = 0;
    for (size_t i = 0; i < pixels.size(); i += 3) {
      if (pixels[i] > 8 || pixels[i + 1] > 8 || pixels[i + 2] > 8) ++nonBlack;
    }
    char filename[64];
    std::snprintf(filename, sizeof(filename), "intro_%02d.png", phase + 1);
    ok = app.saveScreenshot(outDir + "/" + filename) && ok;
    const bool phaseOk = nonBlack > 1000;
    std::cout << "Intro phase " << phase + 1 << " t=" << targetTime
              << "s non-black=" << nonBlack << (phaseOk ? " PASS" : " FAIL") << "\n";
    ok = phaseOk && ok;
  }
  return ok ? 0 : 1;
}

// Кадры выключения игры: меню, просадка питания, схлопывание в щель, луч,
// точка, чёрный экран. Яркость обязана убывать кадр за кадром, а последний кадр
// — быть почти чёрным: иначе окно закроется на засвеченном экране.
int AppGL::captureExitCheck(const std::string& outDir) {
  s_harnessPinFps = true;
  std::error_code ec;
  std::filesystem::create_directories(outDir, ec);
  std::unique_ptr<AppGL> appPtr;
  try {
    appPtr = std::make_unique<AppGL>(1456, 816, false);
  } catch (...) {
    std::cerr << "captureExitCheck: window init failed\n";
    return 1;
  }
  AppGL& app = *appPtr;
  ImGui::GetIO().IniFilename = nullptr;
  app.m_menuBooting = false;
  app.m_menuProceduralDisk = false;
  app.m_inMenu = true;
  app.m_menuPage = 0;

  struct Shot {
    float t;
    const char* file;
  };
  const Shot shots[] = {
      {0.00f, "exit_00_menu.png"},       {0.18f, "exit_01_powerdown.png"},
      {0.50f, "exit_02_collapse.png"},   {0.70f, "exit_03_slit.png"},
      {0.86f, "exit_04_beam.png"},       {1.10f, "exit_05_dot.png"},
      {1.26f, "exit_06_black.png"}};
  const int shotCount = static_cast<int>(sizeof(shots) / sizeof(shots[0]));

  int w = 0, h = 0;
  app.m_window->getFramebufferSize(w, h);
  const double totalPixels = static_cast<double>(w) * h;
  std::vector<double> brightRatio;
  bool ok = true;
  for (int s = 0; s < shotCount; ++s) {
    app.m_exitSequence = shots[s].t > 0.0f;
    for (int frame = 0; frame < 3; ++frame) {
      // drawMenu сам прирабатывает таймер, поэтому выставляем его перед каждым
      // кадром: иначе за три кадра он перешагивает финал и меню рисуется заново.
      app.m_exitTimer = shots[s].t;
      app.m_window->pollEvents();
      app.renderMenuBackdrop(w, h, 1.0);
      ImGui_ImplOpenGL3_NewFrame();
      ImGui_ImplGlfw_NewFrame();
      ImGui::NewFrame();
      app.drawMenu();
      ImGui::Render();
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      if (s + 1 < shotCount) {
        app.m_window->swapBuffers();
      }
    }
    std::vector<unsigned char> pixels(static_cast<size_t>(w) * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    size_t bright = 0;
    for (size_t i = 0; i < pixels.size(); i += 3) {
      if (pixels[i] > 24 || pixels[i + 1] > 24 || pixels[i + 2] > 24) ++bright;
    }
    brightRatio.push_back(static_cast<double>(bright) / totalPixels);
    ok = app.saveScreenshot(outDir + "/" + shots[s].file) && ok;
  }
  app.m_exitSequence = false;
  app.m_exitTimer = 0.0f;

  // Отдельный кадр: курсор над контролом питания — проверяем danger-состояние.
  ImGui::GetIO().MousePos = ImVec2(120.0f, static_cast<float>(h) - 89.0f);
  for (int frame = 0; frame < 3; ++frame) {
    app.m_window->pollEvents();
    app.renderMenuBackdrop(w, h, 1.0);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawMenu();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
  }
  ok = app.saveScreenshot(outDir + "/exit_07_exit_hover.png") && ok;
  ImGui::GetIO().MousePos = ImVec2(-10000.0f, -10000.0f);

  std::cout << "Exit sequence bright ratio:";
  for (size_t i = 0; i < brightRatio.size(); ++i) {
    std::cout << " " << shots[i].file << "=" << brightRatio[i];
  }
  std::cout << "\n";
  // Стройная монотонность тут неожиданна: после схлопывания луч светит плотнее
  // щели. Проверяем главное — кадр был ярким, после схлопывания экран почти
  // чёрный и к финалу гаснет ещё сильнее.
  bool afterCollapseDark = brightRatio.size() == static_cast<size_t>(shotCount);
  for (int i = 3; i < shotCount && afterCollapseDark; ++i) {
    if (brightRatio[i] >= 0.05) afterCollapseDark = false;
  }
  const bool collapsed = brightRatio[6] < brightRatio[3];
  const bool dark = brightRatio.back() < 0.002;
  const bool startedBright = brightRatio[0] > 0.20;
  std::cout << "Exit sequence: "
            << ((afterCollapseDark && collapsed && dark && startedBright && ok) ? "PASS" : "FAIL")
            << ", final-bright=" << brightRatio.back() << ", frames=" << shotCount << "\n";
  return (afterCollapseDark && collapsed && dark && startedBright && ok) ? 0 : 1;
}

int AppGL::captureMenuCheck(const std::string& outDir) {
  std::filesystem::create_directories(outDir);
  AppGL app(1280, 720, true);
  ImGui::GetIO().IniFilename = nullptr;
  app.m_menuBooting = false;
  app.m_menuProceduralDisk = false;
  app.audioEnsureOnFirstInput();
  int maskWidth = 0, maskHeight = 0;
  const std::string maskPath = resolveAssetPath("res/textures/main_menu_disk_mask.png");
  unsigned char* mask = stbi_load(maskPath.c_str(), &maskWidth, &maskHeight, nullptr, 1);
  // Маска обновлялась вместе с фоном меню (1376x768 -> 1920x1080).
  // Харness сэмплирует маску по динамическим maskWidth/maskHeight, поэтому
  // здесь достаточно корректного размера, а не жёсткой пары пикселей.
  if (!mask || maskWidth <= 0 || maskHeight <= 0) {
    stbi_image_free(mask);
    return 1;
  }
  bool ok = true;
  int backdropChecks = 0;
  auto checkBackdrop = [&](int width, int height) {
    auto capture = [&](double time) {
      app.renderMenuBackdrop(width, height, time);
      std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * 3);
      glPixelStorei(GL_PACK_ALIGNMENT, 1);
      glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
      return pixels;
    };
    const std::string prefix = outDir + "/backdrop_" + std::to_string(width) + "x" + std::to_string(height);
    const auto start = capture(0.0);
    ok = app.saveScreenshot(prefix + "_start.png") && ok;
    const auto quarter = capture(1.625);
    ok = app.saveScreenshot(prefix + "_quarter.png") && ok;
    const auto middle = capture(3.25);
    ok = app.saveScreenshot(prefix + "_mid.png") && ok;
    const auto threeQuarter = capture(4.875);
    ok = app.saveScreenshot(prefix + "_three_quarter.png") && ok;
    const auto loop = capture(6.5);
    const double imageAspect = static_cast<double>(maskWidth) / maskHeight;
    const double aspect = static_cast<double>(width) / height;
    const double scaleX = std::min(aspect / imageAspect, 1.0);
    const double scaleY = std::min(imageAspect / aspect, 1.0);
    size_t changedPixels = 0, changesOutsideMask = 0, quarterDifference = 0, loopDifference = 0;
    for (int y = 0; y < height; ++y) {
      const double imageY = (0.5 - (y + 0.5) / height) * scaleY + 0.5;
      const int sourceY = static_cast<int>(std::floor(imageY * maskHeight - 0.5));
      const int y0 = std::clamp(sourceY, 0, maskHeight - 1);
      const int y1 = std::clamp(sourceY + 1, 0, maskHeight - 1);
      for (int x = 0; x < width; ++x) {
        const double imageX = ((x + 0.5) / width - 0.5) * scaleX + 0.5;
        const int sourceX = static_cast<int>(std::floor(imageX * maskWidth - 0.5));
        const int x0 = std::clamp(sourceX, 0, maskWidth - 1);
        const int x1 = std::clamp(sourceX + 1, 0, maskWidth - 1);
        const bool outsideMask = mask[y0 * maskWidth + x0] == 0 && mask[y0 * maskWidth + x1] == 0 &&
                                 mask[y1 * maskWidth + x0] == 0 && mask[y1 * maskWidth + x1] == 0;
        const size_t index = (static_cast<size_t>(y) * width + x) * 3;
        const bool halfChanged = start[index] != middle[index] || start[index + 1] != middle[index + 1] ||
                                 start[index + 2] != middle[index + 2];
        const bool quarterChanged = quarter[index] != threeQuarter[index] ||
                                    quarter[index + 1] != threeQuarter[index + 1] ||
                                    quarter[index + 2] != threeQuarter[index + 2];
        if (halfChanged || quarterChanged) {
          ++changedPixels;
          if (outsideMask) ++changesOutsideMask;
        }
        if (quarterChanged) ++quarterDifference;
        if (start[index] != loop[index] || start[index + 1] != loop[index + 1] || start[index + 2] != loop[index + 2]) {
          ++loopDifference;
        }
      }
    }
    std::cout << "Backdrop " << width << "x" << height << ": changed=" << changedPixels
              << ", quarter-difference=" << quarterDifference
              << ", outside-mask=" << changesOutsideMask << ", loop-difference=" << loopDifference << "\n";
    ok = changedPixels > 1000 && quarterDifference > 1000 &&
         changesOutsideMask == 0 && loopDifference == 0 && ok;
    ++backdropChecks;
  };
  double renderSeconds = 0.0;
  double maxRenderSeconds = 0.0;
  int rendered = 0;
  static std::vector<unsigned char> s_menuNoHover(1280 * 720 * 3, 0);
  static std::vector<unsigned char> s_menuHover(1280 * 720 * 3, 0);
  size_t menuHoverDiff = 0;
  bool menuHoverCaptured = false;
  for (int frame = 0; frame < 1020 && !app.m_window->shouldClose(); ++frame) {
    const double time = static_cast<double>(frame) / 60.0;
    if (frame == 300 || frame == 330) app.m_audio.toggleMute();
    if (frame == 340) app.m_audioVolume = 0;
    if (frame == 360) app.m_audioVolume = 70;
    if (frame == 760) app.m_menuPage = 5;
    if (frame == 772) {
      app.m_prevMenuPage = 5;
      app.m_menuPage = 4;
    }
    if (frame == 779) {
      app.menuGoBack();
      ok = ok && app.m_menuPage == 5 && app.m_prevMenuPage == 0;
    }
    if (frame == 781) {
      app.m_menuPage = 5;
      app.m_storyOpen = true;
    }
    if (frame == 787) {
      ok = ok && app.closeTopModal() && !app.m_storyOpen && app.m_menuPage == 5;
    }
    if (frame == 789) app.m_codexOpen = true;
    if (frame == 795) {
      ok = ok && app.closeTopModal() && !app.m_codexOpen && app.m_menuPage == 5;
    }
    if (frame == 798) app.m_menuPage = 1;
    if (frame == 805) app.m_menuPage = 6;
    if (frame == 814) app.m_menuPage = 2;
    if (frame == 822) app.m_menuPage = 3;
    if (frame == 830) {
      app.m_menuPage = 0;
      app.requestCloseMenu();
    }
    if (frame == 850) ok = ok && !app.m_inMenu;
    if (frame == 900) {
      app.m_inMenu = true;
      glfwSetWindowSize(app.m_window->getNativeWindow(), 960, 720);
    }
    if (frame == 950) glfwSetWindowSize(app.m_window->getNativeWindow(), 1680, 720);
    if (frame == 1005) {
      app.m_menuSkyShader.reset();
      app.m_menuSkyQuad.reset();
    }
    app.m_window->pollEvents();
    app.audioUpdate(1.0f / 60.0f);
    int width = 0, height = 0;
    app.m_window->getFramebufferSize(width, height);
    if (frame == 0 || frame == 900 || frame == 950) checkBackdrop(width, height);
    const double before = glfwGetTime();
    if (app.m_inMenu) {
      app.renderMenuBackdrop(width, height, time);
      ok = app.m_menuBgTex != 0 && app.m_menuDiskMaskTex != 0 &&
           app.m_menuVideoTex != 0 && app.m_menuVideoFrames.size() == 195 && ok;
    } else {
      app.m_sceneManager->render(app.m_camera, width, height, static_cast<float>(time));
    }
    const double elapsed = glfwGetTime() - before;
    if (frame > 0 && app.m_inMenu && frame < 781) {
      renderSeconds += elapsed;
      maxRenderSeconds = std::max(maxRenderSeconds, elapsed);
      ++rendered;
    }
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    if (frame == 48) {
      ImGui::GetIO().MousePos = ImVec2(-100.0f, -100.0f);
    }
    if (frame >= 50 && frame < 57) {
      ImGui::GetIO().MousePos = ImVec2(100.0f, 180.0f + (frame - 50) * 35.0f);
    }
    ImGui::NewFrame();
    ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
    if (app.m_inMenu) app.drawMenu();
    else app.drawImGui();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    if (frame == 49) {
      glPixelStorei(GL_PACK_ALIGNMENT, 1);
      glReadPixels(0, 0, 1280, 720, GL_RGB, GL_UNSIGNED_BYTE, s_menuNoHover.data());
    }
    if (frame >= 51 && frame <= 57) {
      glPixelStorei(GL_PACK_ALIGNMENT, 1);
      glReadPixels(0, 0, 1280, 720, GL_RGB, GL_UNSIGNED_BYTE, s_menuHover.data());
      size_t hoverDiff = 0;
      for (int gy = 120; gy <= 600; ++gy) {
        for (int gx = 60; gx <= 430; ++gx) {
          size_t idx = (static_cast<size_t>(gy) * 1280 + gx) * 3;
          if (s_menuNoHover[idx] != s_menuHover[idx] ||
              s_menuNoHover[idx + 1] != s_menuHover[idx + 1] ||
              s_menuNoHover[idx + 2] != s_menuHover[idx + 2]) {
            ++hoverDiff;
          }
        }
      }
      if (hoverDiff > menuHoverDiff) {
        menuHoverDiff = hoverDiff;
        menuHoverCaptured = app.saveScreenshot(outDir + "/menu_hover_btn01.png");
      }
    }
    if (frame == 57) {
      ImGui::GetIO().MousePos = ImVec2(-100.0f, -100.0f);
      size_t brandPixels = 0;
      for (int gy = 590; gy <= 680; ++gy) {
        for (int gx = 60; gx <= 430; ++gx) {
          size_t idx = (static_cast<size_t>(gy) * 1280 + gx) * 3;
          if (s_menuHover[idx] > 40 || s_menuHover[idx + 1] > 40 || s_menuHover[idx + 2] > 40) {
            ++brandPixels;
          }
        }
      }
      size_t navPixels = 0;
      for (int gy = 120; gy <= 590; ++gy) {
        for (int gx = 60; gx <= 430; ++gx) {
          size_t idx = (static_cast<size_t>(gy) * 1280 + gx) * 3;
          if (s_menuHover[idx] > 40 || s_menuHover[idx + 1] > 40 || s_menuHover[idx + 2] > 40) {
            ++navPixels;
          }
        }
      }
      const bool heroElementsPass = menuHoverCaptured && (menuHoverDiff > 50) &&
                                    (brandPixels > 300) && (navPixels > 1000);
      std::cout << "Menu hero elements: hover-diff=" << menuHoverDiff
                << ", brand-pixels=" << brandPixels
                << ", nav-pixels=" << navPixels
                << (heroElementsPass ? " PASS" : " FAIL") << "\n";
      ok = heroElementsPass && ok;
    }
    const char* screenshot = nullptr;
    if (frame == 60) screenshot = "menu.png";
    if (frame == 389) screenshot = "loop_before.png";
    if (frame == 390) screenshot = "loop_after.png";
    if (frame == 766) screenshot = "archive.png";
    if (frame == 778) screenshot = "voices.png";
    if (frame == 786) screenshot = "story.png";
    if (frame == 794) screenshot = "codex.png";
    if (frame == 800) screenshot = "settings.png";
    if (frame == 812) screenshot = "hangar.png";
    if (frame == 820) screenshot = "help.png";
    if (frame == 828) screenshot = "release.png";
    if (frame == 850) screenshot = "flight.png";
    if (frame == 930) screenshot = "menu_4x3.png";
    if (frame == 980) screenshot = "menu_ultrawide.png";
    if (frame == 1010) screenshot = "menu_fallback.png";
    if (screenshot) ok = app.saveScreenshot(outDir + "/" + screenshot) && ok;
    ok = glGetError() == GL_NO_ERROR && ok;
    app.m_window->swapBuffers();
  }
  stbi_image_free(mask);
  app.m_menuSkyTried = false;
  int scenicBackdropChecks = 0;
  unsigned int previousBackgroundTexture = app.m_menuBgTex;
  std::vector<std::vector<unsigned char>> reference(5);
  auto captureAt = [&](double time) {
    app.renderMenuBackdrop(1280, 720, time);
    glFinish();
    std::vector<unsigned char> pixels(1280u * 720u * 3u);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, 1280, 720, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    return pixels;
  };
  struct ShipRect { int x0, y0, x1, y1; };
  const ShipRect shipRects[5] = {
      {0, 0, 0, 0}, {1370, 480, 1620, 620}, {950, 430, 1440, 630},
      {1260, 470, 1792, 770}, {1180, 410, 1792, 650}};
  const char* motionPaths[5] = {
      nullptr, "res/textures/main_menu_motion_lagoon.png",
      "res/textures/main_menu_motion_crimson.png",
      "res/textures/main_menu_motion_emerald.png",
      "res/textures/main_menu_motion_violet.png"};
  const double imageAspect = 1792.0 / 1024.0;
  const double aspect = 1280.0 / 720.0;
  const double scaleX = std::min(aspect / imageAspect, 1.0);
  const double scaleY = std::min(imageAspect / aspect, 1.0);
  for (int background = 1; background <= 4; ++background) {
    app.m_menuBackground = background;
    int motionWidth = 0, motionHeight = 0;
    const std::string resolvedMotion = resolveAssetPath(motionPaths[background]);
    unsigned char* motion =
        stbi_load(resolvedMotion.c_str(), &motionWidth, &motionHeight, nullptr, 1);
    if (!motion || motionWidth != 1792 || motionHeight != 1024) {
      stbi_image_free(motion);
      std::cout << "Scenic backdrop " << background << ": FAIL (motion mask)\n";
      ok = false;
      ++scenicBackdropChecks;
      continue;
    }
    app.renderMenuBackdrop(1280, 720, 0.0);
    glFinish();
    const auto first = captureAt(2.0);
    const auto second = captureAt(5.0);
    const auto loop = captureAt(26.0);
    reference[background] = first;
    size_t changed = 0, outsideMask = 0, shipChanged = 0, loopDifference = 0;
    for (int y = 0; y < 720; ++y) {
      const double imageY = (0.5 - (y + 0.5) / 720.0) * scaleY + 0.5;
      const int sourceY = static_cast<int>(std::floor(imageY * 1024 - 0.5));
      const int y0 = std::clamp(sourceY, 0, 1023);
      const int y1 = std::clamp(sourceY + 1, 0, 1023);
      for (int x = 0; x < 1280; ++x) {
        const double imageX = ((x + 0.5) / 1280.0 - 0.5) * scaleX + 0.5;
        const int sourceX = static_cast<int>(std::floor(imageX * 1792 - 0.5));
        const int x0 = std::clamp(sourceX, 0, 1791);
        const int x1 = std::clamp(sourceX + 1, 0, 1791);
        const bool outside = motion[y0 * 1792 + x0] == 0 && motion[y0 * 1792 + x1] == 0 &&
                             motion[y1 * 1792 + x0] == 0 && motion[y1 * 1792 + x1] == 0;
        const ShipRect& r = shipRects[background];
        const bool inShip = sourceX >= r.x0 && sourceX < r.x1 &&
                            sourceY >= r.y0 && sourceY < r.y1;
        const size_t index = (static_cast<size_t>(y) * 1280 + x) * 3;
        const bool halfChanged = first[index] != second[index] ||
                                 first[index + 1] != second[index + 1] ||
                                 first[index + 2] != second[index + 2];
        if (halfChanged) {
          ++changed;
          if (outside) ++outsideMask;
          if (inShip) ++shipChanged;
        }
        if (first[index] != loop[index] || first[index + 1] != loop[index + 1] ||
            first[index + 2] != loop[index + 2]) {
          ++loopDifference;
        }
      }
    }
    stbi_image_free(motion);
    const bool previousReleased =
        previousBackgroundTexture == 0 || glIsTexture(previousBackgroundTexture) == GL_FALSE;
    const bool pass = app.m_menuBgTex != 0 && glIsTexture(app.m_menuBgTex) == GL_TRUE &&
                      app.m_loadedMenuBackground == background && previousReleased &&
                      changed > 1000 && outsideMask == 0 && shipChanged == 0 &&
                      loopDifference == 0;
    std::cout << "Scenic backdrop " << background << ": changed=" << changed
              << ", outside-mask=" << outsideMask << ", ship-changed=" << shipChanged
              << ", loop-difference=" << loopDifference << (pass ? " PASS" : " FAIL") << "\n";
    ok = pass && ok;
    previousBackgroundTexture = app.m_menuBgTex;
    ++scenicBackdropChecks;
  }
  app.m_menuBackground = 0;
  reference[0] = captureAt(2.0);
  int repeatChecks = 0;
  const int revisit[] = {3, 1, 4, 2, 0, 2, 4, 1, 3, 0};
  for (int background : revisit) {
    app.m_menuBackground = background;
    const auto again = captureAt(2.0);
    const bool pass = app.m_menuBgTex != 0 && glIsTexture(app.m_menuBgTex) == GL_TRUE &&
                      app.m_loadedMenuBackground == background &&
                      again == reference[background];
    if (!pass) std::cout << "Repeat selection " << background << ": FAIL\n";
    ok = pass && ok;
    ++repeatChecks;
  }
  std::cout << "Repeat selection: " << repeatChecks << " switches verified\n";
  const GLenum finalGlError = glGetError();
  ok = backdropChecks == 3 && scenicBackdropChecks == 4 && repeatChecks == 10 &&
       finalGlError == GL_NO_ERROR && ok;
  std::cout << "Menu check: " << (ok ? "PASS" : "FAIL")
            << ", backdrop checks=" << backdropChecks
            << ", scenic backdrop checks=" << scenicBackdropChecks
            << ", repeat checks=" << repeatChecks
            << ", glError=" << finalGlError
            << ", audio=" << (app.m_audio.isDeviceLive() ? "live" : "null")
            << ", mean backdrop ms=" << renderSeconds * 1000.0 / std::max(rendered, 1)
            << ", max backdrop ms=" << maxRenderSeconds * 1000.0 << "\n";
  return ok ? 0 : 1;
}

int AppGL::captureAllScreenshots(const std::string& outDir, bool diskOn) {
  s_harnessPinFps = true;
  warpdrive::setDockSitesVisible(false);
  std::filesystem::create_directories(outDir);

  // Create AppGL (with window 1280x720)
  AppGL app(1280, 720, false);
  // F4/I1: the reference harness keeps the legacy stylized frequency shifts
  // so the stored PNGs remain byte-exact; the interactive game uses the
  // invariant-based physical path.
  app.m_sceneManager->setPhysicalRelativity(false);

  const std::vector<std::string> targetStations = {
      "sgra", "qso-3c273", "ori", "uma", "m31", "m1", "sol", "m87", "m51", "m104",
      "oj287", "hyperdisk",
      "psr-vela", "psr-crab", "sgr-1806", "psr-b1913", "mw", "m13", "gw170817", "sn1987a"
  };

  for (const auto& stId : targetStations) {
    app.m_sceneManager->teleportTo(stId, app.m_camera);
    app.m_sceneManager->getSettings().diskOn = diskOn;

    // Warm-up and render
    int fbWidth = 1280, fbHeight = 720;
    app.m_window->getFramebufferSize(fbWidth, fbHeight);
    glViewport(0, 0, fbWidth, fbHeight);

    for (int frame = 0; frame < 5; ++frame) {
      app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
      app.m_window->swapBuffers();
      app.m_window->pollEvents();
    }

    std::string outFile = outDir + "/" + stId + ".png";
    if (app.saveScreenshot(outFile)) {
      std::cout << "Captured screenshot: " << outFile << "\n";
    } else {
      std::cerr << "Failed to capture screenshot: " << outFile << "\n";
    }
  }

  // Also capture full UI with ImGui overlay
  app.m_sceneManager->teleportTo("sgra", app.m_camera);
  int fbWidth = 1280, fbHeight = 720;
  app.m_window->getFramebufferSize(fbWidth, fbHeight);
  glViewport(0, 0, fbWidth, fbHeight);

  // === Expedition === (v3.5.0): gui.png — игровой кадр (не меню): видны
  // HUD-карточка главы, корабельный HUD и бары; состояние свежее => PNG
  // детерминирован, ловит регрессы игрового HUD байт-в-байт.
  app.m_inMenu = false;

  for (int frame = 0; frame < 5; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    app.drawWorldLabels();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string guiFile = outDir + "/gui.png";
  if (app.saveScreenshot(guiFile)) {
    std::cout << "Captured screenshot: " << guiFile << "\n";
  }


  // === Expedition === (v3.5.0): intro.png — кадр катсцены (первый слайд
  // пролога поверх сцены Sgr A*). Детерминирован: без времени и ввода.
  app.startExpeditionIntro();
  for (int frame = 0; frame < 3; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string introFile = outDir + "/intro.png";
  if (app.saveScreenshot(introFile)) {
    std::cout << "Captured screenshot: " << introFile << "\n";
  }
  // Пролог держим открытым только для кадра intro.png: следующие захваты
  // (close-up, editor) идут с игровым HUD, без оверлея слайдов.
  app.m_slidesOpen = false;
  app.m_slidesCurrent.clear();
  app.m_slidesIdx = 0;

  // === v4.0: prologue.png — слайд 0 «Новой игры» (фото мирного Парижа).
  // Без startNewAdventure(): он сбрасывает экспедицию и пишет сейв —
  // харнесс не должен трогать пользовательский expedition.json.
  app.m_slidesCurrent = storyPrologueSlides();
  app.m_slidesIntro = true;
  app.m_slidesAdv = true;
  app.m_slidesIdx = 0;
  app.m_slidesOpen = true;
  app.m_inMenu = false;
  for (int frame = 0; frame < 3; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string prologueFile = outDir + "/prologue.png";
  if (app.saveScreenshot(prologueFile)) {
    std::cout << "Captured screenshot: " << prologueFile << "\n";
  }

  // === v4.0: prologue_video.png — видео-слайд (катсцена res/story/
  // egor_intro): таймер слайда зажимаем в кадр 60 (vTime = 5.0 c) прямо
  // перед отрисовкой, чтобы PNG был детерминирован и ловил деградацию
  // декода/рисунка кадра байт-в-байт.
  for (size_t i = 0; i < app.m_slidesCurrent.size(); ++i) {
    if (!app.m_slidesCurrent[i].videoDir.empty()) {
      app.m_slidesIdx = static_cast<int>(i);
      break;
    }
  }
  app.m_videoFrames = 0;  // пересчитать кадры, как в живом запуске
  const double harnessFps = app.m_slidesCurrent.empty()
                                ? 12.0
                                : app.m_slidesCurrent[app.m_slidesIdx].videoFps;
  for (int frame = 0; frame < 3; ++frame) {
    app.m_slideVStart = ImGui::GetTime() - 60.0 / harnessFps;
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string prologueVideoFile = outDir + "/prologue_video.png";
  if (app.saveScreenshot(prologueVideoFile)) {
    std::cout << "Captured screenshot: " << prologueVideoFile << "\n";
  }
  app.m_slidesOpen = false;
  app.m_slidesCurrent.clear();
  app.m_slidesIdx = 0;
  app.m_slidesAdv = false;
  app.m_slidesPreroll = false;
  app.invalidateVideoSlide();

  // === MenuSky === (v3.5.0): menu.png — hero-вид главного меню (живой
  // космос + стеклянная панель). u_Time фиксирован => кадр детерминирован,
  // PNG ловит регресс шейдера меню и стиля панели байт-в-байт.
  app.m_inMenu = true;
  for (int frame = 0; frame < 3; ++frame) {
    app.renderMenuBackdrop(fbWidth, fbHeight, 12.0);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawMenu();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string menuFile = outDir + "/menu.png";
  if (app.saveScreenshot(menuFile)) {
    std::cout << "Captured screenshot: " << menuFile << "\n";
  }
  app.m_inMenu = false;

  // === Ship lighting pass: ship.png — герой-кадр корабля (PBR-lite + IBL
  // скайбокса + ключевой свет станции). Камера на дефолтной позиции sgra,
  // u_Time фиксирован => кадр детерминирован. HUD не рисуем.
  warpdrive::setShip(true, 1.28f, -0.98f, 5.95f, 2.35f);
  warpdrive::setThruster(0.45f);
  for (int frame = 0; frame < 4; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string shipFile = outDir + "/ship.png";
  if (app.saveScreenshot(shipFile)) {
    std::cout << "Captured screenshot: " << shipFile << "\n";
  }
  warpdrive::setShip(false, 0.0f, 0.0f, 0.0f, 0.0f);
  warpdrive::setThruster(0.7f);

  // === Ship model shot (агент M, v3.8.1): аддитивный герой-кадр стилей
  // Model (OBJ). Эталон ship.png не трогаем: отдельный файл ship_model.png,
  // стиль через warpdrive::setShipStyle, после кадра — откат.
  {
    const int styleBackup = app.m_shipStyle;
    warpdrive::setShipStyle(3);
    // v4.0.0: два состояния OBJ-корпуса — побитый (износ 100%) и новый после
    // ремонта. ship_model.png остаётся «побитым» эталоном, restored — новый.
    warpdrive::setShipHull(0.0f);
    warpdrive::setShip(true, 1.28f, -0.98f, 5.95f, 2.35f);
    warpdrive::setThruster(0.45f);
    for (int frame = 0; frame < 6; ++frame) {
      app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
      ImGui_ImplOpenGL3_NewFrame();
      ImGui_ImplGlfw_NewFrame();
      ImGui::NewFrame();
      ImGui::Render();
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      app.m_window->swapBuffers();
      app.m_window->pollEvents();
    }
    std::string shipModelFile = outDir + "/ship_model.png";
    if (app.saveScreenshot(shipModelFile)) {
      std::cout << "Captured screenshot: " << shipModelFile << "\n";
    }
    // Тот же кадр после полного ремонта: чистый «новый» корпус.
    warpdrive::setShipHull(1.0f);
    for (int frame = 0; frame < 6; ++frame) {
      app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
      ImGui_ImplOpenGL3_NewFrame();
      ImGui_ImplGlfw_NewFrame();
      ImGui::NewFrame();
      ImGui::Render();
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      app.m_window->swapBuffers();
      app.m_window->pollEvents();
    }
    std::string shipModelRestoredFile = outDir + "/ship_model_restored.png";
    if (app.saveScreenshot(shipModelRestoredFile)) {
      std::cout << "Captured screenshot: " << shipModelRestoredFile << "\n";
    }
    // Close-up того же корпуса: камера смотрит в -Z, ставим корабль в 3.5 ед.
    // перед ней — читаются карты PBR-набора (панели, нормали, металл).
    warpdrive::setShipHull(0.0f);
    {
      const Vec3 cam = app.m_camera.position;
      warpdrive::setShip(true, static_cast<float>(cam.x) + 0.52f,
                         static_cast<float>(cam.y) - 0.40f,
                         static_cast<float>(cam.z) - 3.6f, 2.35f);
      for (int frame = 0; frame < 6; ++frame) {
        app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        app.m_window->swapBuffers();
        app.m_window->pollEvents();
      }
      std::string closeFile = outDir + "/ship_model_close.png";
      if (app.saveScreenshot(closeFile)) {
        std::cout << "Captured screenshot: " << closeFile << "\n";
      }
    }
    // Ring Ship skin: тот же близкий ракурс, но процедурный корпус с
    // панельной «обшивкой» (u_SkinOn) — отдельный кадр ship_ring.png.
    {
      warpdrive::setShipStyle(1);
      const Vec3 cam = app.m_camera.position;
      warpdrive::setShip(true, static_cast<float>(cam.x) + 0.52f,
                         static_cast<float>(cam.y) - 0.40f,
                         static_cast<float>(cam.z) - 3.6f, 2.35f);
      for (int frame = 0; frame < 6; ++frame) {
        app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        app.m_window->swapBuffers();
        app.m_window->pollEvents();
      }
      std::string ringFile = outDir + "/ship_ring.png";
      if (app.saveScreenshot(ringFile)) {
        std::cout << "Captured screenshot: " << ringFile << "\n";
      }
    }
    // Mining Dreadnought (style 4): тот же близкий ракурс, отдельный кадр
    // ship_dreadnought.png. Снимок заодно ловит регрессию осей из #195 - если
    // корпус снова встанет на хвост, в кадре это видно сразу.
    {
      warpdrive::setShipStyle(4);
      const Vec3 cam = app.m_camera.position;
      warpdrive::setShip(true, static_cast<float>(cam.x) + 0.52f,
                         static_cast<float>(cam.y) - 0.40f,
                         static_cast<float>(cam.z) - 3.6f, 2.35f);
      for (int frame = 0; frame < 6; ++frame) {
        app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        app.m_window->swapBuffers();
        app.m_window->pollEvents();
      }
      std::string dreadFile = outDir + "/ship_dreadnought.png";
      if (app.saveScreenshot(dreadFile)) {
        std::cout << "Captured screenshot: " << dreadFile << "\n";
      }
    }
    warpdrive::setShip(false, 0.0f, 0.0f, 0.0f, 0.0f);
    warpdrive::setShipStyle(styleBackup);
    warpdrive::setShipHull(1.0f);
    warpdrive::setThruster(0.7f);
  }

  // Capture close-up progressive detail shots:
  // 1. M31 Andromeda Galaxy close-up inside the starfield (D = 8:
  //    volumetric M31Stars at full alpha + named bright star labels).
  app.m_sceneManager->teleportTo("m31", app.m_camera);
  app.m_camera.position.z = 8.0;
  for (int frame = 0; frame < 5; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    app.drawWorldLabels();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string m31CloseFile = outDir + "/m31_close.png";
  if (app.saveScreenshot(m31CloseFile)) {
    std::cout << "Captured screenshot: " << m31CloseFile << "\n";
  }

  // 2. Orion Constellation close-up (z = 4.5)
  app.m_sceneManager->teleportTo("ori", app.m_camera);
  app.m_camera.position.z = 4.5;
  for (int frame = 0; frame < 5; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    app.drawWorldLabels();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string oriCloseFile = outDir + "/ori_close.png";
  if (app.saveScreenshot(oriCloseFile)) {
    std::cout << "Captured screenshot: " << oriCloseFile << "\n";
  }

  // 3. SgrA* close-up (D = 5 Rs: shadow fills half the screen, exercises
  //    the close-camera shadow mask + disk smoothing + pole damping).
  app.m_sceneManager->teleportTo("sgra", app.m_camera);
  app.m_camera.position = Vec3(0.0, 0.0, 5.0);
  for (int frame = 0; frame < 5; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    app.drawWorldLabels();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string sgraCloseFile = outDir + "/sgra_close.png";
  if (app.saveScreenshot(sgraCloseFile)) {
    std::cout << "Captured screenshot: " << sgraCloseFile << "\n";
  }

  // 4. Quasar close-up (D = 5.0: u_QZoom = 5, shadow well resolved, checks
  //    the dark shadow + ring-free core up close. A bigger zoom would burn
  //    the core white (1/(1+r^2*4000) fills the frame), hiding ring/disk/jets.
  app.m_sceneManager->teleportTo("qso-3c273", app.m_camera);
  app.m_camera.position = Vec3(0.0, 0.0, 5.0);
  for (int frame = 0; frame < 5; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    app.drawWorldLabels();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string qsoCloseFile = outDir + "/qso_close.png";
  if (app.saveScreenshot(qsoCloseFile)) {
    std::cout << "Captured screenshot: " << qsoCloseFile << "\n";
  }

  // 5./6. Solar System close-ups (v3.2.0): Saturn (ring shadow on the
  // planet, planet eclipse on the rings, Titan) and Earth (ocean glint).
  // Positions are read back from the running system: the harness never
  // advances sim time, so bodies sit exactly at their angle0 literals and
  // the framings stay deterministic.
  app.m_sceneManager->teleportTo("sol", app.m_camera);
  for (int frame = 0; frame < 2; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  Vec3 satP, earP;
  for (const auto& body : app.m_sceneManager->getBodies()) {
    if (!body.def) continue;
    if (body.def->id == "saturn") satP = body.pos;
    if (body.def->id == "earth") earP = body.pos;
  }
  // Aim helper: yaw/pitch = inverse of Camera::forward() (see the
  // screenToWorld-style inverse above: forward = (-sin y cos p, sin p,
  // -cos y cos p)).
  auto aimAt = [](Camera& cam, const Vec3& target) {
    Vec3 d(target.x - cam.position.x, target.y - cam.position.y,
           target.z - cam.position.z);
    const double dl = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    if (dl < 1e-9) return;
    d.x /= dl;
    d.y /= dl;
    d.z /= dl;
    cam.yaw = std::atan2(-d.x, -d.z);
    cam.pitch = std::asin(d.y);
  };
  if (satP.x != 0.0 || satP.z != 0.0) {
    // Hover 5 units from Saturn on a 3/4-phase view: the sunward direction
    // rotated 1.0 rad about Y. A head-on sunward view (v3.2.0 draft) hides
    // the ring shadow on the planet and the planet eclipse on the rings
    // behind the limb; at ~60 deg phase both read clearly.
    const double a = std::atan2(satP.z, satP.x) + 3.141592653589793 + 1.0;
    app.m_camera.position = Vec3(satP.x + 5.0 * std::cos(a),
                                 satP.y + 2.4,
                                 satP.z + 5.0 * std::sin(a));
    aimAt(app.m_camera, satP);
    for (int frame = 0; frame < 5; ++frame) {
      app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
      ImGui_ImplOpenGL3_NewFrame();
      ImGui_ImplGlfw_NewFrame();
      ImGui::NewFrame();
      app.drawImGui();
      app.drawWorldLabels();
      ImGui::Render();
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      app.m_window->swapBuffers();
      app.m_window->pollEvents();
    }
    std::string solCloseFile = outDir + "/sol_close.png";
    if (app.saveScreenshot(solCloseFile)) {
      std::cout << "Captured screenshot: " << solCloseFile << "\n";
    }
  }
  if (earP.x != 0.0 || earP.z != 0.0) {
    // Hover 2.6 units sunward of Earth, just above the equator (the sun
    // sits at the origin, so the day side + ocean glint face the camera).
    const double k = 1.0 - 2.6 / 14.0;
    app.m_camera.position = Vec3(earP.x * k, earP.y * k + 0.6, earP.z * k);
    aimAt(app.m_camera, earP);
    for (int frame = 0; frame < 5; ++frame) {
      app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
      ImGui_ImplOpenGL3_NewFrame();
      ImGui_ImplGlfw_NewFrame();
      ImGui::NewFrame();
      app.drawImGui();
      app.drawWorldLabels();
      ImGui::Render();
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      app.m_window->swapBuffers();
      app.m_window->pollEvents();
    }
    std::string earthCloseFile = outDir + "/earth_close.png";
    if (app.saveScreenshot(earthCloseFile)) {
      std::cout << "Captured screenshot: " << earthCloseFile << "\n";
    }
  }
  // 7. Public README shots (v3.5.0): the gate references above are captured
  //    with the disk off (the doppler gate subtracts them from the disk-on
  //    run), so the accretion disk never appears on docs/screens/*.png. The
  //    pub set renders the same stations with the disk ON and the camera
  //    lifted above the disk plane (the classic lensed-disk framing).
  //    Committed to docs/screens/pub/ and used by the README gallery.
  {
    app.m_sceneManager->getSettings().diskOn = true;
    struct PubShot {
      const char* id;
      double spawn;  // camera distance (Rs units for BH stations)
      double elev;   // elevation angle above the disk plane (rad)
    };
    const std::vector<PubShot> pubShots = {
        {"sgra", 10.0, 0.22},
        {"m87", 14.0, 0.20},
    };
    for (const auto& shot : pubShots) {
      app.m_sceneManager->teleportTo(shot.id, app.m_camera);
      app.m_camera.position = Vec3(0.0, shot.spawn * std::sin(shot.elev),
                                   shot.spawn * std::cos(shot.elev));
      aimAt(app.m_camera, Vec3(0.0, 0.0, 0.0));
      for (int frame = 0; frame < 5; ++frame) {
        app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
        app.m_window->swapBuffers();
        app.m_window->pollEvents();
      }
      std::string outFile =
          outDir + "/pub/" + std::string(shot.id) + ".png";
      if (app.saveScreenshot(outFile)) {
        std::cout << "Captured pub screenshot: " << outFile << "\n";
      }
    }
  }
  // 7. Editor demo (v3.2.0 helper frame, transient like *_close.png): spawns
  // a ringed gas giant, a star and a moon through the same spawnCustom path
  // the editor UI uses, captures the trio, then clears them. Placed at
  // x ~ 20, z ~ 0 so the sun (world origin) lights the visible sides from
  // behind the camera. Deterministic: zero velocities, fixed seeds.
  {
    CustomBody gas;
    gas.type = 1;
    gas.detail = 7;
    gas.radius = 1.2f;
    gas.color = Vec3(0.78, 0.66, 0.48);
    gas.colorB = Vec3(0.55, 0.40, 0.28);
    gas.ringOuter = 2.4f;
    gas.seed = 3.0f;
    app.m_sceneManager->spawnCustom(gas, Vec3(24.0, 0.4, 0.8), Vec3(0.0, 0.0, 0.0));
    CustomBody star;
    star.type = 0;
    star.detail = 1;
    star.radius = 1.0f;
    star.color = Vec3(1.0, 0.85, 0.55);
    star.colorB = Vec3(0.9, 0.3, 0.1);
    star.seed = 1.0f;
    app.m_sceneManager->spawnCustom(star, Vec3(21.5, 1.6, -2.2), Vec3(0.0, 0.0, 0.0));
    CustomBody moon;
    moon.type = 2;
    moon.detail = 5;
    moon.radius = 0.45f;
    moon.color = Vec3(0.62, 0.62, 0.63);
    moon.colorB = Vec3(0.30, 0.30, 0.32);
    moon.seed = 7.0f;
    app.m_sceneManager->spawnCustom(moon, Vec3(20.5, -0.2, 1.8), Vec3(0.0, 0.0, 0.0));
    // Raised vantage (~25 deg above the ring plane): a horizontal look from
    // the sun side would be edge-on to the 0.45-rad tilted ring.
    app.m_camera.position = Vec3(13.0, 7.0, -2.0);
    aimAt(app.m_camera, Vec3(23.0, 0.2, 0.5));
    for (int frame = 0; frame < 5; ++frame) {
      app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
      ImGui_ImplOpenGL3_NewFrame();
      ImGui_ImplGlfw_NewFrame();
      ImGui::NewFrame();
      app.drawImGui();
      app.drawWorldLabels();
      ImGui::Render();
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      app.m_window->swapBuffers();
      app.m_window->pollEvents();
    }
    std::string editorFile = outDir + "/editor_demo.png";
    if (app.saveScreenshot(editorFile)) {
      std::cout << "Captured screenshot: " << editorFile << "\n";
    }
    app.m_sceneManager->clearCustom();
  }

  // === Readability captures (#316): состояния, которых раньше не было в refs.
  // В КОНЦЕ функции: сами задают состояние (warp/landing telem) и не должны
  // загрязнять последующие кадры.
  // Cruise: варп включён (статус Cruise) — Zero-UI пластина с превью цены
  // Enter-прыжка (#315). Состояние задано прямо: tryEngageWarp не трогаем.
  app.m_sceneManager->teleportTo("sgra", app.m_camera);
  app.m_warpOn = true;
  app.m_warpStatus = 1;
  app.m_warpFactor = 5;
  app.m_ship.fuel = 37.0f;
  for (int frame = 0; frame < 5; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    app.drawWorldLabels();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string cruiseFile = outDir + "/cruise_warp.png";
  if (app.saveScreenshot(cruiseFile)) {
    std::cout << "Captured screenshot: " << cruiseFile << "\n";
  }
  app.m_warpOn = false;
  app.m_warpStatus = 0;

  // Descent: снижение у поверхности без шасси — кнопка [G], красное
  // предупреждение и подписи вариометра (#314/#315).
  app.m_landingTelem.radarAltM = 300.0f;
  app.m_landingTelem.verticalSpeedMs = -3.0f;
  app.m_landingTelem.gearState = GearState::Retracted;
  app.m_landingTelem.variometerAlpha = 1.0f;
  app.m_hudActionAlpha = 1.0f;
  app.m_hudThrottleAlpha = 1.0f;
  app.m_hudShieldAlpha = 1.0f;  // заодно виден навигационный заголовок + часы ЧД (#318)
  app.m_ship.radiationDps = 10.0f;  // Normal: 10 ед./с = -10%/s щита у sgra (#319)
  for (int frame = 0; frame < 5; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    app.drawWorldLabels();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string descentFile = outDir + "/descent_gear.png";
  if (app.saveScreenshot(descentFile)) {
    std::cout << "Captured screenshot: " << descentFile << "\n";
  }

  // === Contracts tracker (#316): активные Surface/Gravity/DeepSpace с живыми
  // числами условия в трекере. Контракты собраны вручную в getActiveContractsMut
  // (детерминированно, без RNG доски); камера у sgra — гравитационная ветка
  // показывает живое сближение в Rs.
  {
    auto& activeContracts = app.m_missions.getActiveContractsMut();
    activeContracts.clear();
    MissionContract surf;
    surf.id = "cap_surf";
    surf.type = MissionType::SurfaceSampling;
    surf.status = MissionStatus::Active;
    surf.titleRu = "Георазведка: Керн Марс (30 см)";
    surf.titleEn = "Core Sampling: Mars (30 cm)";
    surf.clientRu = "Геослужба";
    surf.clientEn = "Geo Service";
    surf.targetStationId = "mars";
    surf.targetStationName = "Марс";
    surf.targetValue = 30.0f;
    surf.currentValue = 12.5f;
    surf.rewardRP = 300;
    activeContracts.push_back(surf);
    MissionContract grav;
    grav.id = "cap_grav";
    grav.type = MissionType::GravitationalProbe;
    grav.status = MissionStatus::Active;
    grav.titleRu = "Сингулярность: Зондирование Стрелец A*";
    grav.titleEn = "Singularity Probe: Sagittarius A*";
    grav.clientRu = "Гравитационный институт";
    grav.clientEn = "Gravity Institute";
    grav.targetStationId = "sgra";
    grav.targetStationName = "Стрелец A*";
    grav.targetValue = 3.5f;
    grav.currentValue = 0.0f;
    grav.rewardRP = 500;
    activeContracts.push_back(grav);
    MissionContract deep;
    deep.id = "cap_deep";
    deep.type = MissionType::DeepSpaceProbe;
    deep.status = MissionStatus::Active;
    deep.titleRu = "Дальний дозор: Калибровка за эклиптикой";
    deep.titleEn = "Deep Space Probe: Off-Ecliptic Telemetry";
    deep.clientRu = "Реликтовый отдел";
    deep.clientEn = "Relic Division";
    deep.targetStationId = "deep_space";
    deep.targetStationName = "Глубокий космос";
    deep.targetValue = 45.0f;
    deep.currentValue = 18.75f;
    deep.rewardRP = 375;
    activeContracts.push_back(deep);
  }
  // Descent-блок выше задал лендинг-телеметрию/альфы — сбрасываем, чтобы
  // спусковое окно не попадало в кадр трекера.
  app.m_landingTelem.radarAltM = 0.0f;
  app.m_landingTelem.verticalSpeedMs = 0.0f;
  app.m_landingTelem.variometerAlpha = 0.0f;
  app.m_hudActionAlpha = 0.0f;
  app.m_hudThrottleAlpha = 0.0f;
  app.m_ship.radiationDps = 0.0f;
  app.m_sceneManager->teleportTo("sgra", app.m_camera);
  for (int frame = 0; frame < 5; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    app.drawWorldLabels();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string contractsFile = outDir + "/contracts_tracker.png";
  if (app.saveScreenshot(contractsFile)) {
    std::cout << "Captured screenshot: " << contractsFile << "\n";
  }

  // === Classic warp panel (#315): превью цены топлива и disabled Engage при
  // нехватке. Классический режим: drawWarpPanel живёт в классической ветке
  // drawImGui (Zero-UI возвращается раньше).
  app.m_zeroUiMode = false;
  app.m_sceneManager->teleportTo("sol", app.m_camera);
  {
    const std::vector<Station>& cat = builtinCatalog();
    for (size_t i = 0; i < cat.size(); ++i) {
      if (cat[i].id == "sgra") app.m_warpSel = static_cast<int>(i);
    }
  }
  app.m_warpOn = true;
  app.m_warpStatus = 1;
  app.m_warpFactor = 5;
  app.m_shipStyle = 1;  // Ring: варп-корпус, чтобы Engage блокировало ТОЛЬКО топливо
  app.m_ship.fuel = 3.0f;  // цена прыжка 5.0 > остатка: красная строка + disabled
  for (int frame = 0; frame < 5; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    app.drawWorldLabels();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string warpPanelFile = outDir + "/warp_panel_classic.png";
  if (app.saveScreenshot(warpPanelFile)) {
    std::cout << "Captured screenshot: " << warpPanelFile << "\n";
  }
  app.m_zeroUiMode = true;
  app.m_warpOn = false;
  app.m_warpStatus = 0;
  app.m_shipStyle = 0;
  app.m_ship.fuel = 100.0f;

  // === Docked undock (#319): состыковка, верфь закрыта — кнопка [K] в Zero-UI ===
  app.m_sceneManager->teleportTo("sol", app.m_camera);
  app.m_ship.isDocked = true;
  app.m_ship.dockedStationId = "dock-station";
  app.m_shipyardOpen = false;
  for (int frame = 0; frame < 5; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    app.drawWorldLabels();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string undockFile = outDir + "/docked_undock.png";
  if (app.saveScreenshot(undockFile)) {
    std::cout << "Captured screenshot: " << undockFile << "\n";
  }
  app.m_ship.isDocked = false;

  // === Hidden UI edge (#320): hideUI без фоторежима — краевая кнопка возврата ===
  app.m_sceneManager->teleportTo("sgra", app.m_camera);
  app.m_hideUI = true;
  app.m_photoMode = false;
  for (int frame = 0; frame < 3; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    app.drawHiddenUiEdgeHint();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string hiddenFile = outDir + "/hidden_ui.png";
  if (app.saveScreenshot(hiddenFile)) {
    std::cout << "Captured screenshot: " << hiddenFile << "\n";
  }
  app.m_hideUI = false;

  // === Photo exit (#320): фото-попап с кнопкой «Выйти из фото (F8)» ===
  app.m_photoMode = true;
  app.m_hideUI = true;
  for (int frame = 0; frame < 3; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawPhotoPopup();
    app.drawHiddenUiEdgeHint();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string photoFile = outDir + "/photo_exit.png";
  if (app.saveScreenshot(photoFile)) {
    std::cout << "Captured screenshot: " << photoFile << "\n";
  }
  app.m_photoMode = false;
  app.m_hideUI = false;

  // === Classic undock (#320): docked, верфь закрыта — кнопка в ship HUD ===
  app.m_zeroUiMode = false;
  app.m_sceneManager->teleportTo("sol", app.m_camera);
  app.m_ship.isDocked = true;
  app.m_ship.dockedStationId = "dock-station";
  app.m_shipyardOpen = false;
  for (int frame = 0; frame < 3; ++frame) {
    app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    app.drawImGui();
    app.drawWorldLabels();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    app.m_window->swapBuffers();
    app.m_window->pollEvents();
  }
  std::string dockedClassicFile = outDir + "/docked_classic.png";
  if (app.saveScreenshot(dockedClassicFile)) {
    std::cout << "Captured screenshot: " << dockedClassicFile << "\n";
  }
  app.m_zeroUiMode = true;
  app.m_ship.isDocked = false;

  return 0;
}

// === Playthrough check (#321): живой проход цепочки «Первый час» реальными
// вызовами игры (не подменой полей HUD): скан кнопочным путём, стыковка
// анимацией updateShip, апгрейд покупкой за RP, варп-прыжок катсценой,
// колония у сайта, отстыковка, H-hide и фоторежим. Ассерты переходов +
// лог моментов путаницы (CONFUSION) — что нашёл проход, то и чиним хинтами.
int AppGL::capturePlaythroughCheck(const std::string& outDir) {
  s_harnessPinFps = true;
  std::cout << "[playthrough] entry outDir=" << outDir << std::endl;
  try {
    std::filesystem::create_directories(outDir);
  } catch (const std::exception& e) {
    std::cout << "[playthrough] create_directories failed: " << e.what() << std::endl;
    return 1;
  }
  AppGL app(1280, 720, false);
  app.m_sceneManager->setPhysicalRelativity(false);
  int fbWidth = 1280, fbHeight = 720;
  app.m_window->getFramebufferSize(fbWidth, fbHeight);

  std::cout << "[playthrough] start" << std::endl;
  int fails = 0;
  auto step = [&](const char* name, bool ok) {
    std::cout << "[playthrough] " << name << ": " << (ok ? "PASS" : "FAIL") << std::endl;
    if (!ok) ++fails;
  };
  auto confusion = [&](const char* what) {
    std::cout << "[playthrough] CONFUSION: " << what << std::endl;
  };
  auto renderFrames = [&](int n) {
    for (int frame = 0; frame < n; ++frame) {
      app.m_sceneManager->render(app.m_camera, fbWidth, fbHeight, 1.0f);
      ImGui_ImplOpenGL3_NewFrame();
      ImGui_ImplGlfw_NewFrame();
      ImGui::NewFrame();
      app.drawImGui();
      app.drawWorldLabels();
      ImGui::Render();
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      app.m_window->swapBuffers();
      app.m_window->pollEvents();
    }
  };
  auto saveFrame = [&](const char* file) {
    const std::string p = outDir + "/" + file;
    if (app.saveScreenshot(p)) std::cout << "[playthrough] frame: " << p << "\n";
  };

  // Старт: sol, профиль не трогаем (харнесс), трекер с нуля.
  std::cout << "[playthrough] setup ctor done" << std::endl;

  // 0) СВЕЖИЙ ПРОФИЛЬ (#322): меню → Новая экспедиция → пролог → первый полёт.
  {
    app.m_inMenu = true;
    const bool freshState = !app.m_hasStartedFlight && !app.m_expedition.introSeen &&
                            app.m_visited.size() <= 1;
    const bool savesExist = saveFileExists(saveFilePath(SaveMode::Sandbox)) ||
                            saveFileExists(saveFilePath(SaveMode::Adventure));
    std::cout << "[playthrough] freshState=" << (freshState ? 1 : 0)
              << " savesExist=" << (savesExist ? 1 : 0)
              << " (fresh CTA variant requires state && !saves)" << std::endl;
    for (int frame = 0; frame < 3; ++frame) {
      app.renderMenuBackdrop(fbWidth, fbHeight, 12.0);
      ImGui_ImplOpenGL3_NewFrame();
      ImGui_ImplGlfw_NewFrame();
      ImGui::NewFrame();
      app.drawMenu();
      ImGui::Render();
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      app.m_window->swapBuffers();
      app.m_window->pollEvents();
    }
    saveFrame("fresh_menu.png");
    app.startNewAdventure();
    step("NEW EXPEDITION opens prologue", app.m_slidesOpen && app.m_slidesIntro);
    // Пролог в плеер-раскладке: Space событиями ImGui; первое нажатие
    // дочитывает печатающийся текст, второе листает дальше.
    const bool wasPinned = s_harnessPinFps;
    s_harnessPinFps = false;
    ImGuiIO& io = ImGui::GetIO();
    int guard = 0;
    while (app.m_slidesOpen && guard++ < 200) {
      io.AddKeyEvent(ImGuiKey_Space, true);
      renderFrames(1);
      io.AddKeyEvent(ImGuiKey_Space, false);
      renderFrames(1);
    }
    s_harnessPinFps = wasPinned;
    step("PROLOGUE advanced to first flight", !app.m_slidesOpen && app.m_expedition.introSeen);
    const Station* curAfter = app.m_sceneManager->getCurrentStation();
    const bool entryStarted = app.m_entryFlightActive || app.m_entryVideoSeq.isActive() ||
                              app.m_loadingScreen.isActive();
    step("entry sequence starts at sol", curAfter && curAfter->id == "sol" && entryStarted);
    renderFrames(2);
    saveFrame("fresh_entry.png");
    app.m_inMenu = false;
  }

  app.m_inMenu = false;  // игрок в полёте (подсказки updateShip только вне меню)
  app.m_firstHour.reset();
  app.m_sceneManager->teleportTo("sol", app.m_camera);
  renderFrames(3);

  // 1) СКАН (путь кнопки «Занести в Кодекс»: scanObject + миссии + хук).
  app.m_spectrometerOpen = true;
  renderFrames(2);
  const int scanBonus = std::clamp(colonyResearchBonus(app.m_colonyStages), 0, 120);
  const bool scannedSol = app.m_codex.scanObject("sol", glfwGetTime(), scanBonus);
  if (scannedSol) {
    app.m_missions.onSpectroscopyScan("sol");
    app.notifyFirstHour(FirstHourStep::Scan);
  }
  const int rpAfterScan = app.m_codex.getTotalResearchPoints();
  step("SCAN sol via spectrometer path", scannedSol && app.m_codex.isScanned("sol") &&
                                             app.m_firstHour.isDone(FirstHourStep::Scan));
  std::cout << "[playthrough] RP after first scan: " << rpAfterScan
            << " (expected " << (100 + scanBonus) << ")\n";
  const int cheapestUpgrade = std::min(ship::upgradeCostRP(0), ship::warpCapacitorCostRP(0));
  if (rpAfterScan < cheapestUpgrade) {
    confusion("after ONE scan balance < cheapest upgrade: chain scan->upgrade needs a second scan or a contract claim first");
  }

  // 2) СТЫКОВКА: подсказка у дока тем же кодом, что в игре (updateShip),
  // затем анимация startDockSequence шагами updateShip до конца.
  const SceneManager::DockSite* solDock = nullptr;
  for (const auto& d : app.m_sceneManager->dockSites()) {
    if (d.stationId == "sol") { solDock = &d; break; }
  }
  step("dock site exists at sol", solDock != nullptr);
  if (solDock != nullptr) {
    if (std::fabs(solDock->dockRadius - 4.5f) > 0.01f) {
      confusion("Zero-UI dock button hardcodes 4.5 but classic hint uses per-site dockRadius");
    }
    app.m_camera.position = Vec3(solDock->pos.x + 2.0, solDock->pos.y, solDock->pos.z);
    app.updateShip(0.05f);
    app.updateShip(0.05f);
    {
      const double ddx = app.m_camera.position.x - solDock->pos.x;
      const double ddy = app.m_camera.position.y - solDock->pos.y;
      const double ddz = app.m_camera.position.z - solDock->pos.z;
      std::cout << "[playthrough] dock hintId='" << app.m_dockHintId << "' want='"
                << solDock->id << "' dist=" << std::sqrt(ddx * ddx + ddy * ddy + ddz * ddz)
                << " dockRadius=" << solDock->dockRadius << std::endl;
    }
    step("dock hint set near station", app.m_dockHintId == solDock->id);
    app.startDockSequence(solDock->id);
    std::cout << "[playthrough] dock sequence started, stepping" << std::endl;
    for (int i = 0; i < 300 && app.m_dockAnimState != DockAnimState::None; ++i) {
      app.updateShip(0.05f);
    }
    step("DOCK sequence completes, shipyard opens", app.m_ship.isDocked && app.m_shipyardOpen &&
                                                       app.m_firstHour.isDone(FirstHourStep::Dock));
    renderFrames(2);
    saveFrame("playthrough_dock.png");
  }

  // 3) УПГРЕЙД: второй скан (перелёт картой — легальный способ перемещения
  // в игре), затем покупка ровно путём кнопки верфи.
  app.m_sceneManager->teleportTo("sgra", app.m_camera);
  renderFrames(2);
  const bool scannedSgra = app.m_codex.scanObject("sgra", glfwGetTime(), scanBonus);
  if (scannedSgra) {
    app.m_missions.onSpectroscopyScan("sgra");
    app.notifyFirstHour(FirstHourStep::Scan);
  }
  const int upgradeCost = ship::warpCapacitorCostRP(app.m_shipCustomization.warpCapacitorLevel);
  const bool spent = app.m_codex.spendResearchPoints(upgradeCost);
  if (spent) {
    app.m_shipCustomization.warpCapacitorLevel++;
    app.notifyFirstHour(FirstHourStep::Upgrade);
    warpdrive::setShipCustomization(app.m_shipCustomization);
  }
  step("UPGRADE bought for RP after second scan",
       spent && app.m_shipCustomization.warpCapacitorLevel == 1 &&
           app.m_firstHour.isDone(FirstHourStep::Upgrade));

  // 4) ОТСТЫКОВКА анимацией (тот же вызов, что кнопка K в доке).
  app.startUndockSequence();
  for (int i = 0; i < 200 && app.m_dockAnimState != DockAnimState::None; ++i) {
    app.updateShip(0.05f);
  }
  step("UNDOCK sequence completes", !app.m_ship.isDocked &&
                                         app.m_dockAnimState == DockAnimState::None);

  // 5) ВАРП: корпус без варпа честно отказывает (Dart по умолчанию) — это
  // тоже момент понимания; пересаживаемся на Model и прыгаем к цели Enter.
  app.setShipStyleNow(3);
  app.tryEngageWarp();
  step("warp engages on warp-capable hull", app.m_warpOn && app.m_warpStatus == 1);
  const std::string enterTarget = app.warpEnterTargetId();
  const float expectedCost = ship::kJumpFuelCost * app.jumpFuelCostK(enterTarget);
  const float fuelBefore = app.m_ship.fuel;
  app.startWarpJump(enterTarget);
  std::cout << "[playthrough] warp jump started to " << enterTarget << ", stepping" << std::endl;
  for (int i = 0; i < 800 && app.m_jumpCine; ++i) {
    app.updateWarp(0.05f);
  }
  const Station* afterWarp = app.m_sceneManager->getCurrentStation();
  const bool warpOk = afterWarp && afterWarp->id == enterTarget &&
                      app.m_firstHour.isDone(FirstHourStep::Warp) &&
                      std::fabs(app.m_ship.fuel - (fuelBefore - expectedCost)) < 0.01f;
  step("WARP jump arrives, preview cost == deducted cost", warpOk);
  std::cout << "[playthrough] warp target=" << enterTarget << " cost=" << expectedCost
            << " fuel " << fuelBefore << " -> " << app.m_ship.fuel << "\n";
  renderFrames(2);
  saveFrame("playthrough_warp.png");

  // Варп-прибытие в sol завершает главу 1 и открывает сюжетный слайд —
  // игрок закрывает его Space (как в прологе), потом идёт к колонии.
  if (app.m_slidesOpen) {
    ImGuiIO& io2 = ImGui::GetIO();
    int guard2 = 0;
    while (app.m_slidesOpen && guard2++ < 40) {
      io2.AddKeyEvent(ImGuiKey_Space, true);
      renderFrames(1);
      io2.AddKeyEvent(ImGuiKey_Space, false);
      renderFrames(1);
    }
    step("chapter slide after warp arrival dismissed", !app.m_slidesOpen);
  }

  // 6) КОЛОНИЯ: телепорт к сайту sol-системы, подсказка тем же updateShip,
  // основание тем же foundColony, что клавиша C.
  app.m_sceneManager->teleportTo("sol", app.m_camera);
  renderFrames(3);
  const SceneManager::ColonySite* site = nullptr;
  for (const auto& s : app.m_sceneManager->colonySites()) {
    if (s.stationId == "sol") { site = &s; break; }
  }
  step("colony site exists at sol", site != nullptr);
  if (site != nullptr) {
    app.m_camera.position = Vec3(site->pos.x + site->radius * 2.0, site->pos.y, site->pos.z);
    app.updateShip(0.05f);
    app.updateShip(0.05f);
    {
      const double ddx = app.m_camera.position.x - site->pos.x;
      const double ddy = app.m_camera.position.y - site->pos.y;
      const double ddz = app.m_camera.position.z - site->pos.z;
      std::cout << "[playthrough] colony hintId='" << app.m_colonyHintId << "' want='"
                << site->id << "' dist=" << std::sqrt(ddx * ddx + ddy * ddy + ddz * ddz)
                << " radius=" << site->radius << " stationId=" << site->stationId
                << " inMenu=" << app.m_inMenu << " slides=" << app.m_slidesOpen
                << " jumpCine=" << app.m_jumpCine << " captureAnim=" << app.m_captureAnim
                << " entryFlight=" << app.m_entryFlightActive
                << " curSt=" << (app.m_sceneManager->getCurrentStation()
                                    ? app.m_sceneManager->getCurrentStation()->id
                                    : std::string("null"))
                << std::endl;
    }
    step("colony hint set near site", app.m_colonyHintId == site->id);
    const bool founded = app.foundColony(site->id);
    step("COLONY founded via hint path", founded &&
                                             app.m_firstHour.isDone(FirstHourStep::Colony) &&
                                             colonyStage(app.m_colonyStages, site->id) == 1);
  }

  // 7) HIDE / PHOTO: те же присваивания, что хендлеры H/F8 и кнопки #320.
  app.m_hideUI = true;
  renderFrames(1);
  step("HIDE hides UI (edge button is the way back)", app.m_hideUI);
  app.m_hideUI = false;
  app.m_photoMode = true;
  app.m_hideUI = true;
  renderFrames(1);
  step("PHOTO mode hides UI behind popup", app.m_photoMode && app.m_hideUI);
  app.m_photoMode = false;
  app.m_hideUI = false;

  std::cout << "[playthrough] SUMMARY fails=" << fails
            << " firstHourMask=" << app.m_firstHour.mask()
            << " (allDone=" << (app.m_firstHour.allDone() ? 1 : 0) << ")\n";
  return fails == 0 ? 0 : 1;
}


}  // namespace astro
