#include "AppGL.h"

#include "GLCompat.h"
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include "Interaction.h"
#include "Types.h"

namespace astro {

// === Orbital Shipyard & Station Docking (v3.11.0) ===
void AppGL::toggleShipyard() {
  m_shipyardOpen = !m_shipyardOpen;
}

bool AppGL::getDockPortTransform(const std::string& dockId, float time,
                                 Vec3& outPortPos, Vec3& outPortNormal,
                                 double& outTargetYaw, double& outTargetPitch) const {
  if (!m_sceneManager) return false;
  const Station* stNow = m_sceneManager->getCurrentStation();
  if (!stNow) return false;

  const SceneManager::DockSite* targetDock = nullptr;
  for (const auto& dock : m_sceneManager->dockSites()) {
    if (dock.id == dockId || (dock.stationId == stNow->id && dockId.empty())) {
      targetDock = &dock;
      break;
    }
  }
  if (!targetDock) return false;

  const Vec3 stPos = targetDock->pos;
  glm::mat4 rotM(1.0f);
  // Own procedural models are authored Z-up; the world is Y-up. Ports for the
  // fleet start from the same tip SceneManager uses, then add its animation.
  const glm::mat4 ownUpToY = glm::rotate(glm::mat4(1.0f), -1.5707963f,
                                         glm::vec3(1.0f, 0.0f, 0.0f));
  float portDistance = 0.40f;

  if (targetDock->id == "dock-dragon") {
    portDistance = 0.16f;
    rotM = glm::rotate(glm::mat4(1.0f), 0.03f * time + 0.45f, glm::vec3(0.0f, 1.0f, 0.0f)) *
           glm::rotate(glm::mat4(1.0f), -0.15f, glm::vec3(1.0f, 0.0f, 0.0f));
  } else if (targetDock->id == "dock-soyuz") {
    portDistance = 0.16f;
    rotM = glm::rotate(glm::mat4(1.0f), 0.04f * time - 0.55f, glm::vec3(0.0f, 1.0f, 0.0f)) *
           glm::rotate(glm::mat4(1.0f), 0.18f, glm::vec3(1.0f, 0.0f, 0.0f));
  } else if (targetDock->id == "dock-warp-bubble") {
    portDistance = 0.32f;
    rotM = glm::rotate(glm::mat4(1.0f), 0.08f * time, glm::vec3(0.0f, 1.0f, 0.0f));
  } else if (targetDock->id == "dock-warp-tunnel") {
    portDistance = 0.30f;
    rotM = glm::rotate(glm::mat4(1.0f), 0.05f * time, glm::vec3(0.0f, 1.0f, 0.0f));
  } else if (targetDock->id == "dock-webb") {
    portDistance = 0.28f;
    rotM = glm::rotate(glm::mat4(1.0f), 0.02f * time + 0.785f, glm::vec3(0.0f, 1.0f, 0.0f)) *
           glm::rotate(glm::mat4(1.0f), 0.25f, glm::vec3(1.0f, 0.0f, 0.0f));
  } else if (targetDock->id == "dock-probe") {
    portDistance = 0.18f;
    rotM = glm::rotate(glm::mat4(1.0f), 0.05f * time, glm::vec3(0.0f, 0.0f, 1.0f)) *
           glm::rotate(glm::mat4(1.0f), -0.30f, glm::vec3(1.0f, 0.0f, 0.0f));
  } else if (targetDock->id == "dock-voyager") {
    // Port must ride the same attitude as the relic mesh in SceneManager,
    // otherwise the approach aligns to where the probe was at teleport time.
    portDistance = 0.20f;
    rotM = ownUpToY *
           glm::rotate(glm::mat4(1.0f), 0.04f * time, glm::vec3(0.0f, 0.0f, 1.0f)) *
           glm::rotate(glm::mat4(1.0f), -0.35f, glm::vec3(1.0f, 0.0f, 0.0f));
  } else if (targetDock->id == "dock-rover") {
    portDistance = 0.15f;
    rotM = ownUpToY *
           glm::rotate(glm::mat4(1.0f), 0.05f * time, glm::vec3(0.0f, 0.0f, 1.0f));
  } else if (targetDock->id == "dock-colony") {
    portDistance = 0.22f;
    rotM = ownUpToY *
           glm::rotate(glm::mat4(1.0f), 0.10f * time, glm::vec3(0.0f, 0.0f, 1.0f)) *
           glm::rotate(glm::mat4(1.0f), 0.3f, glm::vec3(1.0f, 0.0f, 0.0f));
  } else if (targetDock->id == "dock-lander") {
    portDistance = 0.16f;
    rotM = ownUpToY *
           glm::rotate(glm::mat4(1.0f), 0.04f * time, glm::vec3(0.0f, 0.0f, 1.0f));
  } else if (targetDock->id == "dock-sail") {
    portDistance = 0.20f;
    rotM = ownUpToY *
           glm::rotate(glm::mat4(1.0f), 0.03f * time, glm::vec3(0.0f, 0.0f, 1.0f)) *
           glm::rotate(glm::mat4(1.0f), 0.5f, glm::vec3(1.0f, 0.0f, 0.0f));
  } else if (targetDock->id == "dock-jumpgate" || targetDock->id == "dock-jumpgate-sgra") {
    portDistance = 0.55f;
    rotM = glm::rotate(glm::mat4(1.0f), 0.05f * time, glm::vec3(0.0f, 0.0f, 1.0f)) *
           glm::rotate(glm::mat4(1.0f), 0.35f, glm::vec3(0.0f, 1.0f, 0.0f));
  } else if (targetDock->id == "dock-sgra" || targetDock->id == "dock-m13") {
    portDistance = 0.42f;
    rotM = glm::rotate(glm::mat4(1.0f), 0.12f * time, glm::vec3(0.0f, 1.0f, 0.0f)) *
           glm::rotate(glm::mat4(1.0f), 0.35f, glm::vec3(0.0f, 0.0f, 1.0f));
  } else {
    // Standard ISS Gateway / station
    portDistance = 0.40f;
    rotM = glm::rotate(glm::mat4(1.0f), 0.08f * time, glm::vec3(0.0f, 1.0f, 0.0f));
  }

  glm::vec3 normal = glm::vec3(rotM * glm::vec4(0.0f, 0.0f, 1.0f, 0.0f));
  glm::vec3 offset = normal * portDistance;

  outPortPos = Vec3(stPos.x + offset.x, stPos.y + offset.y, stPos.z + offset.z);
  outPortNormal = Vec3(normal.x, normal.y, normal.z);

  // Ship faces into the port: from outPortPos + normal towards stPos
  Vec3 camLookTarget(stPos.x, stPos.y, stPos.z);
  Vec3 camAtPort(outPortPos.x + outPortNormal.x * 0.22,
                 outPortPos.y + outPortNormal.y * 0.22,
                 outPortPos.z + outPortNormal.z * 0.22);
  const_cast<AppGL*>(this)->computeLookYawPitch(camAtPort, camLookTarget, outTargetYaw, outTargetPitch);

  return true;
}

void AppGL::drawDockingHud(int fbWidth, int fbHeight) {
  (void)fbWidth;
  (void)fbHeight;
  if (m_inMenu || m_hideUI || m_slidesOpen || m_finaleChoiceOpen) return;
  if (warpdrive::warpTravelActive()) return;

  const Station* curSt = m_sceneManager ? m_sceneManager->getCurrentStation() : nullptr;
  if (!curSt) return;

  std::string targetDockId = "";
  if (m_ship.isDocked) {
    targetDockId = m_ship.dockedStationId;
  } else if (m_dockAnimState != DockAnimState::None) {
    targetDockId = m_dockTargetId;
  } else if (!m_dockHintId.empty()) {
    targetDockId = m_dockHintId;
  } else {
    double closestDist = 999.0;
    for (const auto& dock : m_sceneManager->dockSites()) {
      if (dock.stationId == curSt->id) {
        const double dx = m_camera.position.x - dock.pos.x;
        const double dy = m_camera.position.y - dock.pos.y;
        const double dz = m_camera.position.z - dock.pos.z;
        const double d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (d < closestDist) {
          closestDist = d;
          targetDockId = dock.id;
        }
      }
    }
  }

  if (targetDockId.empty()) return;

  Vec3 portPos, portNorm;
  double targetYaw = 0.0, targetPitch = 0.0;
  const float curTime = static_cast<float>(glfwGetTime());
  if (!getDockPortTransform(targetDockId, curTime, portPos, portNorm, targetYaw, targetPitch)) {
    return;
  }

  const double dx = m_camera.position.x - portPos.x;
  const double dy = m_camera.position.y - portPos.y;
  const double dz = m_camera.position.z - portPos.z;
  const double distWorld = std::sqrt(dx * dx + dy * dy + dz * dz);

  if (!m_ship.isDocked && m_dockAnimState == DockAnimState::None && distWorld > 5.5) {
    return;
  }

  std::string targetName = "Orbital Port";
  for (const auto& dock : m_sceneManager->dockSites()) {
    if (dock.id == targetDockId) {
      targetName = dock.name;
      break;
    }
  }

  const docking::DockTelemetry telem = docking::computeTelemetry(
      m_camera.position, m_shipVel, m_camera.yaw, m_camera.pitch,
      portPos, portNorm, targetYaw, targetPitch);

  ImDrawList* drawList = ImGui::GetForegroundDrawList();
  if (!drawList) return;

  const ImVec2 dispSize = ImGui::GetIO().DisplaySize;
  if (dispSize.x <= 0.0f || dispSize.y <= 0.0f) return;

  const float aspect = dispSize.x / dispSize.y;
  const float fov = m_sceneManager->getSettings().fovDegrees;
  const glm::mat4 proj = glm::perspective(glm::radians(fov), aspect, 0.05f, 1e6f);
  const Camera& cam = (!m_inMenu && m_renderCamValid) ? m_renderCam : m_camera;
  const Vec3 cp = cam.position;
  const Vec3 cf = cam.forward();
  const Vec3 cu = cam.up();
  const glm::vec3 eye(static_cast<float>(cp.x), static_cast<float>(cp.y), static_cast<float>(cp.z));
  const glm::vec3 fwd(static_cast<float>(cf.x), static_cast<float>(cf.y), static_cast<float>(cf.z));
  const glm::vec3 up(static_cast<float>(cu.x), static_cast<float>(cu.y), static_cast<float>(cu.z));
  const glm::mat4 mvp = proj * glm::lookAt(eye, eye + fwd, up);

  // Screen projections
  const glm::vec4 clipPort = mvp * glm::vec4(static_cast<float>(portPos.x),
                                             static_cast<float>(portPos.y),
                                             static_cast<float>(portPos.z), 1.0f);
  const glm::vec3 aimPos(static_cast<float>(portPos.x + portNorm.x * 1.2),
                         static_cast<float>(portPos.y + portNorm.y * 1.2),
                         static_cast<float>(portPos.z + portNorm.z * 1.2));
  const glm::vec4 clipAim = mvp * glm::vec4(aimPos, 1.0f);

  const bool portInFront = (clipPort.w > 0.05f);
  const bool aimInFront = (clipAim.w > 0.05f);

  float portSx = dispSize.x * 0.5f;
  float portSy = dispSize.y * 0.5f;
  if (portInFront) {
    portSx = (clipPort.x / clipPort.w * 0.5f + 0.5f) * dispSize.x;
    portSy = ((1.0f - clipPort.y / clipPort.w) * 0.5f) * dispSize.y;
  }

  float aimSx = portSx;
  float aimSy = portSy;
  if (aimInFront) {
    aimSx = (clipAim.x / clipAim.w * 0.5f + 0.5f) * dispSize.x;
    aimSy = ((1.0f - clipAim.y / clipAim.w) * 0.5f) * dispSize.y;
  }

  AccessiblePalette pal = getAccessiblePalette(m_colorblindMode);
  ImU32 reticleCol = IM_COL32(
      static_cast<int>(pal.primary.x * 255.0f),
      static_cast<int>(pal.primary.y * 255.0f),
      static_cast<int>(pal.primary.z * 255.0f), 220);
  ImU32 badgeCol = IM_COL32(
      static_cast<int>(pal.primary.x * 255.0f),
      static_cast<int>(pal.primary.y * 255.0f),
      static_cast<int>(pal.primary.z * 255.0f), 255);
  const char* statusText = "[ ALIGNING CORRIDOR ]";

  if (m_ship.isDocked) {
    reticleCol = IM_COL32(
        static_cast<int>(pal.success.x * 255.0f),
        static_cast<int>(pal.success.y * 255.0f),
        static_cast<int>(pal.success.z * 255.0f), 240);
    badgeCol = IM_COL32(
        static_cast<int>(pal.success.x * 255.0f),
        static_cast<int>(pal.success.y * 255.0f),
        static_cast<int>(pal.success.z * 255.0f), 255);
    statusText = "[ HARD CAPTURE LATCHED ]";
  } else if (telem.axisAligned) {
    reticleCol = IM_COL32(
        static_cast<int>(pal.success.x * 255.0f),
        static_cast<int>(pal.success.y * 255.0f),
        static_cast<int>(pal.success.z * 255.0f), 240);
    badgeCol = IM_COL32(
        static_cast<int>(pal.success.x * 255.0f),
        static_cast<int>(pal.success.y * 255.0f),
        static_cast<int>(pal.success.z * 255.0f), 255);
    statusText = telem.captureReady ? "[ CAPTURE READY · LATCH ENGAGED ]" : "[ AXIS ALIGNED · LATCH READY ]";
  } else if (!telem.inCorridor) {
    reticleCol = IM_COL32(
        static_cast<int>(pal.warning.x * 255.0f),
        static_cast<int>(pal.warning.y * 255.0f),
        static_cast<int>(pal.warning.z * 255.0f), 220);
    badgeCol = IM_COL32(
        static_cast<int>(pal.warning.x * 255.0f),
        static_cast<int>(pal.warning.y * 255.0f),
        static_cast<int>(pal.warning.z * 255.0f), 255);
    statusText = "[ OUTSIDE CORRIDOR ]";
  }

  const float bracketThick = m_highContrastReticle ? 3.5f : 2.0f;
  const float crossThick = m_highContrastReticle ? 2.5f : 1.5f;

  if (portInFront) {
    const float bracketDist = std::clamp(static_cast<float>(75.0 / (distWorld + 0.2)), 22.0f, 120.0f);
    const float arm = bracketDist * 0.35f;

    // Corner brackets [ + ]
    drawList->AddLine(ImVec2(portSx - bracketDist, portSy - bracketDist),
                      ImVec2(portSx - bracketDist + arm, portSy - bracketDist), reticleCol, bracketThick);
    drawList->AddLine(ImVec2(portSx - bracketDist, portSy - bracketDist),
                      ImVec2(portSx - bracketDist, portSy - bracketDist + arm), reticleCol, bracketThick);

    drawList->AddLine(ImVec2(portSx + bracketDist, portSy - bracketDist),
                      ImVec2(portSx + bracketDist - arm, portSy - bracketDist), reticleCol, bracketThick);
    drawList->AddLine(ImVec2(portSx + bracketDist, portSy - bracketDist),
                      ImVec2(portSx + bracketDist, portSy - bracketDist + arm), reticleCol, bracketThick);

    drawList->AddLine(ImVec2(portSx - bracketDist, portSy + bracketDist),
                      ImVec2(portSx - bracketDist + arm, portSy + bracketDist), reticleCol, bracketThick);
    drawList->AddLine(ImVec2(portSx - bracketDist, portSy + bracketDist),
                      ImVec2(portSx - bracketDist, portSy + bracketDist - arm), reticleCol, bracketThick);

    drawList->AddLine(ImVec2(portSx + bracketDist, portSy + bracketDist),
                      ImVec2(portSx + bracketDist - arm, portSy + bracketDist), reticleCol, bracketThick);
    drawList->AddLine(ImVec2(portSx + bracketDist, portSy + bracketDist),
                      ImVec2(portSx + bracketDist, portSy + bracketDist - arm), reticleCol, bracketThick);

    // Crosshair
    const float crossArm = 18.0f;
    const float crossGap = 5.0f;
    drawList->AddLine(ImVec2(portSx - crossArm, portSy), ImVec2(portSx - crossGap, portSy), reticleCol, crossThick);
    drawList->AddLine(ImVec2(portSx + crossGap, portSy), ImVec2(portSx + crossArm, portSy), reticleCol, crossThick);
    drawList->AddLine(ImVec2(portSx, portSy - crossArm), ImVec2(portSx, portSy - crossGap), reticleCol, crossThick);
    drawList->AddLine(ImVec2(portSx, portSy + crossGap), ImVec2(portSx, portSy + crossArm), reticleCol, crossThick);

    // COAS Alignment Diamond
    if (aimInFront) {
      const float dSize = 9.0f;
      const ImVec2 diamondPts[5] = {
        ImVec2(aimSx, aimSy - dSize),
        ImVec2(aimSx + dSize, aimSy),
        ImVec2(aimSx, aimSy + dSize),
        ImVec2(aimSx - dSize, aimSy),
        ImVec2(aimSx, aimSy - dSize)
      };
      drawList->AddPolyline(diamondPts, 5, reticleCol, ImDrawFlags_None, 1.8f);

      const float dErr = std::sqrt((aimSx - portSx) * (aimSx - portSx) + (aimSy - portSy) * (aimSy - portSy));
      if (dErr > 4.0f) {
        drawList->AddLine(ImVec2(portSx, portSy), ImVec2(aimSx, aimSy),
                          IM_COL32(56, 189, 248, 120), 1.0f);
      }
    }
  }

  // Monospace Glass HUD Telemetry Card
  const float panelW = 280.0f;
  const float panelH = 158.0f;
  float panelX = dispSize.x - panelW - 20.0f;
  float panelY = dispSize.y - panelH - 120.0f;

  const ImVec2 pMin(panelX, panelY);
  const ImVec2 pMax(panelX + panelW, panelY + panelH);

  drawList->AddRectFilled(pMin, pMax, IM_COL32(8, 15, 26, 215), 6.0f);
  drawList->AddRect(pMin, pMax, reticleCol, 6.0f, 0, 1.2f);
  drawList->AddRectFilled(pMin, ImVec2(pMax.x, pMin.y + 24.0f), IM_COL32(14, 28, 48, 230), 6.0f, ImDrawFlags_RoundCornersTop);
  drawList->AddText(ImVec2(pMin.x + 10.0f, pMin.y + 5.0f), reticleCol, "SPACEX / COAS DOCKING HUD");

  char lineBuf[96];
  float curY = pMin.y + 30.0f;

  std::snprintf(lineBuf, sizeof(lineBuf), "TARGET: %.24s", targetName.c_str());
  drawList->AddText(ImVec2(pMin.x + 12.0f, curY), IM_COL32(220, 235, 250, 240), lineBuf);
  curY += 18.0f;

  std::snprintf(lineBuf, sizeof(lineBuf), "RANGE : %05.1f m", telem.rangeMeters);
  drawList->AddText(ImVec2(pMin.x + 12.0f, curY), IM_COL32(240, 245, 255, 250), lineBuf);
  curY += 18.0f;

  std::snprintf(lineBuf, sizeof(lineBuf), "RATE  : %+05.2f m/s", telem.closingRateMps);
  const ImU32 rateCol = (telem.closingRateMps < -0.8f) ? IM_COL32(251, 146, 60, 240) : IM_COL32(200, 230, 255, 240);
  drawList->AddText(ImVec2(pMin.x + 12.0f, curY), rateCol, lineBuf);
  curY += 18.0f;

  std::snprintf(lineBuf, sizeof(lineBuf), "YAW   : %+04.1f deg  PITCH: %+04.1f deg", telem.yawErrorDeg, telem.pitchErrorDeg);
  drawList->AddText(ImVec2(pMin.x + 12.0f, curY), IM_COL32(180, 215, 245, 230), lineBuf);
  curY += 18.0f;

  std::snprintf(lineBuf, sizeof(lineBuf), "LAT DEV: %04.2f m", telem.lateralErrorMeters);
  drawList->AddText(ImVec2(pMin.x + 12.0f, curY), IM_COL32(180, 215, 245, 230), lineBuf);
  curY += 22.0f;

  drawList->AddText(ImVec2(pMin.x + 12.0f, curY), badgeCol, statusText);
}

void AppGL::startDockSequence(const std::string& dockId) {
  if (m_dockAnimState != DockAnimState::None || m_ship.isDocked) return;
  // Карты закрываем: иначе оrrery/экспедиция остаются поверх верфи (наслоение панелей).
  m_orreryMapOpen = false;
  m_expeditionMapOpen = false;
  m_dockTargetId = dockId;
  m_dockStartPos = m_camera.position;
  m_dockStartYaw = m_camera.yaw;
  m_dockStartPitch = m_camera.pitch;
  m_dockApproachDuration = 1.8f;
  m_dockAnimTimer = m_dockApproachDuration;
  m_dockAnimState = DockAnimState::DockPhase1_Approach;
  m_dockInitialFuel = m_ship.fuel;
  m_dockInitialShield = m_ship.shield;
  m_dockInitialHull = m_ship.hull;
  m_shipVel = Vec3();
  m_ship.gravVel = Vec3();
  m_rcsTimer = 0.25f;
  m_rcsMask = 1 | 2;
  m_lastDockRcsPulse = 0.0f;

  m_dockTargetPos = m_camera.position;
  if (m_sceneManager) {
    const Station* stNow = m_sceneManager->getCurrentStation();
    if (stNow) {
      for (const auto& dock : m_sceneManager->dockSites()) {
        if (dock.id == dockId || (dock.stationId == stNow->id && dockId.empty())) {
          m_dockTargetId = dock.id;
          m_dockTargetPos = dock.pos;
          break;
        }
      }
    }
  }

  m_shipNotice = uiRu("Стыковочный автопилот: захват коридора и выравнивание осей...",
                      "Docking autopilot: corridor alignment & attitude lock...");
  m_shipNoticeT = 2.0f;
  m_audio.playClick();
}

void AppGL::startUndockSequence() {
  if (m_dockAnimState != DockAnimState::None || !m_ship.isDocked) return;
  m_shipyardOpen = false;
  m_ship.isDocked = false;
  m_dockChimePlayed = false;
  m_dockAnimState = DockAnimState::Undock_Release;
  m_dockAnimTimer = 1.4f;
  m_rcsTimer = 0.8f;
  m_rcsMask = 16;

  Vec3 portPos, portNorm;
  double portYaw = 0.0, portPitch = 0.0;
  if (getDockPortTransform(m_ship.dockedStationId, static_cast<float>(glfwGetTime()), portPos, portNorm, portYaw, portPitch)) {
    // Separation push along the outward normal of the port:
    m_shipVel = Vec3(portNorm.x * 0.9, portNorm.y * 0.9, portNorm.z * 0.9);
  } else {
    const Vec3 fwd = m_camera.forward();
    m_shipVel = Vec3(-fwd.x * 0.9, -fwd.y * 0.9, -fwd.z * 0.9);
  }
  m_ship.dockedStationId.clear();
  m_shipNotice = uiRu("Отшвартовка: замки шлюза открыты, импульс отхода...",
                      "Undocking sequence: clamps released, separation impulse...");
  m_shipNoticeT = 2.0f;
  m_audio.playClick();
  m_audio.playEgorkaVoice(AudioEngine::EgorkaVoiceCue::UndockOk);
}

void AppGL::dockToHistoricShip(const std::string& dockId) {
  if (m_dockAnimState != DockAnimState::None) return;
  if (m_ship.isDocked) startUndockSequence();

  // If currently at another station, warp to Sol:
  const Station* curSt = m_sceneManager ? m_sceneManager->getCurrentStation() : nullptr;
  if (!curSt || curSt->id != "sol") {
    m_sceneManager->teleportTo("sol", m_camera);
    m_flying = false;
    m_shipVel = Vec3();
  }

  if (m_sceneManager) {
    m_sceneManager->updateDockSites();
  }

  Vec3 targetPos(0.0, 0.0, 10.0);
  std::string targetName;
  bool found = false;

  if (m_sceneManager) {
    for (const auto& dock : m_sceneManager->dockSites()) {
      if (dock.id == dockId) {
        targetPos = dock.pos;
        targetName = dock.name;
        found = true;
        break;
      }
    }
  }

  if (!found && m_sceneManager) {
    for (const auto& dock : m_sceneManager->dockSites()) {
      if (dock.stationId == "sol") {
        targetPos = dock.pos;
        targetName = dock.name;
        found = true;
        break;
      }
    }
  }

  // Position camera facing the spacecraft at the entrance of docking corridor:
  Vec3 portPos, portNorm;
  double targetYaw = 0.0, targetPitch = 0.0;
  if (getDockPortTransform(dockId, static_cast<float>(glfwGetTime()), portPos, portNorm, targetYaw, targetPitch)) {
    m_camera.position = Vec3(portPos.x + portNorm.x * 2.2,
                             portPos.y + portNorm.y * 2.2,
                             portPos.z + portNorm.z * 2.2);
  } else {
    m_camera.position = Vec3(targetPos.x + 0.65, targetPos.y + 0.35, targetPos.z + 1.25);
  }
  computeLookYawPitch(m_camera.position, targetPos, m_camera.yaw, m_camera.pitch);

  m_dockHint = targetName;
  m_dockHintId = dockId;
  m_shipVel = Vec3();
  m_ship.gravVel = Vec3();

  startDockSequence(dockId);
}

void AppGL::setShipStyleAnimated(int style) {
  style = std::min(std::max(style, 0), 3);
  if (style == m_shipStyle && m_shipSwitchTimer <= 0.0f) return;
  m_pendingShipStyle = style;
  m_shipSwitchTimer = 1.0f;
  m_audio.playClick();
}

void AppGL::triggerWarpInHalo(float duration) {
  if (s_harnessPinFps) return;
  m_teleportHaloTimer = duration;
  m_inputCooldown = duration;
  m_warpFlash = 1.0f;
  warpdrive::setState(m_warpK, m_warpFlash);
}

void AppGL::dockAtStation(const std::string& dockId) {
  m_ship.isDocked = true;
  m_ship.dockedStationId = dockId;
  m_ship.fuel = 100.0f;
  m_ship.shield = m_shieldMax;
  m_ship.hull = 100.0f;
  m_shipVel = Vec3();
  m_ship.gravVel = Vec3();
  m_orreryMapOpen = false;
  m_expeditionMapOpen = false;
  m_shipyardOpen = true;
  m_audio.playEgorkaVoice(AudioEngine::EgorkaVoiceCue::DockOk);

  Toast dt;
  dt.title = uiRu("Стыковка выполнена", "Docking successful");
  dt.desc = (m_dockHint.empty() ? std::string(uiRu("Орбитальная верфь", "Orbital Shipyard")) : m_dockHint) +
            uiRu(" — корабль заправлен и обслужен.", " — vessel serviced and refueled.");
  dt.time = static_cast<float>(glfwGetTime());
  m_toasts.push_back(dt);

  m_shipNotice = std::string(uiRu("Состыковано: ", "Docked: ")) + (m_dockHint.empty() ? dockId : m_dockHint);
  m_shipNoticeT = 4.0f;
  // v4.1: the fleet interlude completes on docking with Dragon or Soyuz.
  // If that opens the chapter slide, close the shipyard so the overlay is
  // not hidden behind it.
  const int expBefore = m_expedition.chapterIndex;
  advanceExpedition(dockId);
  if (m_expedition.chapterIndex > expBefore) m_shipyardOpen = false;
  m_missions.onStationDocked(dockId);
  notifyFirstHour(astro::FirstHourStep::Dock);
  if (m_missions.getAvailableContracts().empty()) {
    m_missions.generateBoard(dockId, 4, 0, colonyUnlocksEliteContracts(m_colonyStages) ? 1 : 0);
  }
  saveProfileNow(false);
}

void AppGL::undockFromStation() {
  m_ship.isDocked = false;
  m_ship.dockedStationId.clear();
  m_shipyardOpen = false;
  const Vec3 fwd = m_camera.forward();
  m_camera.position = Vec3(m_camera.position.x + fwd.x * 0.8,
                           m_camera.position.y + fwd.y * 0.8,
                           m_camera.position.z + fwd.z * 0.8);
  Toast ut;
  ut.title = uiRu("Отстыковка завершена", "Undocking complete");
  ut.desc = uiRu("Шлюзы закрыты. Системы корабля в норме.", "Clamps released. Ship systems nominal.");
  ut.time = static_cast<float>(glfwGetTime());
  m_toasts.push_back(ut);

  m_shipNotice = uiRu("Свободный полёт. Двигатели готовы.", "Free flight. Engines ready.");
  m_shipNoticeT = 3.0f;
  saveProfileNow(false);
}

void AppGL::drawShipyard() {
  if (!m_shipyardOpen) return;
  ImGuiIO& io = ImGui::GetIO();
  ImGui::SetNextWindowSize(ImVec2(540.0f, 480.0f), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f - 270.0f, io.DisplaySize.y * 0.5f - 240.0f), ImGuiCond_FirstUseEver);

  std::string title = uiRu("Орбитальная Верфь и Док Кораблей", "Orbital Shipyard & Vessel Bay");
  if (m_ship.isDocked) {
    title += " [";
    title += uiRu("Состыковано", "Docked");
    title += "]";
  }

  bool open = m_shipyardOpen;
  if (ImGui::Begin(title.c_str(), &open, ImGuiWindowFlags_NoCollapse)) {
    // BulletText/текст в окнах 540px уезжал за край — единый wrap на всё окно.
    ImGui::PushTextWrapPos(512.0f);
    ImGui::TextColored(ImVec4(0.40f, 0.85f, 1.0f, 1.0f), "%s: %d RP",
                       uiRu("Доступно RP", "Available RP"),
                       m_codex.getTotalResearchPoints());
    ImGui::Separator();
    if (ImGui::Button(uiRu("Развитие колоний", "Colony development"), ImVec2(-1, 30))) m_coloniesOpen = true;
    if (ImGui::BeginTabBar("##shipyardTabs")) {
      
      // === TAB 1: HANGAR / SWITCH SHIP ===
      if (ImGui::BeginTabItem(uiRu("Ангар / Смена корабля", "Hangar / Switch Ship"))) {
        ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "%s",
                           uiRu("Выберите активный корпус флота:", "Select active fleet vessel:"));
        ImGui::Separator();
        
        const char* styles[] = {
          "0: Dart (Перехватчик / Interceptor)",
          "1: Ring Ship IXS (Алькубьерре / Warp Explorer)",
          "2: Shuttle (Тяжёлый челнок / Sublight Heavy)",
          "3: Warp Cruiser (Флагман / Triple-Ring Cruiser)"
        };

        for (int i = 0; i < 4; ++i) {
          bool selected = (m_shipStyle == i || (m_shipSwitchTimer > 0.0f && m_pendingShipStyle == i));
          if (ImGui::Selectable(styles[i], selected)) {
            setShipStyleAnimated(i);
            saveProfileNow(false);
          }
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.9f, 0.75f, 0.2f, 1.0f), "%s", uiRu("Характеристики корпуса:", "Vessel Specifications:"));
        if (m_shipStyle == 0) {
          ImGui::BulletText("%s", uiRu("Класс: Скоростной перехватчик / Разведчик", "Class: High-speed Interceptor / Scout"));
          ImGui::BulletText("%s: %s", uiRu("Варп-двигатель", "Warp Drive"), uiRu("Отсутствует (досветовый перехватчик)", "None (Sublight Interceptor)"));
          ImGui::BulletText("%s", uiRu("Преимущество: Высокая маневренность и ограниченный досветовой форсаж", "Advantage: Superior agility & capped sublight boost"));
        } else if (m_shipStyle == 1) {
          ImGui::BulletText("%s", uiRu("Класс: Исследователь дальнего космоса IXS Enterprise", "Class: Deep Space Explorer IXS Enterprise"));
          ImGui::BulletText("%s: %s", uiRu("Варп-двигатель", "Warp Drive"), uiRu("Тороидальные катушки Алькубьерре", "Alcubierre Toroidal Coils"));
          ImGui::BulletText("%s", uiRu("Преимущество: Стабильный кинематографический варп-кокон", "Advantage: Stable cinematic warp sheath"));
        } else if (m_shipStyle == 2) {
          ImGui::BulletText("%s", uiRu("Класс: Тяжёлый планетарный челнок / Эксплорер", "Class: Heavy Planetary Shuttle / Explorer"));
          ImGui::BulletText("%s: %s", uiRu("Варп-двигатель", "Warp Drive"), uiRu("Отсутствует (Досветовой транспорт)", "None (Sublight Local Transport)"));
          ImGui::BulletText("%s", uiRu("Преимущество: Усиленный композитный корпус и большой бак", "Advantage: Heavy composite hull & enhanced cargo capacity"));
        } else {
          ImGui::BulletText("%s", uiRu("Класс: Варп-крейсер Алькубьерре (Модель OBJ)", "Class: Alcubierre Warp Cruiser (OBJ Model)"));
          ImGui::BulletText("%s: %s", uiRu("Варп-двигатель", "Warp Drive"), uiRu("Трёхконтурный генератор пространственного искажения", "Triple-Ring Spacetime Distortion Generator"));
          ImGui::BulletText("%s", uiRu("Преимущество: PBR-композитная броня, квантовое ядро", "Advantage: Full PBR composite armor, quantum core"));
        }

        ImGui::EndTabItem();
      }

      // === TAB 2: LIVERY & PAINT SHOP ===
      if (ImGui::BeginTabItem(uiRu("Покраска & Ливрея", "Livery & Paint Shop"))) {
        ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "%s",
                           uiRu("Цветовые схемы и шейдерные настройки:", "Color Schemes & Shading Adjustments:"));
        
        bool changed = false;
        changed |= ImGui::ColorEdit3(uiRu("Основной цвет корпуса", "Hull Primary Tint"), m_shipCustomization.primaryColor);
        changed |= ImGui::ColorEdit3(uiRu("Акцентная ливрея / Полосы", "Accent Livery / Stripes"), m_shipCustomization.accentColor);
        changed |= ImGui::ColorEdit3(uiRu("Свечение плазмы / Сопла", "Plasma Core & Nozzle Glow"), m_shipCustomization.emissiveColor);

        ImGui::Spacing();
        ImGui::Text("%s:", uiRu("Готовые стили оформления", "Preset Livery Themes"));
        if (ImGui::Button(uiRu("Квантовый Циан", "Quantum Cyan"))) {
          m_shipCustomization.primaryColor[0] = 0.95f; m_shipCustomization.primaryColor[1] = 0.98f; m_shipCustomization.primaryColor[2] = 1.0f;
          m_shipCustomization.accentColor[0] = 0.0f; m_shipCustomization.accentColor[1] = 0.9f; m_shipCustomization.accentColor[2] = 1.0f;
          m_shipCustomization.emissiveColor[0] = 0.1f; m_shipCustomization.emissiveColor[1] = 0.8f; m_shipCustomization.emissiveColor[2] = 1.0f;
          changed = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(uiRu("Плазменный Фиолет", "Plasma Violet"))) {
          m_shipCustomization.primaryColor[0] = 0.85f; m_shipCustomization.primaryColor[1] = 0.88f; m_shipCustomization.primaryColor[2] = 0.95f;
          m_shipCustomization.accentColor[0] = 1.0f; m_shipCustomization.accentColor[1] = 0.75f; m_shipCustomization.accentColor[2] = 0.2f;
          m_shipCustomization.emissiveColor[0] = 0.62f; m_shipCustomization.emissiveColor[1] = 0.15f; m_shipCustomization.emissiveColor[2] = 1.0f;
          changed = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(uiRu("Тёмный Стелс", "Void Stealth"))) {
          m_shipCustomization.primaryColor[0] = 0.25f; m_shipCustomization.primaryColor[1] = 0.26f; m_shipCustomization.primaryColor[2] = 0.28f;
          m_shipCustomization.accentColor[0] = 1.0f; m_shipCustomization.accentColor[1] = 0.2f; m_shipCustomization.accentColor[2] = 0.1f;
          m_shipCustomization.emissiveColor[0] = 1.0f; m_shipCustomization.emissiveColor[1] = 0.35f; m_shipCustomization.emissiveColor[2] = 0.05f;
          changed = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(uiRu("Сброс", "Reset Defaults"))) {
          for (int c = 0; c < 3; ++c) {
            m_shipCustomization.primaryColor[c] = 1.0f;
            m_shipCustomization.accentColor[c] = 1.0f;
            m_shipCustomization.emissiveColor[c] = 1.0f;
          }
          m_shipCustomization.ringSpinSpeed = 1.0f;
          m_shipCustomization.warpGlowIntensity = 1.0f;
          changed = true;
        }

        ImGui::Spacing();
        ImGui::Separator();
        changed |= ImGui::SliderFloat(uiRu("Скорость вращения колец", "Warp Ring Spin Rate"), &m_shipCustomization.ringSpinSpeed, 0.0f, 3.0f, "%.2fx");
        changed |= ImGui::SliderFloat(uiRu("Интенсивность ауры варпа", "Warp Field Glow Gain"), &m_shipCustomization.warpGlowIntensity, 0.2f, 3.0f, "%.2fx");

        // Сейв — не каждый кадр драга: флаг грязности + запись по отпусканию.
        static bool liveryDirty = false;
        if (changed) {
          warpdrive::setShipCustomization(m_shipCustomization);
          liveryDirty = true;
        }
        if (liveryDirty && !ImGui::IsAnyItemActive()) {
          saveProfileNow(false);
          liveryDirty = false;
        }

        ImGui::EndTabItem();
      }

      // === TAB 3: ENGINEERING / UPGRADES ===
      if (ImGui::BeginTabItem(uiRu("Инженерия & Апгрейды", "Engineering & Upgrades"))) {
        ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "%s",
                           uiRu("Модификации бортовых систем корабля:", "Ship Systems & Subsystem Tuning:"));
        
        bool upgraded = false;
        // 1. Boost Injector
        ImGui::Spacing();
        ImGui::Text("%s [Ур. %d / 3]:", uiRu("Форсажные плазменные инжекторы", "Sublight Boost Injectors"), m_shipCustomization.engineUpgrade);
        ImGui::ProgressBar(m_shipCustomization.engineUpgrade / 3.0f, ImVec2(220.0f, 14.0f));
        ImGui::SameLine();
        if (m_shipCustomization.engineUpgrade < 3) {
          if (ImGui::Button(uiRu("Улучшить##eng", "Upgrade##eng"))) {
            m_shipCustomization.engineUpgrade++;
            upgraded = true;
          }
        } else {
          ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.4f, 1.0f), "%s", uiRu("МАКСИМУМ", "MAX"));
        }
        ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.8f, 1.0f), "  -> %s +%.0f%%",
                           uiRu("Бонус скорости форсажа:", "Boost speed bonus:"),
                           (ship::upgradeBoostSpeedMult(m_shipCustomization.engineUpgrade) - 1.0f) * 100.0f);

        // 2. Shield Hardening
        ImGui::Spacing();
        ImGui::Text("%s [Ур. %d / 3]:", uiRu("Усиленные генераторы защитного поля", "Reinforced Shield Capacitors"), m_shipCustomization.shieldUpgrade);
        ImGui::ProgressBar(m_shipCustomization.shieldUpgrade / 3.0f, ImVec2(220.0f, 14.0f));
        ImGui::SameLine();
        if (m_shipCustomization.shieldUpgrade < 3) {
          if (ImGui::Button(uiRu("Улучшить##shd", "Upgrade##shd"))) {
            m_shipCustomization.shieldUpgrade++;
            upgraded = true;
          }
        } else {
          ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.4f, 1.0f), "%s", uiRu("МАКСИМУМ", "MAX"));
        }
        ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.8f, 1.0f), "  -> %s +%.0f%%",
                           uiRu("Поглощение радиации пульсаров:", "Radiation absorption bonus:"),
                           (1.0f - ship::upgradeShieldDamageFactor(m_shipCustomization.shieldUpgrade)) * 100.0f);

        // 3. Warp Coil Harmonic Tuning
        ImGui::Spacing();
        ImGui::Text("%s [Ур. %d / 3]:", uiRu("Гармоническая калибровка варп-катушек", "Warp Coil Harmonic Tuning"), m_shipCustomization.warpUpgrade);
        ImGui::ProgressBar(m_shipCustomization.warpUpgrade / 3.0f, ImVec2(220.0f, 14.0f));
        ImGui::SameLine();
        if (m_shipCustomization.warpUpgrade < 3) {
          if (ImGui::Button(uiRu("Улучшить##wrp", "Upgrade##wrp"))) {
            m_shipCustomization.warpUpgrade++;
            upgraded = true;
          }
        } else {
          ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.4f, 1.0f), "%s", uiRu("МАКСИМУМ", "MAX"));
        }
        ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.8f, 1.0f), "  -> %s -%.0f%%",
                           uiRu("Экономия топлива при варп-прыжке:", "Warp jump fuel savings:"),
                           (1.0f - ship::upgradeJumpCostFactor(m_shipCustomization.warpUpgrade)) * 100.0f);

        // === RP Engineering Matrix (v4.7 Station Hub) ===
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "%s: %d RP",
                           uiRu("Доступно RP", "Available RP"), m_codex.getTotalResearchPoints());
        // Warp Coil Capacitors
        ImGui::Spacing();
        ImGui::Text("%s [Lv %d/3]:", "Warp Coil Capacitors", m_shipCustomization.warpCapacitorLevel);
        ImGui::SameLine();
        if (m_shipCustomization.warpCapacitorLevel < 3) {
          int cost = ship::warpCapacitorCostRP(m_shipCustomization.warpCapacitorLevel);
          char lbl[64]; std::snprintf(lbl, sizeof(lbl), "Buy %d RP##wcap", cost);
          if (ImGui::Button(lbl)) {
            if (m_codex.spendResearchPoints(cost)) { m_shipCustomization.warpCapacitorLevel++; upgraded = true; }
          }
        } else { ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.4f, 1.0f), "MAX"); }
        ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.8f, 1.0f), "  Spool x%.2f  Cost x%.2f",
                           ship::warpCapacitorSpeedMult(m_shipCustomization.warpCapacitorLevel),
                           ship::warpCapacitorCostFactor(m_shipCustomization.warpCapacitorLevel));
        // Shield Matrix
        ImGui::Spacing();
        ImGui::Text("%s [Lv %d/3]:", "Shield Matrix", m_shipCustomization.shieldMatrixLevel);
        ImGui::SameLine();
        if (m_shipCustomization.shieldMatrixLevel < 3) {
          int cost = ship::upgradeCostRP(m_shipCustomization.shieldMatrixLevel);
          char lbl[64]; std::snprintf(lbl, sizeof(lbl), "Buy %d RP##smat", cost);
          if (ImGui::Button(lbl)) {
            if (m_codex.spendResearchPoints(cost)) { m_shipCustomization.shieldMatrixLevel++; upgraded = true; }
          }
        } else { ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.4f, 1.0f), "MAX"); }
        ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.8f, 1.0f), "  Cap x%.2f  Regen x%.2f",
                           ship::shieldMatrixCapacityMult(m_shipCustomization.shieldMatrixLevel),
                           ship::shieldMatrixRegenMult(m_shipCustomization.shieldMatrixLevel));
        // Sensor Array
        ImGui::Spacing();
        ImGui::Text("%s [Lv %d/3]:", "Sensor Array", m_shipCustomization.sensorArrayLevel);
        ImGui::SameLine();
        if (m_shipCustomization.sensorArrayLevel < 3) {
          int cost = ship::upgradeCostRP(m_shipCustomization.sensorArrayLevel);
          char lbl[64]; std::snprintf(lbl, sizeof(lbl), "Buy %d RP##sens", cost);
          if (ImGui::Button(lbl)) {
            if (m_codex.spendResearchPoints(cost)) { m_shipCustomization.sensorArrayLevel++; upgraded = true; }
          }
        } else { ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.4f, 1.0f), "MAX"); }
        ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.8f, 1.0f), "  Range x%.2f",
                           ship::sensorArrayRangeMult(m_shipCustomization.sensorArrayLevel));
        // RCS Gimbal
        ImGui::Spacing();
        ImGui::Text("%s [Lv %d/3]:", "RCS Gimbal", m_shipCustomization.rcsGimbalLevel);
        ImGui::SameLine();
        if (m_shipCustomization.rcsGimbalLevel < 3) {
          int cost = ship::upgradeCostRP(m_shipCustomization.rcsGimbalLevel);
          char lbl[64]; std::snprintf(lbl, sizeof(lbl), "Buy %d RP##rcs", cost);
          if (ImGui::Button(lbl)) {
            if (m_codex.spendResearchPoints(cost)) { m_shipCustomization.rcsGimbalLevel++; upgraded = true; }
          }
        } else { ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.4f, 1.0f), "MAX"); }
        ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.8f, 1.0f), "  Maneuver x%.2f",
                           ship::rcsGimbalMult(m_shipCustomization.rcsGimbalLevel));

        // 4. Fifth Universe Relic Technologies (Pendant)
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.95f, 0.82f, 0.35f, 1.0f), "★ %s",
                           uiRu("Реликтовые технологии Пятой Вселенной (Кулон Егорки-5):",
                                "Fifth Universe Relic Technologies (Egorka-5 Pendant):"));

        // Ursa Major: Quantum Vacuum Condenser
        bool hasUma = (m_discoveredConstellations.count("uma") > 0);
        if (hasUma) {
          ImGui::BulletText("%s: %s",
                            uiRu("Квантовый вакуумный конденсатор [Большая Медведица]",
                                 "Quantum Vacuum Condenser [Ursa Major]"),
                            uiRu("АКТИВЕН (Баки 150 ед., пассивный сбор)", "ACTIVE (150 fuel, passive harvest)"));
        } else {
          ImGui::TextColored(ImVec4(0.55f, 0.60f, 0.70f, 1.0f), "• %s",
                             uiRu("Квантовый вакуумный конденсатор: [НЕ СИНХРОНИЗИРОВАН]",
                                  "Quantum Vacuum Condenser: [NOT SYNCHRONIZED]"));
          ImGui::SameLine();
          if (ImGui::SmallButton(uiRu("Калибровать##uma", "Calibrate##uma"))) {
            m_alignConstellationId = "uma";
            m_constellationAlignOpen = true;
          }
        }

        // Orion: Asymmetric Casimir Resonator
        bool hasOri = (m_discoveredConstellations.count("ori") > 0);
        if (hasOri) {
          ImGui::BulletText("%s: %s",
                            uiRu("Асимметричный резонатор Казимира [Орион]",
                                 "Asymmetric Casimir Resonator [Orion]"),
                            uiRu("АКТИВЕН (Варп 9.9, -50% расход на прыжки)", "ACTIVE (Warp 9.9, -50% jump cost)"));
        } else {
          ImGui::TextColored(ImVec4(0.55f, 0.60f, 0.70f, 1.0f), "• %s",
                             uiRu("Асимметричный резонатор Казимира: [НЕ СИНХРОНИЗИРОВАН]",
                                  "Asymmetric Casimir Resonator: [NOT SYNCHRONIZED]"));
          ImGui::SameLine();
          if (ImGui::SmallButton(uiRu("Калибровать##ori", "Calibrate##ori"))) {
            m_alignConstellationId = "ori";
            m_constellationAlignOpen = true;
          }
        }

        if (upgraded) {
          warpdrive::setShipCustomization(m_shipCustomization);
          m_firstHour.notify(astro::FirstHourStep::Upgrade);  // сейв ниже уже пишет профиль
          saveProfileNow(false);
        }

        ImGui::EndTabItem();
      }

      // === TAB 4: SERVICES ===
      if (ImGui::BeginTabItem(uiRu("Службы верфи", "Station Services"))) {
        ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "%s",
                           uiRu("Статус систем корабля:", "Ship Diagnostic Status:"));
        ImGui::BulletText("%s: %.0f / 100", uiRu("Топливо", "Fuel"), m_ship.fuel);
        ImGui::BulletText("%s: %.0f / %.0f", uiRu("Щиты", "Shields"), m_ship.shield, m_shieldMax);
        ImGui::BulletText("%s: %.0f / 100", uiRu("Корпус", "Hull"), m_ship.hull);
        ImGui::BulletText("%s: %s", uiRu("Статус дока", "Dock Status"),
                          m_ship.isDocked ? uiRu("Состыкован", "Docked") : uiRu("Свободный дрейф", "Free Flight"));

        ImGui::Spacing();
        if (ImGui::Button(uiRu("Полная дозаправка (100%)", "Full Refuel (100%)"), ImVec2(220.0f, 28.0f))) {
          m_ship.fuel = 100.0f;
        }
        ImGui::SameLine();
        if (ImGui::Button(uiRu("Восстановление щитов (100%)", "Recharge Shields (100%)"), ImVec2(220.0f, 28.0f))) {
          m_ship.shield = m_shieldMax;
        }
        ImGui::Spacing();
        if (ImGui::Button(uiRu("Ремонт корпуса (100%)", "Restore Hull (100%)"), ImVec2(220.0f, 28.0f))) {
          m_ship.hull = 100.0f;
        }

        ImGui::Spacing();
        ImGui::Separator();
        if (m_ship.isDocked) {
          ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.65f, 0.35f, 1.0f));
          if (ImGui::Button(uiRu("ОТСТЫКОВАТЬСЯ [K]", "UNDOCK SHIP [K]"), ImVec2(320.0f, 36.0f))) {
            startUndockSequence();
          }
          ImGui::PopStyleColor();
        } else {
          ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.45f, 0.85f, 1.0f));
          if (ImGui::Button(uiRu("ПРИНУДИТЕЛЬНАЯ СТЫКОВКА [K]", "EMERGENCY DOCK [K]"), ImVec2(320.0f, 36.0f))) {
            startDockSequence(m_dockHintId.empty() ? "dock-station" : m_dockHintId);
          }
          ImGui::PopStyleColor();
        }

        ImGui::EndTabItem();
      }

      // === TAB 5: SPACEX DRAGON AVIONICS (v4.1.0) ===
      if (m_ship.dockedStationId == "dock-dragon" || m_dockHintId == "dock-dragon") {
        if (ImGui::BeginTabItem(uiRu("SpaceX Dragon", "SpaceX Dragon"))) {
          ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), "%s",
                             uiRu("Бортовой телеметрический комплекс SpaceX Crew Dragon:",
                                  "SpaceX Crew Dragon (Endeavour) Telemetry Complex:"));
          ImGui::Separator();
          ImGui::BulletText("%s: %s", uiRu("Космический корабль", "Spacecraft"), "Crew Dragon C206 (Endeavour)");
          ImGui::BulletText("%s: %s", uiRu("Полётная история", "Flight Heritage"), "Demo-2, Crew-2, Ax-1, Crew-6, Ax-3 (5 orbital flights)");
          ImGui::BulletText("%s: %s", uiRu("Двигатели SuperDraco", "SuperDraco Engines"), "8x 71 kN MMH/NTO [ARMED / READY]");
          ImGui::BulletText("%s: %s", uiRu("Тепловая защита", "Thermal Shield"), "PICA-X v3 (Phenolic-Impregnated Carbon)");
          ImGui::BulletText("%s: %.1f C (276.1 K)", uiRu("Температура экрана", "PICA-X Sensor"), 3.2f);
          ImGui::BulletText("%s: %s", uiRu("Солнечный транк", "Trunk Solar Array"), "4.8 kW (Body-mounted GaAs cells)");
          ImGui::BulletText("%s: %s", uiRu("Стыковочный узел", "Docking Collar"), "NASA Docking System (NDS / IDA-2) [LOCKED]");
          ImGui::BulletText("%s: 101.3 kPa (Nominal)", uiRu("Давление в гермокабине", "Cabin Pressure"));
          ImGui::Spacing();
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.6f, 1.0f), "%s",
                             uiRu("Статус: Все системы многоразового пилотируемого корабля в норме.",
                                  "Status: All reusable crewed spacecraft systems nominal."));
          ImGui::EndTabItem();
        }
      }

      // === TAB 6: SOYUZ-MS AVIONICS (v4.1.0) ===
      if (m_ship.dockedStationId == "dock-soyuz" || m_dockHintId == "dock-soyuz") {
        if (ImGui::BeginTabItem(uiRu("Союз-МС", "Soyuz-MS"))) {
          ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.25f, 1.0f), "%s",
                             uiRu("Бортовой комплекс управления ТПК «Союз МС-25»:",
                                  "Soyuz MS-25 Spacecraft Avionics Complex:"));
          ImGui::Separator();
          ImGui::BulletText("%s: %s", uiRu("Космический аппарат", "Spacecraft"), "Soyuz MS-25 (Roscosmos)");
          ImGui::BulletText("%s: %s", uiRu("Конструкция", "Architecture"),
                            uiRu("3 отсека: СА (спускаемый), БО (бытовой), ПАО (приборный)",
                                 "3 modules: Descent (SA), Orbital (BO), Service (PAO)"));
          ImGui::BulletText("%s: %s", uiRu("Двигательная установка", "Propulsion Unit"),
                            "СКД 2.95 kN (300 kgf) + 28x ДПО 130 N (N2O4/UDMH) [READY]");
          ImGui::BulletText("%s: %s", uiRu("Система сближения", "Rendezvous System"),
                            uiRu("«Курс-НА» (автоматический захват маяка)", "Kurs-NA (automated beacon acquisition)"));
          ImGui::BulletText("%s: %s", uiRu("Стыковочный механизм", "Docking Mechanism"),
                            uiRu("ССВП-М (штырь-конус с гидроамортизатором) [СЦЕПКА / НОРМА]",
                                 "SSVP-M Probe-and-Cone [LOCKED / NOMINAL]"));
          ImGui::BulletText("%s: %s", uiRu("Солнечные батареи", "Solar Arrays"),
                            "2 wings GaAs (10.6 m2, 1.35 kW generation)");
          ImGui::BulletText("%s: 101.3 kPa (N2/O2 mix, CO2 nominal)", uiRu("Атмосфера СА/БО", "Cabin Atmosphere"));
          ImGui::Spacing();
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.6f, 1.0f), "%s",
                             uiRu("Статус: Самый надёжный пилотируемый космический корабль в истории.",
                                  "Status: Most reliable human-rated spacecraft in history."));
          ImGui::EndTabItem();
        }
      }

      // === TAB 7: VOYAGER 1 RELIC (v5.1.0 own procedural mesh) ===
      if (m_ship.dockedStationId == "dock-voyager" || m_dockHintId == "dock-voyager") {
        if (ImGui::BeginTabItem(uiRu("Вояджер-1", "Voyager 1"))) {
          ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.25f, 1.0f), "%s",
                             uiRu("Пассивный ретранслятор реликвии «Вояджер-1»:",
                                  "Voyager 1 Relic Telemetry (passive relay):"));
          ImGui::Separator();
          ImGui::BulletText("%s: %s", uiRu("Запуск", "Launch"),
                           "1977-09-05, Titan IIIE / Centaur (NASA JPL)");
          ImGui::BulletText("%s: %s", uiRu("Масса", "Mass"), "825 kg (721.6 kg dry)");
          ImGui::BulletText("%s: 3.7 m", uiRu("Антенна", "High-gain antenna"));
          ImGui::BulletText("%s: %s", uiRu("РИТЭГ", "RTG output"),
                           uiRu("~270 Вт из 470 Вт на запуске (3x MHW-RTG)",
                                "~270 W of 470 W at launch (3x MHW-RTG)"));
          ImGui::BulletText("%s: %s", uiRu("Статус", "Regime"),
                           uiRu("Межзвёздная среда (с 2012-08-25), ~17 км/с",
                                "Interstellar space (since 2012-08-25), ~17 km/s"));
          ImGui::BulletText("%s: ~23 ч", uiRu("Задержка сигнала", "One-way light time"));
          ImGui::BulletText("%s: %s", uiRu("Пластинка", "Golden Record"),
                           uiRu("Медь с золотым покрытием, 55 языков, 115 изображений",
                                "Gold-plated copper, 55 languages, 115 images"));
          ImGui::Spacing();
          ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.35f, 1.0f), "%s",
                             uiRu("Статус: аппарат молчит — связь только через DSN.",
                                  "Status: silent hull — contact only via the Deep Space Network."));
          ImGui::EndTabItem();
        }
      }

      // === TAB 8: PERSEVERANCE ROVER ===
      if (m_ship.dockedStationId == "dock-rover" || m_dockHintId == "dock-rover") {
        if (ImGui::BeginTabItem(uiRu("Марсоход", "Mars Rover"))) {
          ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.25f, 1.0f), "%s",
                             uiRu("Бортная система «Персеверанс» (кратер Джезеро):",
                                  "Perseverance rover systems (Jezero Crater):"));
          ImGui::Separator();
          ImGui::BulletText("%s: %s", uiRu("Посадка", "Landing"),
                           "2021-02-18, skycrane (Mars 2020)");
          ImGui::BulletText("%s: 1025 kg", uiRu("Масса", "Mass"));
          ImGui::BulletText("%s: 110 Вт", uiRu("MMRTG", "MMRTG output"));
          ImGui::BulletText("%s: %s", uiRu("Ходовая", "Mobility"),
                           uiRu("rocker-bogie, 6 колёс с грунтозацепами, 158 м/сут",
                                "rocker-bogie, 6 groused wheels, 158 m/sol"));
          ImGui::BulletText("%s: %s", uiRu("Наука", "Instruments"),
                           "SuperCam / SHERLOC / PIXL / MOXIE / MEDLI");
          ImGui::BulletText("%s: %s", uiRu("Лазер SuperCam", "SuperCam laser"),
                           uiRu("1-30 импульсов на цель, 6.5 мДж, дальность 10 м",
                                "1-30 pulses per target, 6.5 mJ, 10 m standoff"));
          ImGui::BulletText("%s: 20+", uiRu("Герметичных капсул", "Sealed sample tubes"));
          ImGui::Spacing();
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.6f, 1.0f), "%s",
                             uiRu("Статус: архив образцов у дельты готов к возврату.",
                                  "Status: delta sample archive staged for Earth return."));
          ImGui::EndTabItem();
        }
      }

      // === TAB 9: O'NEILL RING COLONY ===
      if (m_ship.dockedStationId == "dock-colony" || m_dockHintId == "dock-colony") {
        if (ImGui::BeginTabItem(uiRu("Колония", "Ring Colony"))) {
          ImGui::TextColored(ImVec4(0.35f, 0.9f, 1.0f, 1.0f), "%s",
                             uiRu("Центробежный тор О’Нила — бытовой контур:",
                                  "O'Neill centrifuge torus - habitat loop:"));
          ImGui::Separator();
          ImGui::BulletText("%s: 250 м", uiRu("Радиус тора", "Torus radius"));
          ImGui::BulletText("%s: 1.9 об/мин", uiRu("Скорость вращения", "Spin rate"));
          ImGui::BulletText("%s: 1.0 g", uiRu("Перегрузка на ободе", "Rim gravity"));
          ImGui::BulletText("%s: 10 000", uiRu("Жителей", "Residents"));
          ImGui::BulletText("%s: %s", uiRu("Освещение", "Daylight"),
                           uiRu("2 гелиоствора, цикл день/ночь 24 ч",
                                "2 heliostat mirrors, 24 h day/night cycle"));
          ImGui::BulletText("%s: %s", uiRu("Агропояс", "Hydroponic belt"),
                           uiRu("33% обода, замкнутый водооборот",
                                "33% of rim, closed water loop"));
          ImGui::BulletText("%s: 6", uiRu("Спиц-ферм", "Spoke trusses"));
          ImGui::Spacing();
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.6f, 1.0f), "%s",
                             uiRu("Статус: атмосфера 101.3 кПа, орбита 1 а.е. (L4-группа).",
                                  "Status: 101.3 kPa atmosphere, 1 AU orbit (L4 group)."));
          ImGui::EndTabItem();
        }
      }

      // === TAB 10: ARTEMIS LUNAR LANDER ===
      if (m_ship.dockedStationId == "dock-lander" || m_dockHintId == "dock-lander") {
        if (ImGui::BeginTabItem(uiRu("Лендер", "Lunar Lander"))) {
          ImGui::TextColored(ImVec4(0.85f, 0.75f, 0.35f, 1.0f), "%s",
                             uiRu("Посадочно-взлётная ступень (низкая лунная орбита):",
                                  "Descent/ascent stage (low lunar orbit):"));
          ImGui::Separator();
          ImGui::BulletText("%s: %s", uiRu("Ступени", "Stack"),
                           uiRu("посадочная + жилой модуль + взлётная",
                                "descent + crew module + ascent stage"));
          ImGui::BulletText("%s: 250 kN", uiRu("Тормжная камера", "Descent thrust"));
          ImGui::BulletText("%s: %s", uiRu("Топливо", "Propellant"), "LOX / LH2");
          ImGui::BulletText("%s: 4 %s", uiRu("Опоры с", "Footpads"),
                           uiRu("пятами 60 см", "60 cm pads"));
          ImGui::BulletText("%s: 6.5 ч", uiRu("Выход на поверхность", "Surface EVA budget"));
          ImGui::BulletText("%s: 1/6 g", uiRu("Гравитация", "Surface gravity"));
          ImGui::BulletText("%s: %s", uiRu("Теплозащита", "Thermal control"),
                           uiRu("многослойная экранно-вакуумная изоляция",
                                "MLI blanket, vacuum-insulated hull"));
          ImGui::Spacing();
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.6f, 1.0f), "%s",
                             uiRu("Статус: готов к спуску, окно ускорений открыто.",
                                  "Status: ready for descent, burn window open."));
          ImGui::EndTabItem();
        }
      }

      // === TAB 11: SOLAR SAIL ===
      if (m_ship.dockedStationId == "dock-sail" || m_dockHintId == "dock-sail") {
        if (ImGui::BeginTabItem(uiRu("Солнечный парус", "Solar Sail"))) {
          ImGui::TextColored(ImVec4(0.8f, 0.9f, 1.0f, 1.0f), "%s",
                             uiRu("Парусно-импульсный аппарат (солнечная тяга):",
                                  "Photon-drive sailcraft (solar radiation pressure):"));
          ImGui::Separator();
          ImGui::BulletText("%s: 32 м2", uiRu("Площадь паруса", "Sail area"));
          ImGui::BulletText("%s: 2.5 мкм", uiRu("Толщина плёнки", "Film thickness"));
          ImGui::BulletText("%s: %s", uiRu("Покрытие", "Coating"),
                           uiRu("алюминий на каптоне, отражение 90%",
                                "aluminium on capton, 90% reflectance"));
          ImGui::BulletText("%s: 4.5 мкН/м2", uiRu("Давление у Земли", "Pressure at 1 AU"));
          ImGui::BulletText("%s: 4 %s", uiRu("Буны", "Booms"),
                           uiRu("диагональные, стеклопластик", "diagonal composite"));
          ImGui::BulletText("%s: %s", uiRu("Ориентация", "Attitude"),
                           uiRu("солнечный датчик + маховики, швы-квадранты",
                                "sun sensor + reaction wheels, quadrant seams"));
          ImGui::BulletText("%s: ~100 м/с", uiRu("Прирост скорости в год", "Delta-v per year"));
          ImGui::Spacing();
          ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.6f, 1.0f), "%s",
                             uiRu("Статус: парус натянут, тяга без расхода топлива.",
                                  "Status: sail tensioned, thrust with zero propellant."));
          ImGui::EndTabItem();
        }
      }

      // === TAB 12: JUMPGATE TRANSIT ===
      if (m_ship.dockedStationId == "dock-jumpgate" || m_dockHintId == "dock-jumpgate" ||
          m_ship.dockedStationId == "dock-jumpgate-sgra" || m_dockHintId == "dock-jumpgate-sgra") {
        if (ImGui::BeginTabItem(uiRu("Гиперврата", "Jumpgate"))) {
          ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), "%s",
                             uiRu("Орбитальные квантовые врата перехода (Jumpgate):",
                                  "Orbital Quantum Transit Hypergate:"));
          ImGui::Separator();
          ImGui::BulletText("%s: 9.20 м", uiRu("Диаметр внешнего кольца", "Outer ring diameter"));
          ImGui::BulletText("%s: 7.48 м", uiRu("Пролетная апертура", "Clear aperture"));
          ImGui::BulletText("%s: 8 %s", uiRu("Квантовые эмиттеры", "Quantum emitters"),
                            uiRu("синхронизированных плазменных генератора", "synchronized plasma generators"));
          ImGui::BulletText("%s: %s", uiRu("Транзитный статус", "Transit status"),
                            uiRu("Горизонт событий стабилизирован, червоточина активна",
                                 "Event horizon stabilized, Einstein-Rosen bridge active"));
          ImGui::Spacing();
          const auto* curSt = m_sceneManager ? m_sceneManager->getCurrentStation() : nullptr;
          const bool atSol = (curSt && curSt->id == "sol");
          const char* jumpBtnText = atSol ?
              uiRu("⚡ СОВЕРШИТЬ ГИПЕРПЕРЕХОД -> SGR A*", "⚡ ENGAGE HYPER-TRANSIT -> SGR A*") :
              uiRu("⚡ СОВЕРШИТЬ ГИПЕРПЕРЕХОД -> SOL", "⚡ ENGAGE HYPER-TRANSIT -> SOL");
          if (ImGui::Button(jumpBtnText, ImVec2(-1.0f, 32.0f))) {
            const std::string destId = atSol ? "sgra" : "sol";
            undockFromStation();
            teleportToStation(destId);
            m_audio.playBlip();
          }
          ImGui::EndTabItem();
        }
      }

      // === TAB: CONTRACTS & MISSIONS (Roadmap #5) ===
      if (ImGui::BeginTabItem(uiRu("Контракты & Миссии", "Contracts & Missions"))) {
        ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "%s",
                           uiRu("Терминал Научно-Исследовательских Контрактов",
                                "Scientific Directives & Contracts Board"));
        ImGui::TextColored(ImVec4(0.70f, 0.75f, 0.85f, 1.0f), "%s: %zu / %d",
                           uiRu("Принятые контракты", "Active Directives"),
                           m_missions.getActiveContracts().size(),
                           m_missions.getMaxActiveContracts());
        ImGui::SameLine();
        if (ImGui::Button(uiRu("Обновить пул", "Refresh Board"))) {
          std::string curId = m_ship.dockedStationId.empty() ? "sol" : m_ship.dockedStationId;
          m_missions.generateBoard(curId, 4, 0, colonyUnlocksEliteContracts(m_colonyStages) ? 1 : 0);
        }

        ImGui::Separator();
        ImGui::Spacing();

        // 1. Секция активных контрактов
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.35f, 1.0f), "%s:",
                           uiRu("Активные задания в бортовом журнале", "Active Missions in Flight Log"));
        const auto& active = m_missions.getActiveContracts();
        if (active.empty()) {
          ImGui::TextDisabled("%s", uiRu("Нет активных контрактов. Выберите задание из списка ниже.",
                                         "No active contracts. Select a directive from available list below."));
        } else {
          for (size_t mi = 0; mi < active.size(); ++mi) {
            const auto& c = active[mi];
            ImGui::PushID(static_cast<int>(mi + 100));
            ImGui::BulletText("%s", uiRu(c.titleRu.c_str(), c.titleEn.c_str()));
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.5f, 1.0f), "[+%d RP]", c.rewardRP);

            ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.8f, 1.0f), "  %s: %s",
                               uiRu("Заказчик", "Client"),
                               uiRu(c.clientRu.c_str(), c.clientEn.c_str()));

            if (c.status == MissionStatus::Completed) {
              ImGui::SameLine();
              ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.65f, 0.35f, 1.0f));
              if (ImGui::Button(uiRu("СДАТЬ И ПОЛУЧИТЬ НАГРАДУ", "CLAIM REWARD"))) {
                m_missions.claimReward(c.id, m_codex, &m_bridgeComms, &m_zettelkasten);
                saveMissionsFileNow();
                saveProfileNow(true);
              }
              ImGui::PopStyleColor();
            } else {
              float prog = (c.targetValue > 0.0f) ? (c.currentValue / c.targetValue) : 0.0f;
              prog = std::clamp(prog, 0.0f, 1.0f);
              char pBuf[32];
              snprintf(pBuf, sizeof(pBuf), "%.0f%%", prog * 100.0f);
              // #316: те же живые числа условия, что в трекере полёта.
              if (c.type == MissionType::SurfaceSampling) {
                ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.8f, 1.0f), "%s: %.0f / %.0f %s",
                                   uiRu("Глубина бура", "Drill depth"),
                                   static_cast<double>(c.currentValue),
                                   static_cast<double>(c.targetValue),
                                   uiRu("см", "cm"));
              } else if (c.type == MissionType::DeepSpaceProbe) {
                ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.8f, 1.0f), "%s: %.1f / %.0f",
                                   uiRu("Дистанция от центра", "Distance from centre"),
                                   static_cast<double>(c.currentValue),
                                   static_cast<double>(c.targetValue));
              }
              ImGui::ProgressBar(prog, ImVec2(180.0f, 14.0f), pBuf);
              ImGui::SameLine();
              if (ImGui::SmallButton(uiRu("Отказаться", "Abandon"))) {
                m_missions.abandonContract(c.id);
                saveMissionsFileNow();
              }
            }
            ImGui::PopID();
          }
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // 2. Секция доступных контрактов станции
        ImGui::TextColored(ImVec4(0.40f, 0.85f, 1.0f, 1.0f), "%s:",
                           uiRu("Доступные контракты орбитального сектора", "Available Sector Directives"));
        const auto& avail = m_missions.getAvailableContracts();
        if (avail.empty()) {
          ImGui::TextDisabled("%s", uiRu("Все доступные контракты сектора уже приняты.",
                                         "All sector contracts already claimed."));
        } else {
          for (size_t ai = 0; ai < avail.size(); ++ai) {
            const auto& ac = avail[ai];
            ImGui::PushID(static_cast<int>(ai + 200));
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.30f, 1.0f), "%s",
                               uiRu(ac.titleRu.c_str(), ac.titleEn.c_str()));
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.5f, 1.0f), "+%d RP", ac.rewardRP);

            ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.8f, 1.0f), "%s: %s",
                               uiRu("Заказчик", "Client"),
                               uiRu(ac.clientRu.c_str(), ac.clientEn.c_str()));
            ImGui::TextWrapped("%s", uiRu(ac.descRu.c_str(), ac.descEn.c_str()));

            if (m_missions.getActiveContracts().size() < static_cast<size_t>(m_missions.getMaxActiveContracts())) {
              if (ImGui::Button(uiRu("Принять контракт", "Accept Directive"))) {
                m_missions.acceptContract(ac.id);
                saveMissionsFileNow();
              }
            } else {
              ImGui::TextDisabled("%s", uiRu("Лимит контрактов (макс. 3)", "Contract limit reached (max 3)"));
            }
            ImGui::PopID();
          }
        }

        ImGui::EndTabItem();
      }

      ImGui::EndTabBar();
    }
    ImGui::PopTextWrapPos();
  }
  ImGui::End();

  m_shipyardOpen = open;
}

}  // namespace astro
