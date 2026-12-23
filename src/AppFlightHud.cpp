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
#include <imgui.h>

#include "Interaction.h"
#include "Types.h"

namespace astro {

// === Zero-UI & Contextual Flight HUD & Unified Ship Terminal === (Issue #131, #133)
// #135: единый вход в варп-круиз для X-хоткея, классической пластины и
// Zero-UI варп-кнопки. Dart/Shuttle — досветовые корпуса, варп недоступен.
void AppGL::tryEngageWarp() {
  if (m_warpOn || m_jumpCine) return;
  if (!ship::styleCanWarp(m_shipStyle)) {
    m_shipNotice = uiRu(
        "У этого корпуса нет варп-двигателя (Dart/Shuttle — досветовые).",
        "This hull has no warp drive (Dart/Shuttle are sublight).");
    m_shipNoticeT = 3.0f;
    return;
  }
  m_warpOn = true;
  m_warpStatus = 1;  // Cruise
  m_warpBaseFov = m_sceneManager->getSettings().fovDegrees;
  m_warpLastFov = m_warpBaseFov;
  m_warpFovDirty = true;
  warpRetarget(warpTargetK(m_warpFactor));
  m_warpFlash = 0.4f;  // v3.6.0: мягкая вспышка входа (комфорт для глаз)
  m_audio.playEgorkaVoice(AudioEngine::EgorkaVoiceCue::WarpOn);
}

void AppGL::toggleLandingGear() {
  if (m_inMenu || m_slidesOpen || m_jumpCine) return;
  const GearState oldState = m_landingTelem.gearState;
  updateLandingGear(m_landingTelem, 0.0f, true);
  m_ship.gearDeployed = (m_landingTelem.gearState == GearState::Deployed);
  m_ship.gearProgress = m_landingTelem.gearProgress;

  if (m_landingTelem.gearState == GearState::Deploying || m_landingTelem.gearState == GearState::Deployed) {
    if (oldState != GearState::Deploying && oldState != GearState::Deployed) {
      m_audio.playEgorkaVoice(AudioEngine::EgorkaVoiceCue::GearDown);
    }
  } else if (m_landingTelem.gearState == GearState::Retracting || m_landingTelem.gearState == GearState::Retracted) {
    if (oldState != GearState::Retracting && oldState != GearState::Retracted) {
      m_audio.playEgorkaVoice(AudioEngine::EgorkaVoiceCue::GearUp);
    }
  }
}

void AppGL::toggleAutoOrbit() {
  // #318: один вход для клавиши O и кнопок (Navigator/контекстный HUD).
  m_orbitOn = !m_orbitOn;
  if (m_orbitOn) {
    // Стартуем с текущего азимута, чтобы не было рывка.
    const double px = m_camera.position.x;
    const double pz = m_camera.position.z;
    m_orbitAngle = static_cast<float>(std::atan2(pz, px));
  }
}

bool AppGL::isAnyModalOpen() const {
  return m_discoveryCardOpen || m_createNoteModalOpen || m_cassetteDeckOpen ||
         m_constellationAlignOpen || m_surfaceReportOpen || m_spectrometerOpen ||
         m_codexOpen || m_shipyardOpen || m_coloniesOpen || m_storyOpen ||
         m_zettelkastenOpen || m_expeditionMapOpen || m_orreryMapOpen ||
         m_shipTerminalOpen;
}

bool AppGL::closeTopModal() {
  if (m_createNoteModalOpen) {
    m_createNoteModalOpen = false;
    m_audio.playWhoosh();
    return true;
  }
  if (m_discoveryCardOpen) {
    m_discoveryCardOpen = false;
    m_audio.playWhoosh();
    return true;
  }
  if (m_constellationAlignOpen) {
    m_constellationAlignOpen = false;
    m_audio.playWhoosh();
    return true;
  }
  if (m_surfaceReportOpen) {
    m_surfaceReportOpen = false;
    m_audio.playWhoosh();
    return true;
  }
  if (m_spectrometerOpen) {
    m_spectrometerOpen = false;
    m_audio.playWhoosh();
    return true;
  }
  if (m_codexOpen) {
    m_codexOpen = false;
    m_audio.playWhoosh();
    return true;
  }
  if (m_shipyardOpen) {
    m_shipyardOpen = false;
    m_audio.playWhoosh();
    return true;
  }
  if (m_coloniesOpen) {
    m_coloniesOpen = false;
    m_audio.playWhoosh();
    return true;
  }
  if (m_storyOpen) {
    m_storyOpen = false;
    m_audio.playWhoosh();
    return true;
  }
  if (m_zettelkastenOpen) {
    m_zettelkastenOpen = false;
    m_audio.playWhoosh();
    return true;
  }
  if (m_cassetteDeckOpen) {
    m_cassetteDeckOpen = false;
    m_audio.playWhoosh();
    return true;
  }
  if (m_expeditionMapOpen) {
    m_expeditionMapOpen = false;
    m_audio.playWhoosh();
    return true;
  }
  if (m_orreryMapOpen) {
    m_orreryMapOpen = false;
    m_audio.playWhoosh();
    return true;
  }
  if (m_shipTerminalOpen) {
    m_shipTerminalOpen = false;
    m_audio.playWhoosh();
    return true;
  }
  if (m_inMenu) {
    if (m_menuPage != 0) {
      menuGoBack();
    } else if (!m_menuClosing && !m_menuBooting) {
      requestCloseMenu();
    }
    return true;
  }
  return false;
}

void AppGL::updateDynamicHudAlphas(float dt) {
  if (dt <= 0.0f) return;

  // Baseline minimum alpha so core vitals (Shield, Hull, Fuel, Speed) remain cleanly visible during cruise
  const float baseVitalsAlpha = 0.45f;
  const float baseThrottleAlpha = 0.40f;

  // 1. Shield, Hull & Fuel Alpha:
  // Flares to 1.0f on damage, hazard, low shield (<99.5%), damaged hull (<99.5%), or low fuel (<25%)
  const bool takingDamage = (m_ship.shield < m_lastShieldVal - 0.01f);
  const bool lowHealth = (m_ship.shield < 99.5f || m_ship.hull < 99.5f || m_ship.fuel < 25.0f);
  const bool inHazard = (m_shieldFlashK > 0.05f);

  if (takingDamage || lowHealth || inHazard) {
    m_hudShieldAlpha = std::min(1.0f, m_hudShieldAlpha + dt * 4.0f);
  } else {
    m_hudShieldAlpha = std::max(baseVitalsAlpha, m_hudShieldAlpha - dt * 1.5f);
  }

  // === Egorka Voice Announcer Telemetry Triggers === (v5.5.0)
  const float nowSec = static_cast<float>(glfwGetTime());

  // 1. System online welcome cue (2.0s after startup)
  if (!m_sysOnlinePlayed && m_sessionT > 2.0f && !m_inMenu && !m_slidesOpen && !m_jumpCine) {
    m_sysOnlinePlayed = true;
    m_audio.playEgorkaVoice(AudioEngine::EgorkaVoiceCue::SysOnline);
  }

  // 2. Low fuel warning (< 20.0%)
  if (m_ship.fuel < 20.0f && (m_prevFuelVal >= 20.0f || (nowSec - m_lastFuelWarnT > 60.0f))) {
    m_audio.playEgorkaVoice(AudioEngine::EgorkaVoiceCue::FuelLow);
    m_lastFuelWarnT = nowSec;
  }
  m_prevFuelVal = m_ship.fuel;

  // 3. Critical shield depletion warning (< 25.0%)
  if (takingDamage && m_ship.shield < 25.0f && (m_lastShieldVal >= 25.0f || (nowSec - m_lastShieldWarnT > 30.0f))) {
    m_audio.playEgorkaVoice(AudioEngine::EgorkaVoiceCue::ShieldLow);
    m_lastShieldWarnT = nowSec;
  }

  // 4. Ground proximity terrain danger warning
  if (m_landingTelem.radarAltM > 0.0f && m_landingTelem.radarAltM < 1200.0f &&
      m_landingTelem.verticalSpeedMs < -35.0f && !m_landingTelem.isLanded) {
    if (nowSec - m_lastTerrainWarnT > 20.0f) {
      m_audio.playEgorkaVoice(AudioEngine::EgorkaVoiceCue::TerrainWarn);
      m_lastTerrainWarnT = nowSec;
    }
  }

  m_lastShieldVal = m_ship.shield;

  // 2. Throttle / Speed Alpha:
  // Flares to 1.0f on speed changes, manual thrust, conventional boost, or warp
  const bool speedChanging = (std::abs(m_camSpeed - m_lastCamSpeed) > 0.05f);
  if (speedChanging || m_moveInputActive || m_warpOn || m_ship.boostActive) {
    m_throttleDecayTimer = 2.0f;
  }
  if (m_throttleDecayTimer > 0.0f) {
    m_throttleDecayTimer -= dt;
    m_hudThrottleAlpha = std::min(1.0f, m_hudThrottleAlpha + dt * 5.0f);
  } else {
    m_hudThrottleAlpha = std::max(baseThrottleAlpha, m_hudThrottleAlpha - dt * 2.0f);
  }
  m_lastCamSpeed = m_camSpeed;

  // 3. Proximity Action Horizon: rises when near a dock or landing surface
  bool nearAction = false;
  if (m_sceneManager && !m_ship.isDocked) {
    for (const auto& dock : m_sceneManager->dockSites()) {
      double dx = m_camera.position.x - dock.pos.x;
      double dy = m_camera.position.y - dock.pos.y;
      double dz = m_camera.position.z - dock.pos.z;
      if (std::sqrt(dx * dx + dy * dy + dz * dz) < 4.5) {
        nearAction = true;
        break;
      }
    }
  }
  if (m_landingTelem.isLanded || (m_landingTelem.radarAltM > 0.0f && m_landingTelem.radarAltM < 80000.0f) || m_orbitCruiseActive) {
    nearAction = true;
  }
  if (!m_colonyHintId.empty()) {
    nearAction = true;  // мир-кандидат рядом: покажем основание колонии (#313)
  }

  if (nearAction) {
    m_hudActionAlpha = std::min(1.0f, m_hudActionAlpha + dt * 4.0f);
  } else {
    m_hudActionAlpha = std::max(0.0f, m_hudActionAlpha - dt * 2.5f);
  }
}

// #333: ambient fade for the CLASSIC HUD chrome (ship HUD, expedition
// banner, Navigator window and its status/transport bars). The compromise
// the owner asked for: in cruise the interface is gone; it comes back the
// moment the mouse moves, reaches a screen edge, or a contextual reason
// (modal open, warp, low vitals, dock hint, active contract) needs it.
// The Zero-UI contextual HUD keeps its own per-element alphas above.
// Harness captures always get alpha 1.0 so screenshot refs stay byte-stable.
float AppGL::updateHudChromeAlpha() {
  ImGuiIO& io = ImGui::GetIO();
  const double now = ImGui::GetTime();
  const float dt = std::clamp(io.DeltaTime, 0.0f, 0.05f);
  if (m_lastMousePosX < 0.0f || io.MousePos.x != m_lastMousePosX ||
      io.MousePos.y != m_lastMousePosY) {
    m_lastMousePosX = io.MousePos.x;
    m_lastMousePosY = io.MousePos.y;
    m_lastMouseMoveT = now;
  }
  if (!m_autoHideHudChrome || s_harnessPinFps) {
    m_hudChromeAlpha = 1.0f;
    return 1.0f;
  }
  const ImVec2 disp = io.DisplaySize;
  const bool nearEdge = io.MousePos.x < 28.0f || io.MousePos.y < 28.0f ||
                        io.MousePos.x > disp.x - 28.0f ||
                        io.MousePos.y > disp.y - 28.0f;
  const bool recentMouse = (now - m_lastMouseMoveT) < 3.0;
  const bool lowVitals = (m_ship.shield < 99.5f || m_ship.hull < 99.5f ||
                          m_ship.fuel < 25.0f);
  const bool forceVisible = m_inMenu || isAnyModalOpen() || m_captureKeyFor >= 0 ||
                            m_warpOn || m_jumpCine || lowVitals ||
                            !m_dockHintId.empty() ||
                            !m_missions.getActiveContracts().empty() ||
                            recentMouse || nearEdge;
  const float target = forceVisible ? 1.0f : 0.0f;
  if (m_hudChromeAlpha < target)
    m_hudChromeAlpha = std::min(target, m_hudChromeAlpha + dt * 4.0f);
  else if (m_hudChromeAlpha > target)
    m_hudChromeAlpha = std::max(target, m_hudChromeAlpha - dt * 1.8f);
  return m_hudChromeAlpha;
}

void AppGL::drawContextualFlightHud() {
  if (m_inMenu || m_slidesOpen || m_hideUI || m_epilogueActive) return;
  const ImVec2 disp = ImGui::GetIO().DisplaySize;
  if (disp.x <= 0.0f || disp.y <= 0.0f) return;
  const ImVec2 ctr(disp.x * 0.5f, disp.y * 0.5f);

  ImDrawList* dl = ImGui::GetForegroundDrawList();

  // 1. Center Micro-Reticle (Clean, 30% alpha hairline, 0 clutter)
  const float br = 10.0f;
  const float gap = 4.0f;
  const ImU32 retCol = IM_COL32(56, 189, 248, 85);
  dl->AddLine(ImVec2(ctr.x - br, ctr.y - gap), ImVec2(ctr.x - gap, ctr.y - gap), retCol, 1.0f);
  dl->AddLine(ImVec2(ctr.x - br, ctr.y + gap), ImVec2(ctr.x - gap, ctr.y + gap), retCol, 1.0f);
  dl->AddLine(ImVec2(ctr.x - gap, ctr.y - br), ImVec2(ctr.x - gap, ctr.y - gap), retCol, 1.0f);
  dl->AddLine(ImVec2(ctr.x - gap, ctr.y + gap), ImVec2(ctr.x - gap, ctr.y + br), retCol, 1.0f);
  dl->AddLine(ImVec2(ctr.x + gap, ctr.y - gap), ImVec2(ctr.x + br, ctr.y - gap), retCol, 1.0f);
  dl->AddLine(ImVec2(ctr.x + gap, ctr.y + gap), ImVec2(ctr.x + br, ctr.y + gap), retCol, 1.0f);
  dl->AddLine(ImVec2(ctr.x + gap, ctr.y - br), ImVec2(ctr.x + gap, ctr.y - gap), retCol, 1.0f);
  dl->AddLine(ImVec2(ctr.x + gap, ctr.y + gap), ImVec2(ctr.x + gap, ctr.y + br), retCol, 1.0f);
  dl->AddCircleFilled(ctr, 1.2f, IM_COL32(255, 255, 255, 120), 8);

  // Target / Navigation Range Header above reticle
  const Station* curSt = m_sceneManager ? m_sceneManager->getCurrentStation() : nullptr;
  if (curSt) {
    double d = std::sqrt(m_camera.position.x * m_camera.position.x +
                         m_camera.position.y * m_camera.position.y +
                         m_camera.position.z * m_camera.position.z);
    char tBuf[128];
    if (d < 100.0) {
      std::snprintf(tBuf, sizeof(tBuf), "[ %s  %.1f Rs ]", curSt->name.c_str(), d);
    } else {
      std::snprintf(tBuf, sizeof(tBuf), "[ %s  %s ]", curSt->name.c_str(),
                    astro::formatDistanceLy(curSt->distanceLy).c_str());
    }
    ImVec2 sz = ImGui::CalcTextSize(tBuf);
    int aNav = static_cast<int>(200.0f * m_hudShieldAlpha);
    dl->AddText(ImVec2(ctr.x - sz.x * 0.5f, ctr.y - 38.0f), IM_COL32(56, 189, 248, aNav), tBuf);
    // #318: гравитационные часы у ЧД — та же формула, что классика
    // (dTau/dt = sqrt(1 - Rs/r)); в Zero-UI раньше не показывались.
    if (curSt->type == StationType::BlackHole) {
      double rs = static_cast<double>(m_sceneManager->getSettings().rs);
      if (rs < 0.1) rs = 1.0;
      const double ratioRs = d / rs;
      const double clockRate = (ratioRs > 1.001) ? std::sqrt(std::max(0.0, 1.0 - 1.0 / ratioRs)) : 0.0;
      char clockBuf[64];
      std::snprintf(clockBuf, sizeof(clockBuf),
                    uiRu("часы %.3f x @ %.1f Rs", "clock %.3f x @ %.1f Rs"),
                    clockRate, ratioRs);
      const ImVec2 csz = ImGui::CalcTextSize(clockBuf);
      dl->AddText(ImVec2(ctr.x - csz.x * 0.5f, ctr.y - 56.0f),
                  IM_COL32(190, 170, 120, aNav), clockBuf);
    }
  }

  // #318: зум колесом — только в виде сзади; подпись под прицелом в этом виде.
  if (m_viewMode == view::ViewMode::Chase) {
    const char* zoomHint = uiRu("колесо — зум камеры", "wheel — camera zoom");
    const ImVec2 zsz = ImGui::CalcTextSize(zoomHint);
    dl->AddText(ImVec2(ctr.x - zsz.x * 0.5f, ctr.y + 28.0f),
                IM_COL32(120, 140, 165, 170), zoomHint);
  }

  // 2. Left Holo-Arc: Speed & Throttle (Visible with subtle baseline in cruise, flaring on maneuvers)
  if (m_hudThrottleAlpha > 0.01f) {
    const float a = m_hudThrottleAlpha;
    const int a255 = static_cast<int>(255.0f * a);
    const int a200 = static_cast<int>(200.0f * a);
    const int a120 = static_cast<int>(120.0f * a);

    const float arcR = 150.0f;
    const float minAng = 2.53f;  // ~145 deg
    const float maxAng = 3.75f;  // ~215 deg
    dl->PathArcTo(ctr, arcR, minAng, maxAng, 16);
    dl->PathStroke(IM_COL32(15, 25, 45, a120), 0, 3.0f);

    float spd = static_cast<float>(std::sqrt(m_shipVel.x * m_shipVel.x + m_shipVel.y * m_shipVel.y +
                                             m_shipVel.z * m_shipVel.z));
    float spdNorm = std::clamp(spd / 20.0f, 0.05f, 1.0f);
    float curAng = minAng + (maxAng - minAng) * spdNorm;
    dl->PathArcTo(ctr, arcR, minAng, curAng, 16);
    dl->PathStroke(IM_COL32(56, 189, 248, a255), 0, 3.0f);

    char spdBuf[64];
    // #315: одна шкала km/s везде. Раньше в варпе было AU/s с коэффициентом
    // x5000 к km/s — скорость на дуге «прыгала» при включении варпа.
    std::snprintf(spdBuf, sizeof(spdBuf), "%.1f km/s", spd * 5.0f);
    dl->AddText(ImVec2(ctr.x - 170.0f, ctr.y - 14.0f), IM_COL32(248, 250, 252, a255), spdBuf);
    char thrBuf[64];
    if (m_ship.boostActive) {
      std::snprintf(thrBuf, sizeof(thrBuf), "THR %.0f%% [BOOST]", m_camSpeed * 100.0f);
    } else {
      std::snprintf(thrBuf, sizeof(thrBuf), "THR %.0f%%", m_camSpeed * 100.0f);
    }
    dl->AddText(ImVec2(ctr.x - 170.0f, ctr.y + 4.0f),
                m_ship.boostActive ? IM_COL32(56, 189, 248, a255) : IM_COL32(148, 163, 184, a200),
                thrBuf);
    if (m_warpOn) {
      char wfBuf[32];
      std::snprintf(wfBuf, sizeof(wfBuf), "WARP F%d", m_warpFactor);
      dl->AddText(ImVec2(ctr.x - 170.0f, ctr.y + 22.0f), IM_COL32(245, 158, 11, a255), wfBuf);
    } else if (m_orbitCruiseActive) {
      dl->AddText(ImVec2(ctr.x - 170.0f, ctr.y + 22.0f), IM_COL32(52, 211, 153, a200), "ORBIT HOLD");
    }
    // Единой шкалы скорости достаточно: km/s и в круизе, и в варпе (#315).
  }

  // 3. Right Holo-Matrix: Tri-Arc Core Vitals (Shield, Hull, Fuel)
  if (m_hudShieldAlpha > 0.01f) {
    const float a = m_hudShieldAlpha;
    const int a255 = static_cast<int>(255.0f * a);
    const int a120 = static_cast<int>(120.0f * a);

    const float minAng = -0.785f; // -45 deg (~90 deg total span for distinct peripheral reading)
    const float maxAng = 0.785f;  // +45 deg

    // 3.1 Outer Arc: SHIELD
    const float arcR = 150.0f;
    dl->PathArcTo(ctr, arcR, minAng, maxAng, 16);
    dl->PathStroke(IM_COL32(15, 25, 45, a120), 0, 3.0f);

    float sh = std::clamp(m_ship.shield / m_shieldMax, 0.0f, 1.0f);
    float shAng = minAng + (maxAng - minAng) * sh;
    ImU32 shCol = (sh < 0.25f) ? IM_COL32(239, 68, 68, a255) : IM_COL32(56, 189, 248, a255);
    dl->PathArcTo(ctr, arcR, minAng, shAng, 16);
    dl->PathStroke(shCol, 0, 3.0f);

    // 3.2 Middle Arc: HULL
    const float midR = 142.0f;
    dl->PathArcTo(ctr, midR, minAng, maxAng, 16);
    dl->PathStroke(IM_COL32(15, 25, 45, a120), 0, 2.5f);

    float hu = std::clamp(m_ship.hull / 100.0f, 0.0f, 1.0f);
    float huAng = minAng + (maxAng - minAng) * hu;
    ImU32 huCol = (hu < 0.30f) ? IM_COL32(239, 68, 68, a255) : IM_COL32(52, 211, 153, a255);
    dl->PathArcTo(ctr, midR, minAng, huAng, 16);
    dl->PathStroke(huCol, 0, 2.5f);

    // 3.3 Inner Arc: FUEL (Dedicated physical gauge)
    const float inR = 134.0f;
    dl->PathArcTo(ctr, inR, minAng, maxAng, 16);
    dl->PathStroke(IM_COL32(15, 25, 45, a120), 0, 2.5f);

    float fu = std::clamp(m_ship.fuel / 100.0f, 0.0f, 1.0f);
    float fuAng = minAng + (maxAng - minAng) * fu;
    ImU32 fuCol = (fu < 0.25f) ? IM_COL32(239, 68, 68, a255) : IM_COL32(245, 158, 11, a255);
    dl->PathArcTo(ctr, inR, minAng, fuAng, 16);
    dl->PathStroke(fuCol, 0, 2.5f);

    // Numeric readouts
    char shBuf[80];
    // #319: числовая скорость радиационного слива щита (%/с от максимума).
    if (m_ship.radiationDps > 0.01f) {
      std::snprintf(shBuf, sizeof(shBuf), "SHD  %.0f%% -%.1f%%/s", m_ship.shield,
                    static_cast<double>(m_ship.radiationDps / m_shieldMax * 100.0f));
    } else {
      std::snprintf(shBuf, sizeof(shBuf), "SHD  %.0f%%", m_ship.shield);
    }
    dl->AddText(ImVec2(ctr.x + 95.0f, ctr.y - 18.0f), shCol, shBuf);
    char huBuf[64];
    std::snprintf(huBuf, sizeof(huBuf), "HULL %.0f%%", m_ship.hull);
    dl->AddText(ImVec2(ctr.x + 95.0f, ctr.y), huCol, huBuf);
    char fuBuf[64];
    std::snprintf(fuBuf, sizeof(fuBuf), "FUEL %.0f%%", m_ship.fuel);
    dl->AddText(ImVec2(ctr.x + 95.0f, ctr.y + 18.0f), fuCol, fuBuf);

    // 3.4 Tidal Stress Gauge (near Black Holes / Ergosphere)
    if (m_ship.tidalStrain > 0.04f) {
      const float tStrain = m_ship.tidalStrain;
      const float minT = -0.785f;
      const float maxT = 0.785f;
      const float strainR = 158.0f;
      dl->PathArcTo(ctr, strainR, minT, maxT, 16);
      dl->PathStroke(IM_COL32(20, 30, 50, a120), 0, 2.5f);

      float tAng = minT + (maxT - minT) * tStrain;
      ImU32 strainCol = (tStrain > 0.70f)
                            ? IM_COL32(239, 68, 68, a255)
                            : ((tStrain > 0.35f) ? IM_COL32(245, 158, 11, a255)
                                                 : IM_COL32(56, 189, 248, a255));
      dl->PathArcTo(ctr, strainR, minT, tAng, 16);
      dl->PathStroke(strainCol, 0, 2.5f);

      char tBuf[80];
      // #315: >=35% — сбор науки в радиации ускорен x1.35 (risk/reward подпись).
      if (tStrain >= 0.35f) {
        std::snprintf(tBuf, sizeof(tBuf), "TIDAL %.0f%% · science x1.35", tStrain * 100.0f);
      } else {
        std::snprintf(tBuf, sizeof(tBuf), "TIDAL %.0f%%", tStrain * 100.0f);
      }
      dl->AddText(ImVec2(ctr.x + 95.0f, ctr.y + 36.0f), strainCol, tBuf);

      if (tStrain > 0.70f) {
        float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(glfwGetTime() * 12.0));
        ImU32 pulseCol = IM_COL32(239, 68, 68, static_cast<int>(a255 * pulse));
        dl->AddCircle(ctr, strainR + 4.0f, pulseCol, 32, 1.8f);
        dl->AddText(ImVec2(ctr.x - 110.0f, ctr.y - 62.0f), pulseCol,
                    uiRu("! ПРИЛИВНОЙ СТРЕСС: УГРОЗА КОРПУСУ !", "! TIDAL STRAIN: STRUCTURAL HAZARD !"));
      }
    }

    // State legend (Tier 1 diegetic telemetry from ShipState)
    float stateY = ctr.y + (m_ship.tidalStrain > 0.04f ? 54.0f : 36.0f);
    if (m_ship.isDocked) {
      char dockBuf[64];
      const Station* curDockSt = m_sceneManager ? m_sceneManager->getCurrentStation() : nullptr;
      std::snprintf(dockBuf, sizeof(dockBuf), "DOCKED: %s",
                    curDockSt ? curDockSt->name.c_str() : (!m_ship.dockedStationId.empty() ? m_ship.dockedStationId.c_str() : "STATION"));
      dl->AddText(ImVec2(ctr.x + 95.0f, stateY), IM_COL32(56, 189, 248, a255), dockBuf);
    } else if (m_ship.isLanded) {
      dl->AddText(ImVec2(ctr.x + 95.0f, stateY), IM_COL32(52, 211, 153, a255), "SURFACE OPS");
      char gearBuf[64];
      std::snprintf(gearBuf, sizeof(gearBuf), "GEAR: %.0f%% | SUSP: %.0f%%",
                    m_ship.gearDeployed ? (m_ship.gearProgress * 100.0f) : 0.0f,
                    std::clamp(m_ship.suspensionCompression * 100.0f, 0.0f, 100.0f));
      dl->AddText(ImVec2(ctr.x + 95.0f, stateY + 16.0f), IM_COL32(148, 163, 184, static_cast<int>(200.0f * a)), gearBuf);
    }

    // Warnings and alert pulses
    if (fu < 0.25f && !m_ship.isDocked && !m_ship.isLanded) {
      float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(glfwGetTime() * 10.0));
      ImU32 fuWarnCol = IM_COL32(239, 68, 68, static_cast<int>(a255 * pulse));
      dl->AddText(ImVec2(ctr.x + 95.0f, stateY + (m_ship.isLanded ? 34.0f : 18.0f)), fuWarnCol, uiRu("! ТОПЛИВО НА ИСХОДЕ !", "! LOW FUEL !"));
    }
    if ((sh < 0.25f || hu < 0.30f) && !m_ship.isDocked) {
      float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(glfwGetTime() * 8.0));
      ImU32 redPulse = IM_COL32(239, 68, 68, static_cast<int>(a255 * pulse));
      dl->AddCircle(ctr, arcR + 6.0f, redPulse, 32, 1.5f);
    }
  }

  // 4. Contextual Action Horizon Prompt (Visible only when interaction is available)
  if (m_hudActionAlpha > 0.01f) {
    bool nearDock = false;
    std::string nearDockId;
    if (m_sceneManager && !m_ship.isDocked) {
      for (const auto& dock : m_sceneManager->dockSites()) {
        double dx = m_camera.position.x - dock.pos.x;
        double dy = m_camera.position.y - dock.pos.y;
        double dz = m_camera.position.z - dock.pos.z;
        if (std::sqrt(dx * dx + dy * dy + dz * dz) < 4.5) {
          nearDock = true;
          nearDockId = dock.id;
          break;
        }
      }
    }

    if (nearDock || !m_colonyHintId.empty() || m_landingTelem.isLanded ||
        (m_landingTelem.radarAltM > 0.0f && m_landingTelem.radarAltM < 80000.0f) ||
        m_orbitCruiseActive) {
      ImGui::SetNextWindowPos(ImVec2(ctr.x, ctr.y + 60.0f), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
      ImGui::SetNextWindowBgAlpha(0.92f * m_hudActionAlpha);
      ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
      ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
      ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.22f, 0.74f, 0.97f, 0.85f * m_hudActionAlpha));
      ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.02f, 0.035f, 0.06f, 0.92f * m_hudActionAlpha));

      ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                               ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                               ImGuiWindowFlags_AlwaysAutoResize;

      if (ImGui::Begin("##ContextualAction", nullptr, flags)) {
        if (!m_colonyHintId.empty()) {
          // #313: в Zero-UI раньше не было видно действия колонии (подсказка
          // [C] жила только в классическом drawShipHud). Та же логика, что у
          // клавиши C у мира-кандидата; foundColony сам проверяет близость.
          ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.55f, 0.45f, 0.95f));
          std::string colonyLabel = uiRu("[C] Основать колонию:", "[C] Found colony:");
          colonyLabel += " " + m_colonyHint;
          if (ImGui::Button(colonyLabel.c_str())) {
            m_selectedColony = m_colonyHintId;
            foundColony(m_selectedColony);
            m_coloniesOpen = true;
          }
          ImGui::PopStyleColor();
        } else if (nearDock) {
          ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.45f, 0.85f, 0.95f));
          if (ImGui::Button(uiRu("[E] СТЫКОВКА СО СТАНЦИЕЙ", "[E] DOCK WITH STATION"))) {
            startDockSequence(nearDockId);
          }
          ImGui::SameLine();
          // #318: автоорбита O у станции кнопкой рядом со стыковкой.
          if (ImGui::Button(m_orbitOn ? uiRu("[O] Автоорбита: вкл", "[O] Auto-orbit: ON")
                                       : uiRu("[O] Автоорбита", "[O] Auto-orbit"))) {
            toggleAutoOrbit();
          }
          ImGui::PopStyleColor();
        } else if (m_landingTelem.isLanded) {
          ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.45f, 0.25f, 0.95f));
          if (ImGui::Button(uiRu("[E] ВЗЛЕТ НА ОРБИТУ", "[E] LIFTOFF TO ORBIT"))) {
            m_ship.isLanded = false;
            m_landingTelem.isLanded = false;
            m_shipVel.y += 0.8;
          }
          ImGui::PopStyleColor();
          ImGui::SameLine();
          if (ImGui::Button(uiRu("[F] БУРЕНИЕ КЕРНА", "[F] DRILL CORE"))) {
            m_surfaceReportOpen = true;
          }
        } else if (m_landingTelem.radarAltM > 0.0f && m_landingTelem.radarAltM < 80000.0f) {
          ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.50f, 0.10f, 0.95f));
          if (ImGui::Button(uiRu("[E] ПОСАДКА НА ПЛАНЕТУ", "[E] LAND ON SURFACE"))) {
            m_landingTelem.gearState = GearState::Deployed;
            m_ship.gearDeployed = true;
            m_shipVel = Vec3(0.0, -0.25, 0.0);
          }
          ImGui::PopStyleColor();
          ImGui::SameLine();
          if (ImGui::Button(m_orbitCruiseActive ? uiRu("[R] ВЫЙТИ ИЗ ОРБИТЫ", "[R] EXIT ORBIT")
                                               : uiRu("[R] ОРБИТАЛЬНЫЙ КРУИЗ", "[R] ORBIT CRUISE"))) {
            toggleOrbitalCruise();
          }
          // #314: шасси — условие безопасного касания (без GearState::Deployed
          // посадка = Crash, LandingSystem). В классике статус виден в
          // drawShipHud, в Zero-UI его не было: кнопка/статус по состоянию.
          if (m_landingTelem.gearState == GearState::Retracted) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.50f, 0.10f, 0.95f));
            if (ImGui::Button(uiRu("[G] Выпустить шасси", "[G] Deploy gear"))) {
              toggleLandingGear();
            }
            ImGui::PopStyleColor();
          } else if (m_landingTelem.gearState == GearState::Deploying) {
            ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.30f, 1.0f), "%s",
                               uiRu("[G] Шасси выпускаются...", "[G] Gear deploying..."));
          } else if (m_landingTelem.gearState == GearState::Deployed) {
            ImGui::TextColored(ImVec4(0.30f, 0.95f, 0.45f, 1.0f), "%s",
                               uiRu("[G] Шасси выпущены", "[G] Gear deployed"));
          } else {
            ImGui::TextColored(ImVec4(0.70f, 0.70f, 0.70f, 1.0f), "%s",
                               uiRu("[G] Шасси убираются...", "[G] Gear retracting..."));
          }
          if (m_landingTelem.gearState != GearState::Deployed &&
              m_landingTelem.radarAltM < 5000.0f && m_landingTelem.verticalSpeedMs < 0.0f) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s",
                               uiRu("Без шасси касание = авария!", "Touchdown without gear = crash!"));
          }
        } else if (m_orbitCruiseActive) {
          if (ImGui::Button(uiRu("[R] ВЫЙТИ ИЗ ОРБИТЫ", "[R] EXIT ORBIT"))) {
            toggleOrbitalCruise();
          }
        }
        ImGui::End();
      }
      ImGui::PopStyleColor(2);
      ImGui::PopStyleVar(2);
    }
  }

  // 4.4 (#319): отстыковка кнопкой при состыковке и закрытой верфи (та же
  // startUndockSequence, что клавиша K в доке). С верфью открытой кнопка не
  // нужна — там своя отстыковка в Services.
  if (m_ship.isDocked && !m_shipyardOpen && !m_shipTerminalOpen && !m_jumpCine &&
      m_dockAnimState == DockAnimState::None) {
    ImGui::SetNextWindowPos(ImVec2(ctr.x, ctr.y + 60.0f), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.92f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.22f, 0.74f, 0.97f, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.02f, 0.035f, 0.06f, 0.92f));
    ImGuiWindowFlags undockFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_AlwaysAutoResize;
    if (ImGui::Begin("##ZeroUndock", nullptr, undockFlags)) {
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.30f, 0.65f, 0.95f));
      if (ImGui::Button(uiRu("[K] Отстыковка", "[K] Undock"))) {
        startUndockSequence();
      }
      ImGui::PopStyleColor();
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
  }

  // 4.5 (#135 Zero-UI warp plate): в глубоком космосе m_hudActionAlpha == 0 и
  // контекстный HUD оставлял игрока без варп-кнопки. Компактная пластина
  // слева сверху дублирует X-хоткей мышью.
  if (!m_shipTerminalOpen && !m_ship.isDocked && !m_jumpCine &&
      m_dockAnimState == DockAnimState::None && !m_epilogueActive) {
    ImGui::SetNextWindowPos(ImVec2(16.0f, 16.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.85f);
    ImGuiWindowFlags warpFlags = ImGuiWindowFlags_NoTitleBar |
                                 ImGuiWindowFlags_NoResize |
                                 ImGuiWindowFlags_NoMove |
                                 ImGuiWindowFlags_AlwaysAutoResize |
                                 ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("##ZeroWarpCtl", nullptr, warpFlags)) {
      if (!m_warpOn) {
        if (ImGui::Button(uiRu("🚀 ВАРП-КРУИЗ (X) · Enter: прыжок к цели",
                                "🚀 WARP CRUISE (X) · Enter: jump to objective"))) {
          tryEngageWarp();
        }
      } else if (m_warpStatus == 1) {
        if (ImGui::Button(uiRu("✕ ВЫКЛЮЧИТЬ ВАРП (X)", "✕ DISENGAGE WARP (X)"))) {
          disengageWarp();
        }
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.55f, 0.65f, 0.78f, 1.0f), "F%d · Enter: прыжок · [ ]: фактор",
                           m_warpFactor);
        // #315: превью Enter-прыжка — цель и цена топлива до нажатия.
        {
          const std::string enterTgt = warpEnterTargetId();
          const Station* enterSt = enterTgt.empty() ? nullptr : findStation(enterTgt);
          const float jumpCost = ship::kJumpFuelCost * jumpFuelCostK(enterTgt);
          const bool fuelOk = ship::canJump(m_ship, jumpFuelCostK(enterTgt));
          char fuelBuf[192];
          std::snprintf(fuelBuf, sizeof(fuelBuf),
                        uiRu("Enter: %s · -%.0f топл. (остаток %.0f)",
                             "Enter: %s · -%.0f fuel (balance %.0f)"),
                        enterSt ? enterSt->name.c_str() : "—",
                        static_cast<double>(jumpCost), static_cast<double>(m_ship.fuel));
          ImGui::TextColored(fuelOk ? ImVec4(0.75f, 0.85f, 0.95f, 1.0f)
                                    : ImVec4(1.0f, 0.45f, 0.40f, 1.0f),
                             "%s", fuelBuf);
        }
      }
      // #313: в Zero-UI нет классических кнопок [C]/[K] — спектрометр и
      // Кодекс дублируем кнопками на пластине (те же тумблеры, что у клавиш).
      if (ImGui::Button(uiRu("[C] Спектрометр", "[C] Spectrometer"))) {
        m_spectrometerOpen = !m_spectrometerOpen;
      }
      ImGui::SameLine();
      if (ImGui::Button(uiRu("[K] Кодекс", "[K] Codex"))) {
        m_codexOpen = !m_codexOpen;
      }
      // #318: пауза/темп/фото — в классике это транспортная панель (не рисуется
      // в Zero-UI), здесь компактный ряд теми же вызовами.
      {
        const bool pausedNow = m_sceneManager->isPaused();
        if (ImGui::Button(pausedNow ? uiRu("|> (P)", "Resume (P)")
                                    : uiRu("II (P)", "Pause (P)"))) {
          m_sceneManager->togglePause();
        }
        ImGui::SameLine();
        const float paceNow = m_sceneManager->getTimeScale();
        const char* paceLabels[kTimePacePresetCount] = {"1x", "10x", "60x", "300x", "1000x"};
        for (int i = 0; i < kTimePacePresetCount; ++i) {
          const bool paceActive =
              !pausedNow && std::abs(paceNow - kTimePacePresets[i]) < 0.001f;
          if (paceActive) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.45f, 0.65f, 1.0f));
          }
          if (ImGui::Button(paceLabels[i])) {
            if (m_sceneManager->isPaused()) m_sceneManager->togglePause();
            m_sceneManager->setTimeScale(kTimePacePresets[i]);
          }
          if (paceActive) {
            ImGui::PopStyleColor();
          }
          ImGui::SameLine();
        }
        if (ImGui::Button(uiRu("F8 Фото", "F8 Photo"))) {
          m_photoMode = !m_photoMode;
          if (m_photoMode) m_hideUI = true;
        }
      }
      // #319: тур (T) и скрытие UI (H) — в Zero-UI были только клавишами.
      if (ImGui::Button(m_tour.active() ? uiRu("Стоп-тур", "Stop tour")
                                        : uiRu("Тур (T)", "Tour (T)"))) {
        if (m_tour.active())
          stopCineTour();
        else
          startCineTour();
      }
      ImGui::SameLine();
      if (ImGui::Button(uiRu("[H] Скрыть UI", "[H] Hide UI"))) {
        m_hideUI = true;
      }
    }
    ImGui::End();
  }

  // 4. Planetary Landing Avionics Suite (Variometer, Radar Wireframe & Slope Angle)
  if (m_landingTelem.variometerAlpha > 0.01f) {
    const float lAlpha = m_landingTelem.variometerAlpha;
    const int l255 = static_cast<int>(255.0f * lAlpha);
    const int l200 = static_cast<int>(200.0f * lAlpha);
    const int l140 = static_cast<int>(140.0f * lAlpha);
    const int l80  = static_cast<int>(80.0f * lAlpha);

    // --- 4.1 Variometer Descent Rate Vertical Ladder ---
    const float varioX = ctr.x - 240.0f;
    const float varioYTop = ctr.y - 90.0f;
    const float varioYBot = ctr.y + 90.0f;
    const float varioYZero = ctr.y; // zero vertical velocity line

    // Vertical backbone
    dl->AddLine(ImVec2(varioX, varioYTop), ImVec2(varioX, varioYBot), IM_COL32(30, 41, 59, l140), 2.0f);
    // Zero line tick
    dl->AddLine(ImVec2(varioX - 8.0f, varioYZero), ImVec2(varioX + 8.0f, varioYZero), IM_COL32(248, 250, 252, l255), 2.0f);
    dl->AddText(ImVec2(varioX - 32.0f, varioYZero - 7.0f), IM_COL32(148, 163, 184, l200), "0");

    const float pps = 8.0f; // pixels per m/s
    dl->AddLine(ImVec2(varioX - 4.0f, varioYZero - 5.0f * pps), ImVec2(varioX + 4.0f, varioYZero - 5.0f * pps), IM_COL32(100, 116, 139, l140), 1.0f);
    dl->AddLine(ImVec2(varioX - 4.0f, varioYZero - 10.0f * pps), ImVec2(varioX + 4.0f, varioYZero - 10.0f * pps), IM_COL32(100, 116, 139, l140), 1.0f);
    dl->AddText(ImVec2(varioX - 36.0f, varioYZero - 10.0f * pps - 7.0f), IM_COL32(100, 116, 139, l140), "+10");

    // Safe touchdown bracket: 0 to -2.0 m/s (Green zone)
    const float safeTop = varioYZero;
    const float safeBot = varioYZero + 2.0f * pps;
    dl->AddRectFilled(ImVec2(varioX - 3.0f, safeTop), ImVec2(varioX + 3.0f, safeBot), IM_COL32(34, 197, 94, l140));

    // Caution bracket: -2.0 to -5.0 m/s (Yellow zone)
    const float cautBot = varioYZero + 5.0f * pps;
    dl->AddRectFilled(ImVec2(varioX - 3.0f, safeBot), ImVec2(varioX + 3.0f, cautBot), IM_COL32(245, 158, 11, l140));

    // Danger zone: > -5.0 m/s (Red zone)
    const float dangBot = std::min(varioYBot, varioYZero + 11.0f * pps);
    dl->AddRectFilled(ImVec2(varioX - 3.0f, cautBot), ImVec2(varioX + 3.0f, dangBot), IM_COL32(239, 68, 68, l80));

    // #315: границы зон подписаны (раньше были только тики 0/+10): те же
    // пороги, что в LandingSystem (мягко <=2, жёстко <=5, дальше авария).
    dl->AddText(ImVec2(varioX - 36.0f, safeBot - 7.0f), IM_COL32(148, 163, 184, l200), "-2");
    dl->AddText(ImVec2(varioX - 36.0f, cautBot - 7.0f), IM_COL32(148, 163, 184, l200), "-5");
    dl->AddText(ImVec2(varioX - 40.0f, varioYTop - 38.0f), IM_COL32(120, 140, 165, l200),
                uiRu("мягко до -2 м/с · жёстко до -5", "soft to -2 m/s · hard to -5"));

    // Current vertical speed cursor & pointer
    const float curVV = m_landingTelem.verticalSpeedMs;
    const float cursorY = std::clamp(varioYZero - curVV * pps, varioYTop, varioYBot);
    ImU32 ptrCol = (std::abs(curVV) <= 2.0f) ? IM_COL32(34, 197, 94, l255)
                 : (std::abs(curVV) <= 5.0f) ? IM_COL32(245, 158, 11, l255)
                                             : IM_COL32(239, 68, 68, l255);

    // Chevron pointer
    dl->AddTriangleFilled(ImVec2(varioX + 2.0f, cursorY),
                          ImVec2(varioX + 12.0f, cursorY - 5.0f),
                          ImVec2(varioX + 12.0f, cursorY + 5.0f), ptrCol);

    // Digital readout above variometer
    char vvBuf[32];
    std::snprintf(vvBuf, sizeof(vvBuf), "VV %+.1f m/s", curVV);
    dl->AddText(ImVec2(varioX - 40.0f, varioYTop - 20.0f), ptrCol, vvBuf);

    // --- 4.2 Perspective Terrain Wireframe Contour Grid ---
    const float gridCenterY = ctr.y + 115.0f;
    const float gridW = 200.0f;
    const float gridDepth = 65.0f;
    const int cols = 8;
    const int rows = 5;

    const float slopeK = m_landingTelem.surfaceSlopeDeg;
    ImU32 gridCol = m_landingTelem.slopeHazard ? IM_COL32(239, 68, 68, l140)
                                               : IM_COL32(56, 189, 248, l80);

    for (int r = 0; r <= rows; ++r) {
      float zRatio = static_cast<float>(r) / static_cast<float>(rows);
      float yP = gridCenterY - gridDepth * 0.5f + zRatio * gridDepth;
      float wP = gridW * (0.65f + 0.35f * zRatio);
      float leftX = ctr.x - wP * 0.5f;
      float rightX = ctr.x + wP * 0.5f;

      float elevDisp = (zRatio - 0.5f) * (slopeK * 1.2f);
      dl->AddLine(ImVec2(leftX, yP + elevDisp), ImVec2(rightX, yP - elevDisp * 0.5f), gridCol, 1.0f);
    }
    for (int c = 0; c <= cols; ++c) {
      float cRatio = static_cast<float>(c) / static_cast<float>(cols) - 0.5f;
      float topX = ctr.x + cRatio * (gridW * 0.65f);
      float topY = gridCenterY - gridDepth * 0.5f;
      float botX = ctr.x + cRatio * gridW;
      float botY = gridCenterY + gridDepth * 0.5f;

      float elevDisp = cRatio * (slopeK * 1.5f);
      dl->AddLine(ImVec2(topX, topY), ImVec2(botX, botY + elevDisp), gridCol, 1.0f);
    }

    // Touchdown footprint target ring on the terrain grid
    dl->AddCircle(ImVec2(ctr.x, gridCenterY), 12.0f, ptrCol, 16, 1.5f);
    dl->AddLine(ImVec2(ctr.x - 16.0f, gridCenterY), ImVec2(ctr.x + 16.0f, gridCenterY), ptrCol, 1.0f);
    dl->AddLine(ImVec2(ctr.x, gridCenterY - 16.0f), ImVec2(ctr.x, gridCenterY + 16.0f), ptrCol, 1.0f);

    // --- 4.3 Radar Altimeter & Slope Telemetry Banner ---
    char altBanner[128];
    std::snprintf(altBanner, sizeof(altBanner), "R-ALT: %.0f m  |  SLOPE: %.1f deg  |  %s",
                  m_landingTelem.radarAltM,
                  m_landingTelem.surfaceSlopeDeg,
                  (m_landingTelem.gearState == GearState::Deployed) ? "GEAR LOCKED" : "GEAR UP [G]");
    ImVec2 bSz = ImGui::CalcTextSize(altBanner);
    dl->AddRectFilled(ImVec2(ctr.x - bSz.x * 0.5f - 8.0f, gridCenterY + gridDepth * 0.5f + 8.0f),
                      ImVec2(ctr.x + bSz.x * 0.5f + 8.0f, gridCenterY + gridDepth * 0.5f + 26.0f),
                      IM_COL32(15, 23, 42, l200), 4.0f);
    dl->AddText(ImVec2(ctr.x - bSz.x * 0.5f, gridCenterY + gridDepth * 0.5f + 9.0f),
                m_landingTelem.slopeHazard ? IM_COL32(239, 68, 68, l255) : IM_COL32(248, 250, 252, l255),
                altBanner);

    // Flashing Slope Hazard Alert if slope > 15 deg
    if (m_landingTelem.slopeHazard) {
      const float flash = 0.5f + 0.5f * std::sin(static_cast<float>(glfwGetTime()) * 8.0f);
      const ImU32 warnCol = IM_COL32(239, 68, 68, static_cast<int>(255.0f * flash * lAlpha));
      const char* warnText = uiRu("ОПАСНЫЙ РЕЛЬЕФ > 15°: РИСК ОПРОКИДЫВАНИЯ", "SLOPE DANGER > 15°: TIP-OVER RISK");
      ImVec2 wSz = ImGui::CalcTextSize(warnText);
      dl->AddRectFilled(ImVec2(ctr.x - wSz.x * 0.5f - 10.0f, gridCenterY + gridDepth * 0.5f + 32.0f),
                        ImVec2(ctr.x + wSz.x * 0.5f + 10.0f, gridCenterY + gridDepth * 0.5f + 50.0f),
                        IM_COL32(127, 29, 29, static_cast<int>(220.0f * lAlpha)), 4.0f);
      dl->AddText(ImVec2(ctr.x - wSz.x * 0.5f, gridCenterY + gridDepth * 0.5f + 33.0f), warnCol, warnText);
    }
  }

  // 5. Minimalist Micro-Hint for Unified Terminal in Top-Right
  char termPrompt[64];
  std::snprintf(termPrompt, sizeof(termPrompt), "%s [Tab]", uiRu("ТЕРМИНАЛ", "TERMINAL"));
  ImVec2 pSz = ImGui::CalcTextSize(termPrompt);
  dl->AddText(ImVec2(disp.x - pSz.x - 16.0f, 16.0f), IM_COL32(148, 163, 184, 100), termPrompt);
}

void AppGL::drawUnifiedShipTerminal() {
  const ImVec2 disp = ImGui::GetIO().DisplaySize;
  if (disp.x <= 0.0f || disp.y <= 0.0f) return;

  const bool fontPushed = modernPushFont();
  const float termW = std::min(1080.0f, disp.x - 40.0f);
  const float termH = std::min(640.0f, disp.y - 40.0f);
  ImGui::SetNextWindowPos(ImVec2((disp.x - termW) * 0.5f, (disp.y - termH) * 0.5f), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(termW, termH), ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.95f);

  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.015f, 0.024f, 0.042f, 0.95f));
  ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.22f, 0.74f, 0.97f, 0.85f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));

  ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                           ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar;

  if (ImGui::Begin("##UnifiedShipTerminal", nullptr, flags)) {
    // 1px Technical Sci-Fi corner brackets
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 pMin = ImGui::GetWindowPos();
    const ImVec2 pMax = ImVec2(pMin.x + ImGui::GetWindowWidth(), pMin.y + ImGui::GetWindowHeight());
    const ImU32 brkCol = IM_COL32(56, 189, 248, 220);
    const float brkLen = 14.0f;
    dl->AddLine(pMin, ImVec2(pMin.x + brkLen, pMin.y), brkCol, 2.0f);
    dl->AddLine(pMin, ImVec2(pMin.x, pMin.y + brkLen), brkCol, 2.0f);
    dl->AddLine(ImVec2(pMax.x - brkLen, pMin.y), ImVec2(pMax.x, pMin.y), brkCol, 2.0f);
    dl->AddLine(ImVec2(pMax.x, pMin.y), ImVec2(pMax.x, pMin.y + brkLen), brkCol, 2.0f);
    dl->AddLine(ImVec2(pMin.x, pMax.y - brkLen), ImVec2(pMin.x, pMax.y), brkCol, 2.0f);
    dl->AddLine(ImVec2(pMin.x, pMax.y), ImVec2(pMin.x + brkLen, pMax.y), brkCol, 2.0f);
    dl->AddLine(ImVec2(pMax.x - brkLen, pMax.y), pMax, brkCol, 2.0f);
    dl->AddLine(ImVec2(pMax.x, pMax.y - brkLen), pMax, brkCol, 2.0f);

    // Header bar
    ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.97f, 1.0f), "ASTRO-VOYAGER // UNIFIED SHIP OS v5.0.0");
    ImGui::SameLine();
    const Station* curSt = m_sceneManager ? m_sceneManager->getCurrentStation() : nullptr;
    ImGui::TextColored(ImVec4(0.55f, 0.65f, 0.78f, 1.0f), " | %s: %s",
                       uiRu("СЕКТОР", "SECTOR"), curSt ? curSt->name.c_str() : "DEEP SPACE");

    const float btnCloseW = 200.0f;
    ImGui::SameLine(ImGui::GetWindowWidth() - btnCloseW - 16.0f);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.25f, 0.25f, 0.85f));
    if (ImGui::Button(uiRu("[ESC / Tab] Закрыть терминал", "[ESC / Tab] Close Terminal"), ImVec2(btnCloseW, 0.0f))) {
      m_shipTerminalOpen = false;
      m_audio.playWhoosh();
    }
    ImGui::PopStyleColor();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // 6 Command Tabs
    const char* tabNames[6] = {
      uiRu("1. НАВИГАЦИЯ", "1. NAVIGATION"),
      uiRu("2. ВТОРОЙ МОЗГ", "2. SECOND BRAIN"),
      uiRu("3. НАУКА", "3. SCIENCE"),
      uiRu("4. СИСТЕМЫ", "4. SYSTEMS"),
      uiRu("5. ЭКИПАЖ", "5. CREW"),
      uiRu("6. ЖУРНАЛ", "6. LOGS")
    };

    const float tabBtnW = (ImGui::GetContentRegionAvail().x - 5 * 6.0f) / 6.0f;
    for (int t = 0; t < 6; ++t) {
      if (t > 0) ImGui::SameLine(0.0f, 6.0f);
      const bool isSelected = (m_shipTerminalTab == t);
      if (isSelected) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.45f, 0.85f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
      } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.07f, 0.12f, 0.20f, 0.85f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.68f, 0.78f, 0.90f, 1.0f));
      }
      if (ImGui::Button(tabNames[t], ImVec2(tabBtnW, 30.0f))) {
        m_shipTerminalTab = t;
      }
      ImGui::PopStyleColor(2);
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Tab Body Area
    ImGui::BeginChild("##TerminalBody", ImVec2(0.0f, 0.0f), false);

    if (m_shipTerminalTab == 0) {
      // TAB 0: Navigation Catalog & Target Selector
      ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "%s",
                         uiRu("КАТАЛОГ СТАНЦИЙ И НЕБЕСНЫХ ТЕЛ:", "STATION AND CELESTIAL BODY CATALOG:"));

      if (m_searchFocusRequest) {
        ImGui::SetKeyboardFocusHere();
        m_searchFocusRequest = false;
      }
      float clearW = 32.0f;
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - clearW - 8.0f);
      ImGui::InputTextWithHint("##termSearch", uiRu("Поиск станций... (нажмите /)", "Search stations... (press /)"),
                               m_searchBuf, sizeof(m_searchBuf));
      ImGui::SameLine();
      if (ImGui::Button("X##clear", ImVec2(clearW, 0.0f))) {
        m_searchBuf[0] = '\0';
      }

      ImGui::Spacing();
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.45f, 0.70f, 0.85f));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.60f, 0.90f, 1.0f));
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
      if (ImGui::Button(uiRu("🌐 ОТКРЫТЬ ИНТЕРАКТИВНУЮ 3D-КАРТУ СИСТЕМЫ (ОРРЕРИ) [M]",
                             "🌐 OPEN INTERACTIVE 3D SYSTEM MAP (ORRERY) [M]"),
                        ImVec2(ImGui::GetContentRegionAvail().x, 32.0f))) {
        m_orreryMapOpen = true;
        m_shipTerminalOpen = false;
        m_audio.playWhoosh();
      }
      ImGui::PopStyleColor(3);
      ImGui::Spacing();

      const std::vector<Station>& cat = builtinCatalog();
      std::string q = m_searchBuf;
      std::transform(q.begin(), q.end(), q.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });

      ImGui::BeginChild("##StationTableChild", ImVec2(0.0f, 320.0f), true);
      for (const auto& st : cat) {
        std::string nLow = st.name;
        std::transform(nLow.begin(), nLow.end(), nLow.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (!q.empty() && nLow.find(q) == std::string::npos && st.id.find(q) == std::string::npos) {
          continue;
        }

        ImGui::PushID(st.id.c_str());
        const bool isCur = (curSt && curSt->id == st.id);
        if (isCur) {
          ImGui::TextColored(ImVec4(0.2f, 0.95f, 0.5f, 1.0f), "● %s", st.name.c_str());
        } else {
          ImGui::TextColored(ImVec4(0.85f, 0.90f, 0.98f, 1.0f), "○ %s", st.name.c_str());
        }
        ImGui::SameLine(260.0f);
        if (st.distanceLy >= 1e6) {
          ImGui::TextColored(ImVec4(0.55f, 0.65f, 0.75f, 1.0f), "%.1f Mly", st.distanceLy / 1e6);
        } else if (st.distanceLy >= 1e3) {
          ImGui::TextColored(ImVec4(0.55f, 0.65f, 0.75f, 1.0f), "%.1f kly", st.distanceLy / 1e3);
        } else if (st.distanceLy > 0.0) {
          ImGui::TextColored(ImVec4(0.55f, 0.65f, 0.75f, 1.0f), "%.1f ly", st.distanceLy);
        } else {
          ImGui::TextColored(ImVec4(0.55f, 0.65f, 0.75f, 1.0f), "local");
        }
        ImGui::SameLine(360.0f);
        ImGui::TextColored(ImVec4(0.40f, 0.75f, 0.95f, 1.0f), "[%s]", stationTypeRuShort(st.type));

        ImGui::SameLine(460.0f);
        if (ImGui::Button(uiRu("Телепорт", "Teleport"))) {
          teleportToStation(st.id);
        }
        ImGui::SameLine();
        if (ImGui::Button(uiRu("Варп-курс", "Warp Course"))) {
          startWarpJump(st.id);
          m_shipTerminalOpen = false;
        }
        ImGui::PopID();
      }
      ImGui::EndChild();

      // Time Pace Controls
      ImGui::Spacing();
      ImGui::TextColored(ImVec4(0.45f, 0.65f, 0.85f, 1.0f), "%s",
                         uiRu("УПРАВЛЕНИЕ ТЕМПОМ ВРЕМЕНИ:", "TIME SCALE CONTROLS:"));
      const bool paused = m_sceneManager->isPaused();
      if (ImGui::Button(paused ? uiRu("> Возобновить (P)", "> Resume (P)")
                               : uiRu("|| Пауза (P)", "|| Pause (P)"), ImVec2(140.0f, 0.0f))) {
        m_sceneManager->togglePause();
      }
      const char* paces[5] = {"1x", "10x", "60x", "300x", "1000x"};
      for (int i = 0; i < 5; ++i) {
        ImGui::SameLine();
        if (ImGui::Button(paces[i], ImVec2(60.0f, 0.0f))) {
          if (m_sceneManager->isPaused()) m_sceneManager->togglePause();
          m_sceneManager->setTimeScale(kTimePacePresets[i]);
        }
      }

    } else if (m_shipTerminalTab == 1) {
      // TAB 1: Second Brain (Zettelkasten)
      int discCount = m_zettelkasten.getDiscoveredCount();
      int synthCount = m_zettelkasten.getSynthesizedCount();
      int totalCount = m_zettelkasten.getTotalCount();
      int linksCount = m_zettelkasten.getTotalLinksCount();

      ImGui::TextColored(ImVec4(0.40f, 0.85f, 1.00f, 1.0f), "✦ %s",
                         uiRu("МЕНТАЛЬНАЯ НЕЙРОСЕТЬ ВОСПОМИНАНИЙ И ОЗАРЕНИЙ",
                              "NEURAL MATRIX OF MEMORIES AND EPISODIC INSIGHTS"));
      ImGui::TextColored(ImVec4(0.70f, 0.75f, 0.85f, 0.9f),
                         "%s: %d/%d | %s: %d | %s: %d",
                         uiRu("Открыто", "Discovered"), discCount, totalCount,
                         uiRu("Синтез", "Synthesized"), synthCount,
                         uiRu("Связи", "Synaptic Links"), linksCount);
      ImGui::Spacing();

      if (ImGui::Button(uiRu("✦ ОТКРЫТЬ ПОЛНЫЙ ГРАФ ВТОРОГО МОЗГА (B)",
                             "✦ OPEN FULL SECOND BRAIN GRAPH (B)"), ImVec2(340.0f, 32.0f))) {
        m_zettelkastenOpen = true;
        m_shipTerminalOpen = false;
        m_zettelkasten.refresh(m_visited, m_minBhDistance, m_journeyExported);
      }

      ImGui::Spacing();
      ImGui::Separator();
      ImGui::Spacing();

      // Recent notes
      ImGui::TextColored(ImVec4(0.85f, 0.90f, 0.98f, 1.0f), "%s",
                         uiRu("Активные ментальные заметки:", "Active mental notes:"));
      ImGui::BeginChild("##ZettelNotesList", ImVec2(0.0f, 240.0f), true);
      for (const auto& note : m_zettelkasten.getNotes()) {
        if (!note.seedDiscovered && !note.synthesized) continue;
        ImGui::TextColored(note.synthesized ? ImVec4(0.35f, 0.95f, 0.55f, 1.0f) : ImVec4(0.65f, 0.85f, 1.0f, 1.0f),
                           "%s %s", note.synthesized ? "★" : "○",
                           uiRu(note.titleRu.c_str(), note.titleEn.c_str()));
        ImGui::SameLine(320.0f);
        ImGui::TextColored(ImVec4(0.55f, 0.65f, 0.75f, 1.0f), "[%s]",
                           uiRu(note.categoryRu.c_str(), note.categoryEn.c_str()));
      }
      ImGui::EndChild();

      // Гипотезы: часть досье под грифом, пока колония стадии 23 не откроет
      // архив — или пока элитный контракт Колониального Корпуса не отдаст файл.
      ImGui::Spacing();
      ImGui::TextColored(ImVec4(0.85f, 0.90f, 0.98f, 1.0f), "%s: %d",
                         uiRu("Гипотезы (под грифом)", "Hypotheses (classified)"),
                         m_zettelkasten.hiddenHypothesisCount());
      for (const auto& h : m_zettelkasten.getHypotheses()) {
        if (h.hidden) {
          ImGui::TextColored(ImVec4(0.55f, 0.58f, 0.66f, 0.9f), "# %s",
                             uiRu(h.titleRu.c_str(), h.titleEn.c_str()));
          continue;
        }
        ImGui::TextColored(h.resolved ? ImVec4(0.35f, 0.95f, 0.55f, 1.0f)
                                      : ImVec4(0.65f, 0.85f, 1.0f, 1.0f),
                           "%s %s (%d RP)", h.resolved ? "*" : "-",
                           uiRu(h.titleRu.c_str(), h.titleEn.c_str()), h.rewardPoints);
        if (!h.resolved) {
          ImGui::SameLine();
          ImGui::TextColored(ImVec4(0.55f, 0.65f, 0.75f, 1.0f), "[%s]", h.requiredStationId.c_str());
        }
      }

      ImGui::Spacing();
      // Cassette Player
      drawCassetteDeckControls();

    } else if (m_shipTerminalTab == 2) {
      // TAB 2: Science & Spectrometry
      ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "%s",
                         uiRu("СПЕКТРОСКОПИЧЕСКИЙ АНАЛИЗ И АСТРОФИЗИЧЕСКИЙ КОДЕКС:",
                              "SPECTROSCOPIC ANALYSIS & ASTROPHYSICAL CODEX:"));
      ImGui::Spacing();

      std::string stId = curSt ? curSt->id : "sol";
      const double beta = static_cast<double>(m_speedK) * 0.40;
      SpectralAnalysis sp = analyzeSpectrum(stId, beta);

      ImGui::TextColored(ImVec4(0.25f, 0.85f, 1.0f, 1.0f), "%s: %s",
                         uiRu("ОБЪЕКТ СКАНИРОВАНИЯ", "SCAN TARGET"), sp.targetName.c_str());
      ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "%s: %s",
                         uiRu("Спектральный класс", "Spectral Class"), sp.spectralClass.c_str());
      ImGui::Text("T_eff: %.0f K  |  B: %.2e T  |  %s: %s",
                  sp.surfaceTempK, sp.magneticFieldTesla,
                  uiRu("Радиация", "Radiation"), sp.radiationLevel.c_str());

      ImGui::Spacing();
      if (ImGui::Button(uiRu("🔬 Открыть спектрометр (C)", "🔬 Open Spectrometer (C)"), ImVec2(220.0f, 32.0f))) {
        m_spectrometerOpen = true;
        m_shipTerminalOpen = false;
      }
      ImGui::SameLine();
      if (ImGui::Button(uiRu("📖 Открыть Кодекс (K)", "📖 Open Codex (K)"), ImVec2(220.0f, 32.0f))) {
        m_codexOpen = true;
        m_shipTerminalOpen = false;
      }

    } else if (m_shipTerminalTab == 3) {
      // TAB 3: Ship Systems & Shipyard
      ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "%s",
                         uiRu("ИНЖЕНЕРНАЯ ДИАГНОСТИКА И СИСТЕМЫ КОРАБЛЯ:", "ENGINEERING DIAGNOSTICS & SHIP SYSTEMS:"));
      ImGui::Spacing();

      char buf[64];
      const float maxFuel = (m_discoveredConstellations.count("uma") > 0) ? 150.0f : 100.0f;
      ImGui::TextUnformatted(uiRu("Топливо:", "Fuel:"));
      std::snprintf(buf, sizeof(buf), "%.0f / %.0f", m_ship.fuel, maxFuel);
      ImGui::ProgressBar(m_ship.fuel / maxFuel, ImVec2(260.0f, 16.0f), buf);

      ImGui::TextUnformatted(uiRu("Щиты:", "Shields:"));
      std::snprintf(buf, sizeof(buf), "%.0f / %.0f", m_ship.shield, m_shieldMax);
      ImGui::ProgressBar(m_ship.shield / m_shieldMax, ImVec2(260.0f, 16.0f), buf);

      ImGui::TextUnformatted(uiRu("Корпус:", "Hull:"));
      std::snprintf(buf, sizeof(buf), "%.0f / 100", m_ship.hull);
      ImGui::ProgressBar(m_ship.hull / 100.0f, ImVec2(260.0f, 16.0f), buf);

      ImGui::Spacing();
      ImGui::Separator();
      ImGui::Spacing();

      ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.30f, 1.0f), "%s: %d RP",
                         uiRu("Доступные очки исследований", "Available Research Points"), m_codex.getTotalResearchPoints());

      if (ImGui::Button(uiRu("🛠 ОТКРЫТЬ ВЕРФЬ И МОДЕРНИЗАЦИИ (X)", "🛠 OPEN SHIPYARD & UPGRADES (X)"), ImVec2(320.0f, 32.0f))) {
        m_shipyardOpen = true;
        m_shipTerminalOpen = false;
      }

      ImGui::Spacing();
      ImGui::Separator();
      ImGui::Spacing();
      ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "%s",
                         uiRu("ГОЛОСОВОЙ ИИ «ЕГОРКА-6»:", "SHIP AI VOICE «EGORKA-6»:"));
      bool termVoiceEnabled = m_audio.isEgorkaVoiceEnabled();
      if (ImGui::Checkbox(uiRu("Включить голосовой аннонсер мостика", "Enable Bridge Voice Announcer"), &termVoiceEnabled)) {
        m_audio.setEgorkaVoiceEnabled(termVoiceEnabled);
      }
      float termVoiceVol = m_audio.egorkaVoiceVolume();
      if (ImGui::SliderFloat(uiRu("Громкость ИИ##term", "AI Voice Volume##term"), &termVoiceVol, 0.0f, 1.0f, "%.2f")) {
        m_audio.setEgorkaVoiceVolume(termVoiceVol);
      }
      ImGui::SameLine();
      if (ImGui::Button(uiRu("Тест##termVoice", "Test Voice##termVoice"))) {
        if (!m_audio.isInitialized()) {
          m_audio.ensureInitialized();
          m_audio.setVolume(static_cast<float>(m_audioVolume) / 100.0f);
          m_audioWasInit = true;
        }
        m_audio.playEgorkaVoice(AudioEngine::EgorkaVoiceCue::SysOnline);
      }

      ImGui::Spacing();
      ImGui::TextColored(ImVec4(0.40f, 0.85f, 1.0f, 1.0f), "🔊 %s",
                         uiRu("ТЕСТ ВСЕХ 11 РЕПЛИК БОРТОВОГО ИИ (НАЖМИТЕ ДЛЯ ПРОСЛУШИВАНИЯ):",
                              "ALL 11 SHIP AI VOICE CUES TEST (CLICK TO PLAY):"));
      ImGui::Spacing();
      struct VoiceCueBtn {
        const char* labelRu;
        const char* labelEn;
        AudioEngine::EgorkaVoiceCue cue;
      };
      static const VoiceCueBtn kVoiceCueBtns[] = {
        {"1. Системы онлайн", "1. Systems Online", AudioEngine::EgorkaVoiceCue::SysOnline},
        {"2. Варп включён", "2. Warp Engaged", AudioEngine::EgorkaVoiceCue::WarpOn},
        {"3. Варп выключен", "3. Warp Disengaged", AudioEngine::EgorkaVoiceCue::WarpOff},
        {"4. Шасси выпущены", "4. Gear Down", AudioEngine::EgorkaVoiceCue::GearDown},
        {"5. Шасси убраны", "5. Gear Up", AudioEngine::EgorkaVoiceCue::GearUp},
        {"6. Стыковка успешна", "6. Docking Complete", AudioEngine::EgorkaVoiceCue::DockOk},
        {"7. Отстыковка завершена", "7. Undocking Complete", AudioEngine::EgorkaVoiceCue::UndockOk},
        {"8. Мало топлива", "8. Low Fuel Alert", AudioEngine::EgorkaVoiceCue::FuelLow},
        {"9. Пробитие щитов", "9. Shield Penetration", AudioEngine::EgorkaVoiceCue::ShieldLow},
        {"10. Опасность рельефа", "10. Terrain Danger", AudioEngine::EgorkaVoiceCue::TerrainWarn},
        {"11. Орбита захвачена", "11. Orbit Capture", AudioEngine::EgorkaVoiceCue::OrbitOk}
      };
      for (int i = 0; i < 11; ++i) {
        if (i % 3 != 0) ImGui::SameLine(0.0f, 6.0f);
        if (ImGui::Button(uiRu(kVoiceCueBtns[i].labelRu, kVoiceCueBtns[i].labelEn), ImVec2(190.0f, 26.0f))) {
          if (!m_audio.isInitialized()) {
            m_audio.ensureInitialized();
            m_audio.setVolume(static_cast<float>(m_audioVolume) / 100.0f);
            m_audioWasInit = true;
          }
          m_audio.playEgorkaVoice(kVoiceCueBtns[i].cue);
        }
      }

      ImGui::Spacing();
      ImGui::TextColored(ImVec4(0.85f, 0.70f, 1.0f, 1.0f), "📻 %s",
                         uiRu("СЮЖЕТНЫЕ РАДИОДИАЛОГИ ЕГОРКИ (НАЖМИТЕ ДЛЯ ПРОСЛУШИВАНИЯ):",
                              "EGORKA STORY RADIO DIALOGUES (CLICK TO PLAY):"));
      ImGui::Spacing();
      static const VoiceCueBtn kDialogueBtns[] = {
        {"1. OJ 287 (Петля)", "1. OJ 287 Loop", AudioEngine::EgorkaVoiceCue::DialOj287},
        {"2. Гипердиск (Диск)", "2. Hyperdisk Accretion", AudioEngine::EgorkaVoiceCue::DialHyperdisk},
        {"3. Килонова GW170817", "3. Kilonova Gold", AudioEngine::EgorkaVoiceCue::DialGw170817},
        {"4. Сверхновая 1987A", "4. Supernova Pearls", AudioEngine::EgorkaVoiceCue::DialSn1987a},
        {"5. Жесткая посадка", "5. Hard Touchdown", AudioEngine::EgorkaVoiceCue::DialHardLanding},
        {"6. Эврика керна", "6. Core Eureka", AudioEngine::EgorkaVoiceCue::DialDrillEureka}
      };
      for (int i = 0; i < 6; ++i) {
        if (i % 3 != 0) ImGui::SameLine(0.0f, 6.0f);
        if (ImGui::Button(uiRu(kDialogueBtns[i].labelRu, kDialogueBtns[i].labelEn), ImVec2(190.0f, 26.0f))) {
          if (!m_audio.isInitialized()) {
            m_audio.ensureInitialized();
            m_audio.setVolume(static_cast<float>(m_audioVolume) / 100.0f);
            m_audioWasInit = true;
          }
          m_audio.playEgorkaVoice(kDialogueBtns[i].cue);
        }
      }

      ImGui::Spacing();
      ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.85f, 1.0f), "👩‍🚀 %s",
                         uiRu("РАДИОСВЯЗЬ ЭКИПАЖА И ИИ (МИА САТО, ЕЛЕНА РОСТОВА, АВРОРА):",
                              "CREW & AI RADIO COMMS (MIA SATO, ELENA ROSTOVA, AURORA):"));
      ImGui::Spacing();
      static const VoiceCueBtn kFemaleCrewBtns[] = {
        {"1. Миа: M16 Столпы", "1. Mia: M16 Pillars", AudioEngine::EgorkaVoiceCue::MiaM16},
        {"2. Миа: M1 Пульсар", "2. Mia: M1 Pulsar", AudioEngine::EgorkaVoiceCue::MiaM1},
        {"3. Миа: AT2019qiz", "3. Mia: AT2019qiz", AudioEngine::EgorkaVoiceCue::MiaAt2019qiz},
        {"4. Миа: Мягкая посадка", "4. Mia: Soft Touchdown", AudioEngine::EgorkaVoiceCue::MiaTouchdown},
        {"5. Елена: Sgr A* Эргосфера", "5. Elena: Sgr A* Ergo", AudioEngine::EgorkaVoiceCue::ElenaSgra},
        {"6. Елена: M87* Джет", "6. Elena: M87* Jet", AudioEngine::EgorkaVoiceCue::ElenaM87},
        {"7. ИИ Аврора: Системы", "7. Aurora AI: Online", AudioEngine::EgorkaVoiceCue::AuroraSysOnline}
      };
      for (int i = 0; i < 7; ++i) {
        if (i % 3 != 0) ImGui::SameLine(0.0f, 6.0f);
        if (ImGui::Button(uiRu(kFemaleCrewBtns[i].labelRu, kFemaleCrewBtns[i].labelEn), ImVec2(190.0f, 26.0f))) {
          if (!m_audio.isInitialized()) {
            m_audio.ensureInitialized();
            m_audio.setVolume(static_cast<float>(m_audioVolume) / 100.0f);
            m_audioWasInit = true;
          }
          m_audio.playEgorkaVoice(kFemaleCrewBtns[i].cue);
        }
      }

    } else if (m_shipTerminalTab == 4) {
      // TAB 4: Crew Roster, Officer Stations & Quarters
      ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "❖ %s",
                         uiRu("КОМАНДНЫЙ СОСТАВ И КАЮТЫ ЭКИПАЖА:", "OFFICER STATIONS & CREW QUARTERS:"));
      ImGui::Spacing();

      // Top flight telemetry & buffs overview
      ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.05f, 0.08f, 0.13f, 0.85f));
      ImGui::BeginChild("##crewBuffsBar", ImVec2(0.0f, 58.0f), true);

      const int assigned = m_crew.assignedCount();
      ImGui::TextColored(ImVec4(0.40f, 0.90f, 1.0f, 1.0f), "%s: %d / 4   |   %s: %d",
                         uiRu("Офицеров на постах", "Active Officers"), assigned,
                         uiRu("В резерве кают", "In Reserve"), static_cast<int>(m_crew.reserve.size()));

      // Current multipliers
      const float warpScale = m_crew.warpCooldownMultiplier();
      const float hullRepair = m_crew.hullAutoRepairRate();
      const float shieldRegen = m_crew.shieldRegenMultiplier();
      const float rpYield = m_crew.scienceYieldMultiplier();
      const float fuelK = m_crew.fuelConsumptionMultiplier();

      char buffsText[256];
      std::snprintf(buffsText, sizeof(buffsText),
                    uiRu("Варп-откат: -%.0f%% | Ремонт корпуса: +%.1f/с | Щит: +%.0f%% | Наука: +%.0f%% RP | Топливо: -%.0f%%",
                         "Warp Cooldown: -%.0f%% | Hull Repair: +%.1f/s | Shield: +%.0f%% | Science: +%.0f%% RP | Fuel: -%.0f%%"),
                    (1.0f - warpScale) * 100.0f, hullRepair, (shieldRegen - 1.0f) * 100.0f,
                    (rpYield - 1.0f) * 100.0f, (1.0f - fuelK) * 100.0f);
      ImGui::TextColored(ImVec4(0.50f, 1.0f, 0.70f, 1.0f), "★ %s", buffsText);

      ImGui::EndChild();
      ImGui::PopStyleColor();

      ImGui::Spacing();
      ImGui::TextColored(ImVec4(0.85f, 0.90f, 0.98f, 1.0f), "%s:",
                         uiRu("Ключевые Офицерские Посты Корабля", "Core Ship Officer Posts"));

      // 4 Officer Stations
      static const struct {
        CrewPost post;
        const char* icon;
        const char* nameRu;
        const char* nameEn;
        const char* dutyRu;
        const char* dutyEn;
      } kPosts[] = {
        {CrewPost::ChiefEngineer, "[ENG]", "Главный Инженер", "Chief Engineer",
         "Ускорение перезарядки варпа, регенерация щитов и авторемонт корпуса",
         "Warp cooldown speedup, shield regeneration and hull auto-repair"},
        {CrewPost::ScienceOfficer, "[SCI]", "Научный Офицер", "Science Officer",
         "Повышение выхода очков исследований (RP) при сканировании и пассивном доходе",
         "Increases Research Points (RP) yield from scans and passive colony income"},
        {CrewPost::Navigator, "[NAV]", "Штурман-Навигатор", "Flight Navigator",
         "Экономия квантового топлива при варп-прыжках и устойчивость к гравитационным перегрузкам",
         "Quantum fuel economy during warp jumps and gravitational stress tolerance"},
        {CrewPost::LifeSupportMedic, "[MED]", "Офицер Жизнеобеспечения", "Life Support Medic",
         "Снижение расхода кислорода в открытом космосе и поддержание тонуса экипажа",
         "Reduces EVA oxygen consumption drain and sustains crew wellness"}
      };

      ImGui::BeginChild("##officerPostsChild", ImVec2(0.0f, 240.0f), true);
      for (const auto& pi : kPosts) {
        ImGui::PushID(static_cast<int>(pi.post));
        const bool hasOff = m_crew.hasPost(pi.post);

        ImGui::PushStyleColor(ImGuiCol_ChildBg, hasOff ? ImVec4(0.06f, 0.10f, 0.16f, 0.75f)
                                                       : ImVec4(0.08f, 0.08f, 0.08f, 0.50f));
        ImGui::BeginChild("##postCard", ImVec2(0.0f, 52.0f), true);

        ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "%s %s", pi.icon,
                           uiRu(pi.nameRu, pi.nameEn));
        ImGui::SameLine();

        if (hasOff) {
          Person* off = m_crew.getPost(pi.post);
          ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.35f, 1.0f), "— %s (Ур. %d)",
                             off->fullName().c_str(), off->level);
          ImGui::SameLine();
          ImGui::TextColored(ImVec4(0.50f, 1.0f, 0.70f, 1.0f), "[%s]",
                             uiRu(quirkNameRu(off->quirk), quirkNameEn(off->quirk)));
          ImGui::SameLine();
          ImGui::TextColored(ImVec4(0.70f, 0.75f, 0.85f, 1.0f), "XP: %d/%d",
                             off->xp, nextLevelXp(off->level));

          const float unassignBtnW = 160.0f;
          ImGui::SameLine(ImGui::GetContentRegionAvail().x - unassignBtnW);
          if (ImGui::Button(uiRu("В резерв###unass", "To Reserve###unass"), ImVec2(unassignBtnW, 20.0f))) {
            Person* curr = m_crew.getPost(pi.post);
            if (curr) {
              m_crew.reserve.push_back(*curr);
              m_crew.unassign(pi.post);
              saveProfileNow(true);
            }
          }

          ImGui::TextColored(ImVec4(0.65f, 0.75f, 0.85f, 1.0f), "  %s: %s",
                             uiRu("Статус", "Status"),
                             uiRu(off->currentActivityRu.c_str(), off->currentActivityEn.c_str()));
        } else {
          ImGui::TextColored(ImVec4(0.65f, 0.65f, 0.65f, 1.0f), "— %s",
                             uiRu("[ВАКАНСИЯ]", "[VACANT]"));
          ImGui::SameLine();
          ImGui::TextColored(ImVec4(0.55f, 0.60f, 0.68f, 0.85f), "(%s)",
                             uiRu(pi.dutyRu, pi.dutyEn));

          // Dropdown or button to assign from reserve
          if (!m_crew.reserve.empty()) {
            const float assignBtnW = 180.0f;
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - assignBtnW);
            char comboId[32];
            std::snprintf(comboId, sizeof(comboId), "##ass_%d", static_cast<int>(pi.post));
            if (ImGui::BeginCombo(comboId, uiRu("Назначить...", "Assign..."), ImGuiComboFlags_HeightSmall)) {
              for (size_t ri = 0; ri < m_crew.reserve.size(); ++ri) {
                const auto& res = m_crew.reserve[ri];
                char itemLabel[128];
                std::snprintf(itemLabel, sizeof(itemLabel), "%s (Ур. %d %s)",
                              res.fullName().c_str(), res.level, uiRu(professionNameRu(res.profession), professionNameEn(res.profession)));
                if (ImGui::Selectable(itemLabel)) {
                  m_crew.assign(pi.post, res);
                  m_crew.reserve.erase(m_crew.reserve.begin() + ri);
                  saveProfileNow(true);
                  break;
                }
              }
              ImGui::EndCombo();
            }
          }
        }

        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopID();
      }
      ImGui::EndChild();

      // Reserve Specialists Roster
      ImGui::Spacing();
      ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "🛏 %s (%d):",
                         uiRu("Специалисты в Каютах Резерва", "Reserve Specialists in Quarters"),
                         static_cast<int>(m_crew.reserve.size()));

      ImGui::BeginChild("##reserveScrollChild", ImVec2(0.0f, 0.0f), true);
      if (m_crew.reserve.empty()) {
        ImGui::TextColored(ImVec4(0.60f, 0.70f, 0.80f, 1.0f), "%s",
                           uiRu("В резерве пока нет специалистов. Наймите выпускников в Академиях на колониях (клавиша C -> вкладка 'Население & Кадры').",
                                "No reserve specialists in quarters. Hire Academy graduates from colonies (press C -> 'Population & Roster' tab)."));
      } else {
        for (size_t ri = 0; ri < m_crew.reserve.size(); ++ri) {
          const auto& res = m_crew.reserve[ri];
          ImGui::PushID(static_cast<int>(ri));

          ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.06f, 0.08f, 0.12f, 0.65f));
          ImGui::BeginChild("##resCard", ImVec2(0.0f, 44.0f), true);

          ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.35f, 1.0f), "★ %s", res.fullName().c_str());
          ImGui::SameLine();
          ImGui::TextColored(ImVec4(0.40f, 0.85f, 1.0f, 1.0f), "| %s (Ур. %d)",
                             uiRu(professionNameRu(res.profession), professionNameEn(res.profession)), res.level);
          ImGui::SameLine();
          ImGui::TextColored(ImVec4(0.50f, 1.0f, 0.70f, 1.0f), "[%s]",
                             uiRu(quirkNameRu(res.quirk), quirkNameEn(res.quirk)));
          ImGui::SameLine();
          ImGui::TextColored(ImVec4(0.70f, 0.75f, 0.85f, 1.0f), "| %s: %s",
                             uiRu("Мир", "World"), res.originWorldId.c_str());

          const float dismissBtnW = 100.0f;
          ImGui::SameLine(ImGui::GetContentRegionAvail().x - dismissBtnW);
          if (ImGui::Button(uiRu("Уволить###dsm", "Dismiss###dsm"), ImVec2(dismissBtnW, 20.0f))) {
            m_crew.reserve.erase(m_crew.reserve.begin() + ri);
            saveProfileNow(true);
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::PopID();
            break;
          }

          ImGui::EndChild();
          ImGui::PopStyleColor();
          ImGui::PopID();
        }
      }
      ImGui::EndChild();

    } else if (m_shipTerminalTab == 5) {
      // TAB 5: Logs, Missions & Radio Chatter
      ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "%s",
                         uiRu("БОРТОВОЙ ЖУРНАЛ И КОНТРАКТЫ МИССИЙ:", "SHIP LOG & MISSION CONTRACTS:"));
      ImGui::Spacing();

      const ExpeditionChapter* ch = m_expedition.current();
      if (ch) {
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.30f, 1.0f), "%s: %s",
                           uiRu("ТЕКУЩАЯ ГЛАВА", "CURRENT CHAPTER"),
                           uiRu(ch->titleRu.c_str(), ch->titleEn.c_str()));
        ImGui::TextWrapped("%s", uiRu(ch->goalRu.c_str(), ch->goalEn.c_str()));
      }

      ImGui::Spacing();
      ImGui::Separator();
      ImGui::Spacing();

      ImGui::TextColored(ImVec4(0.85f, 0.90f, 0.98f, 1.0f), "%s:",
                         uiRu("Активные контракты", "Active contracts"));
      ImGui::BeginChild("##MissionContractsChild", ImVec2(0.0f, 200.0f), true);
      const auto& activeList = m_missions.getActiveContracts();
      if (activeList.empty()) {
        ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.8f, 1.0f), "%s",
                           uiRu("Нет активных контрактов. Посетите станцию для получения заданий.",
                                "No active contracts. Visit a station board to acquire missions."));
      } else {
        for (const auto& m : activeList) {
          ImGui::TextColored(ImVec4(0.40f, 0.85f, 1.0f, 1.0f), "◈ %s", uiRu(m.titleRu.c_str(), m.titleEn.c_str()));
          ImGui::SameLine(360.0f);
          ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.30f, 1.0f), "+%d RP", m.rewardRP);
          ImGui::TextColored(ImVec4(0.65f, 0.75f, 0.85f, 1.0f), "  %s", uiRu(m.descRu.c_str(), m.descEn.c_str()));
        }
      }
      ImGui::EndChild();

      ImGui::Spacing();
      ImGui::Separator();
      ImGui::Spacing();

      // Deep Space Emergent Events Radar (v5.2.0)
      const std::string curStId = (m_sceneManager && m_sceneManager->getCurrentStation())
                                      ? m_sceneManager->getCurrentStation()->id
                                      : "sol";
      ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.25f, 1.0f), "%s (%d)",
                         uiRu("РАДАР СОБЫТИЙ ГЛУБОКОГО КОСМОСА:", "DEEP SPACE EVENT RADAR:"),
                         m_spaceEvents.activeCount(curStId));
      ImGui::SameLine();
      const double pingCd = m_spaceEvents.scannerCooldownRemaining();
      char pingLbl[64];
      if (pingCd > 0.5) {
        std::snprintf(pingLbl, sizeof(pingLbl), "%s (%.0fs)",
                      uiRu("Пинг радара", "Ping Scanner"), std::ceil(pingCd));
        ImGui::BeginDisabled();
        ImGui::SmallButton(pingLbl);
        ImGui::EndDisabled();
      } else {
        if (ImGui::SmallButton(uiRu("Пинг радара", "Ping Scanner"))) {
          if (m_spaceEvents.pingSectorScanner(curStId, static_cast<uint64_t>(glfwGetTime() * 1000.0) + 17ULL)) {
            m_audio.playBlip();
            saveSpaceEventsFileNow();
          }
        }
      }
      ImGui::BeginChild("##SpaceEventsChild", ImVec2(0.0f, 130.0f), true);
      bool anySectorEvent = false;
      for (const auto& ev : m_spaceEvents.events()) {
        if (ev.status != SpaceEventStatus::Active || ev.stationId != curStId) continue;
        anySectorEvent = true;
        const double dx = m_camera.position.x - ev.pos.x;
        const double dy = m_camera.position.y - ev.pos.y;
        const double dz = m_camera.position.z - ev.pos.z;
        const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        ImGui::TextColored(ev.type == SpaceEventType::RogueAsteroid
                               ? ImVec4(1.0f, 0.45f, 0.25f, 1.0f)
                               : ImVec4(0.35f, 0.92f, 0.80f, 1.0f),
                           "◈ %s  [%.2f u | %.0fs | +%d RP]",
                           uiRu(ev.titleRu.c_str(), ev.titleEn.c_str()),
                           dist, ev.timeRemainingSec, ev.rewardRP);
        ImGui::TextWrapped("  %s", uiRu(ev.descRu.c_str(), ev.descEn.c_str()));
      }
      if (!anySectorEvent) {
        ImGui::TextDisabled("%s", uiRu("Активных аномалий в секторе нет. Нажмите «Пинг радара».",
                                       "No active anomalies in sector. Click Ping Scanner."));
      }
      ImGui::EndChild();

      ImGui::Spacing();
      if (ImGui::Button(uiRu("📖 Открыть полный журнал (J)", "📖 Open Full Journal (J)"), ImVec2(240.0f, 32.0f))) {
        m_storyOpen = true;
        m_shipTerminalOpen = false;
      }
      ImGui::SameLine();
      if (ImGui::Button(uiRu("🗺 Открыть звездную карту (N)", "🗺 Open Star Map (N)"), ImVec2(240.0f, 32.0f))) {
        m_expeditionMapOpen = true;
        m_shipTerminalOpen = false;
      }
    }

    ImGui::EndChild();
  }
  ImGui::End();

  ImGui::PopStyleVar(3);
  ImGui::PopStyleColor(2);
  if (fontPushed) ImGui::PopFont();
}

}  // namespace astro
