#include "AppGL.h"

#include "GLCompat.h"
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

#include <imgui.h>

#include "Zettelkasten.h"

namespace astro {

void AppGL::stepForceDirectedLayout(float dt) {
  auto& notes = m_zettelkasten.getNotes();
  if (notes.empty()) return;

  const float kRepulsion = 38000.0f;
  const float kSpring = 0.040f;
  const float kCenterGravity = 0.012f;
  const float targetLength = 110.0f;

  std::vector<ImVec2> forces(notes.size(), ImVec2(0.0f, 0.0f));

  // 1. Center gravity & Coulomb repulsion
  for (size_t i = 0; i < notes.size(); ++i) {
    if (!notes[i].seedDiscovered) continue;
    forces[i].x -= notes[i].posX * kCenterGravity;
    forces[i].y -= notes[i].posY * kCenterGravity;

    for (size_t j = i + 1; j < notes.size(); ++j) {
      if (!notes[j].seedDiscovered) continue;
      float dx = notes[i].posX - notes[j].posX;
      float dy = notes[i].posY - notes[j].posY;
      float dist2 = dx * dx + dy * dy + 100.0f;
      float dist = std::sqrt(dist2);
      float f = kRepulsion / dist2;
      float fx = (dx / dist) * f;
      float fy = (dy / dist) * f;
      forces[i].x += fx;
      forces[i].y += fy;
      forces[j].x -= fx;
      forces[j].y -= fy;
    }
  }

  // 2. Hooke springs along links
  for (size_t i = 0; i < notes.size(); ++i) {
    if (!notes[i].seedDiscovered) continue;
    for (const auto& lkId : notes[i].links) {
      for (size_t j = 0; j < notes.size(); ++j) {
        if (notes[j].id == lkId && notes[j].seedDiscovered && i < j) {
          float dx = notes[j].posX - notes[i].posX;
          float dy = notes[j].posY - notes[i].posY;
          float dist = std::hypot(dx, dy);
          if (dist > 0.001f) {
            float delta = dist - targetLength;
            float f = delta * kSpring;
            float fx = (dx / dist) * f;
            float fy = (dy / dist) * f;
            forces[i].x += fx;
            forces[i].y += fy;
            forces[j].x -= fx;
            forces[j].y -= fy;
          }
          break;
        }
      }
    }
  }

  // 3. Integration with clamping
  float step = std::min(dt, 0.05f) * 60.0f;
  for (size_t i = 0; i < notes.size(); ++i) {
    if (!notes[i].seedDiscovered) continue;
    float moveX = std::clamp(forces[i].x * 0.08f * step, -12.0f, 12.0f);
    float moveY = std::clamp(forces[i].y * 0.08f * step, -12.0f, 12.0f);
    notes[i].posX += moveX;
    notes[i].posY += moveY;
  }
}

void AppGL::startEurekaAnimation(const std::string& recipeId, int modelOverride) {
  const ZettelSynthesisRecipe* r = m_zettelkasten.getRecipe(recipeId);
  if (!r) return;

  m_eurekaActive = true;
  m_eurekaTimer = 0.0f;
  m_eurekaDuration = 3.6f;
  if (modelOverride >= 0) {
    m_eurekaModel = modelOverride;
  }
  m_eurekaRecipeId = recipeId;
  m_eurekaMasterId = r->masterNoteId;
  m_eurekaParentIds = r->requiredNoteIds;
  m_eurekaStartPositions.clear();

  float sumX = 0.0f, sumY = 0.0f;
  int count = 0;
  for (const auto& pId : m_eurekaParentIds) {
    const ZettelNote* pn = m_zettelkasten.getNote(pId);
    if (pn) {
      sumX += pn->posX;
      sumY += pn->posY;
      m_eurekaStartPositions.push_back({pn->posX, pn->posY});
      count++;
    }
  }
  m_eurekaCenterX = (count > 0) ? (sumX / count) : 0.0f;
  m_eurekaCenterY = (count > 0) ? (sumY / count) : 0.0f;

  // Place master note at barycenter
  ZettelNote* master = m_zettelkasten.getNote(m_eurekaMasterId);
  if (master) {
    master->posX = m_eurekaCenterX;
    master->posY = m_eurekaCenterY;
  }

  // Play procedural liquid droplet "bloop"
  m_audio.playLiquidDrop(0.0f);
}

void AppGL::triggerDemoEureka(int model) {
  m_zettelkasten.discoverSeed("z_paris_rain");
  m_zettelkasten.discoverSeed("z_casimir_metric");
  m_zettelkasten.discoverSeed("z_solar_injection");
  m_zettelkasten.linkNotes("z_paris_rain", "z_casimir_metric");
  m_zettelkasten.linkNotes("z_casimir_metric", "z_solar_injection");

  startEurekaAnimation("recipe_solar_dawn", model);
}

void AppGL::renderTextWithWikilinks(const std::string& text) {
  if (text.find("[[") == std::string::npos) {
    ImGui::TextWrapped("%s", text.c_str());
    return;
  }

  // Parse text into lines and tokens with Obsidian-style [[WikiLinks]]
  std::stringstream ss(text);
  std::string line;
  float availMaxX = ImGui::GetWindowContentRegionMax().x - 8.0f;

  while (std::getline(ss, line)) {
    if (line.empty()) {
      ImGui::Spacing();
      continue;
    }

    size_t pos = 0;
    bool firstOnLine = true;

    auto printWord = [&](const std::string& w) {
      if (w.empty()) return;
      float wWidth = ImGui::CalcTextSize(w.c_str()).x;
      if (!firstOnLine) {
        if (ImGui::GetCursorPosX() + wWidth + 3.0f > availMaxX) {
          firstOnLine = true;
        } else {
          ImGui::SameLine(0.0f, 3.5f);
        }
      }
      ImGui::TextUnformatted(w.c_str());
      firstOnLine = false;
    };

    while (pos < line.size()) {
      size_t openBracket = line.find("[[", pos);
      if (openBracket == std::string::npos) {
        std::string rem = line.substr(pos);
        std::stringstream remSS(rem);
        std::string w;
        while (remSS >> w) {
          printWord(w);
        }
        break;
      }

      if (openBracket > pos) {
        std::string pre = line.substr(pos, openBracket - pos);
        std::stringstream preSS(pre);
        std::string w;
        while (preSS >> w) {
          printWord(w);
        }
      }

      size_t closeBracket = line.find("]]", openBracket + 2);
      if (closeBracket == std::string::npos) {
        printWord(line.substr(openBracket));
        break;
      }

      std::string linkContent = line.substr(openBracket + 2, closeBracket - (openBracket + 2));
      pos = closeBracket + 2;

      std::string target = linkContent;
      std::string display = linkContent;
      size_t barPos = linkContent.find('|');
      if (barPos != std::string::npos) {
        target = linkContent.substr(0, barPos);
        display = linkContent.substr(barPos + 1);
      }

      std::string pillLabel = "[ ☍ " + display + " ]";
      float pillW = ImGui::CalcTextSize(pillLabel.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f;

      if (!firstOnLine) {
        if (ImGui::GetCursorPosX() + pillW + 3.0f > availMaxX) {
          firstOnLine = true;
        } else {
          ImGui::SameLine(0.0f, 3.5f);
        }
      }

      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.32f, 0.60f, 0.70f));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.48f, 0.85f, 0.90f));
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.60f, 0.90f, 1.0f, 1.0f));
      ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f, 1.5f));
      ImGui::PushID(target.c_str());

      if (ImGui::SmallButton(pillLabel.c_str())) {
        if (m_zettelkasten.getNote(target) != nullptr) {
          m_selectedZettelId = target;
        } else if (target == "expedition" || target == "story") {
          m_expeditionMapOpen = true;
        } else {
          m_codexOpen = true;
        }
      }
      if (ImGui::IsItemHovered()) {
        const ZettelNote* tn = m_zettelkasten.getNote(target);
        if (tn) {
          ImGui::SetTooltip("☍ %s (%s)", uiRu(tn->titleRu.c_str(), tn->titleEn.c_str()),
                            uiRu(tn->categoryRu.c_str(), tn->categoryEn.c_str()));
        } else {
          ImGui::SetTooltip("☍ %s", uiRu("Открыть в Кодексе / Журнале", "Open in Science Codex"));
        }
      }

      ImGui::PopID();
      ImGui::PopStyleVar(2);
      ImGui::PopStyleColor(3);

      firstOnLine = false;
    }
  }
}

void AppGL::drawZettelkasten() {
  ImGuiIO& io = ImGui::GetIO();
  ImGui::SetNextWindowPos(ImVec2(360.0f, 15.0f), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSize(ImVec2(905.0f, 650.0f), ImGuiCond_FirstUseEver);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.015f, 0.022f, 0.038f, 0.96f));
  ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.35f, 0.65f, 0.95f, 0.50f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);

  if (ImGui::Begin(uiRu("✦ Второй Мозг Егорки · Astro-Zettelkasten (B)",
                        "✦ Egorka's Second Brain · Astro-Zettelkasten (B)"),
                   &m_zettelkastenOpen)) {
    // Header summary
    int discCount = m_zettelkasten.getDiscoveredCount();
    int synthCount = m_zettelkasten.getSynthesizedCount();
    int totalCount = m_zettelkasten.getTotalCount();
    int linksCount = m_zettelkasten.getTotalLinksCount();

    ImGui::TextColored(ImVec4(0.40f, 0.85f, 1.00f, 1.0f), "✦ %s",
                       uiRu("МЕНТАЛЬНАЯ НЕЙРОСЕТЬ ВОСПОМИНАНИЙ И ОЗАРЕНИЙ",
                            "NEURAL MATRIX OF MEMORIES AND EPISODIC INSIGHTS"));
    ImGui::SameLine();
    ImGui::TextColored(ImVec4(0.70f, 0.75f, 0.85f, 0.9f),
                       "| %s: %d/%d | %s: %d | %s: %d",
                       uiRu("Открыто", "Discovered"), discCount, totalCount,
                       uiRu("Синтез", "Synthesized"), synthCount,
                       uiRu("Связи", "Links"), linksCount);

    ImGui::Separator();

    // Cluster Resonance Badges
    float solarProg = m_zettelkasten.getClusterProgress(kClusterSolar);
    float stasisProg = m_zettelkasten.getClusterProgress(kClusterStasis);
    float edenProg = m_zettelkasten.getClusterProgress(kClusterEden);
    float multiProg = m_zettelkasten.getClusterProgress(kClusterMultiverse);

    auto drawClusterBadge = [&](const char* nameRu, const char* nameEn, float prog, const ImVec4& col) {
      ImGui::TextColored(col, "%s: %d%%", uiRu(nameRu, nameEn), static_cast<int>(prog * 100.0f));
      if (prog >= 0.999f) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.2f, 1.0f), "★ %s", uiRu("ИСТИННЫЙ", "TRUE"));
      }
    };

    drawClusterBadge("Солнце", "Solar", solarProg, ImVec4(1.0f, 0.8f, 0.3f, 1.0f));
    ImGui::SameLine(0, 20.0f);
    drawClusterBadge("Стазис", "Stasis", stasisProg, ImVec4(0.3f, 0.85f, 1.0f, 1.0f));
    ImGui::SameLine(0, 20.0f);
    drawClusterBadge("Эдем", "Eden", edenProg, ImVec4(0.3f, 1.0f, 0.5f, 1.0f));
    ImGui::SameLine(0, 20.0f);
    drawClusterBadge("Мультивселенная", "Multiverse", multiProg, ImVec4(0.9f, 0.5f, 1.0f, 1.0f));

    ImGui::Separator();

    // Grand Synthesis Climax Banner (v5.2.0: Triggered when all 4 Master Nodes are synthesized)
    if (m_zettelkasten.isAllMasterNodesSynthesized()) {
      ImGui::Spacing();
      float pulse = 0.75f + 0.25f * static_cast<float>(std::sin(glfwGetTime() * 4.0));
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.95f * pulse, 0.70f * pulse, 0.15f * pulse, 0.95f));
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.05f, 0.05f, 1.0f));
      if (ImGui::Button(uiRu("✦ ВЕЛИКИЙ СИНТЕЗ: ОПРЕДЕЛИТЬ СУДЬБУ ВСЕЛЕННОЙ (ОТКРЫТЫ ВСЕ 4 МАСТЕР-УЗЛА) ✦",
                             "✦ GRAND SYNTHESIS: FORGE THE FATE OF THE UNIVERSE (ALL 4 MASTER NODES SYNTHESIZED) ✦"),
                        ImVec2(-1.0f, 32.0f))) {
        triggerGrandSynthesisClimax();
      }
      ImGui::PopStyleColor(2);
      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", uiRu("Все четыре потока мысли (Солнце, Стазис, Эдем, Мультивселенная) слились в абсолютную точку сингулярности сознания. Переход к решающему финалу космоса.",
                                     "All four streams of thought have converged into the singularity of consciousness. Proceed to the ultimate climax of the cosmos."));
      }
      ImGui::Separator();
    }

    // Obsidian Controls Toolbar: Force-Directed Layout & Eureka Models
    if (ImGui::Button(m_forceDirectedActive ? uiRu("■ Стоп Физика", "■ Stop Physics")
                                           : uiRu("⟳ Физика Графа (Obsidian)", "⟳ Force-Directed Layout"),
                     ImVec2(175.0f, 24.0f))) {
      m_forceDirectedActive = !m_forceDirectedActive;
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s", uiRu("Физический симулятор сил отталкивания Кулона и натяжения Гука для автоматического органичного расправления графа мыслей в стиле Obsidian.",
                                   "Obsidian-style force-directed spring simulation to organically untangle thought nodes."));
    }
    ImGui::SameLine(0, 15.0f);
    ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.35f, 1.0f), "%s:", uiRu("Модель Эврики", "Eureka Model"));
    ImGui::SameLine();
    const char* modelNamesRu[3] = {"1. Квантовый Синтез", "2. Констелляция", "3. Сверхновая"};
    const char* modelNamesEn[3] = {"1. Quantum Wave", "2. Constellation", "3. Supernova"};
    for (int mi = 0; mi < 3; ++mi) {
      if (mi > 0) ImGui::SameLine();
      bool isCur = (m_eurekaModel == mi);
      if (isCur) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.55f, 0.1f, 0.95f));
      if (ImGui::SmallButton(uiRu(modelNamesRu[mi], modelNamesEn[mi]))) {
        m_eurekaModel = mi;
      }
      if (isCur) ImGui::PopStyleColor();
    }
    ImGui::SameLine(0, 15.0f);
    if (ImGui::Button(uiRu("✦ Тест Эврики", "✦ Test Eureka"), ImVec2(110.0f, 24.0f))) {
      triggerDemoEureka(m_eurekaModel);
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s", uiRu("Запуск демонстрации озарения Эврики: капля («бульк» вакуума), дрейф заметок, небесный перезвон и уход в фоновый слой со светящимися аксонами.",
                                   "Preview the Eureka breakthrough: vacuum drop ripple, drifting notes, celestial chime, and background transition with axon threads."));
    }

    // Dataview Category Filter Buttons
    ImGui::TextColored(ImVec4(0.40f, 0.75f, 0.95f, 0.9f), "%s:", uiRu("Фильтр (Dataview)", "Filter (Dataview)"));
    ImGui::SameLine();
    const char* filterNamesRu[8] = {"Все", "★ Эврика", "Память", "Физика", "Стазис", "Биосфера", "Эхо", "★ Пилот"};
    const char* filterNamesEn[8] = {"All", "★ Eureka", "Memory", "Physics", "Stasis", "Biosphere", "Echo", "★ Pilot"};
    for (int fi = 0; fi < 8; ++fi) {
      if (fi > 0) ImGui::SameLine();
      bool isF = (m_categoryFilter == fi);
      if (isF) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.50f, 0.85f, 0.95f));
      if (ImGui::SmallButton(uiRu(filterNamesRu[fi], filterNamesEn[fi]))) {
        m_categoryFilter = fi;
      }
      if (isF) ImGui::PopStyleColor();
    }
    // Quick Search (Obsidian Quick Switcher / Search filter)
    ImGui::SameLine(0, 15.0f);
    ImGui::TextColored(ImVec4(0.40f, 0.75f, 0.95f, 0.9f), "%s:", uiRu("Поиск", "Search"));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120.0f);
    ImGui::InputTextWithHint("##ZettelSearch", uiRu("Поиск...", "Search..."),
                             m_zettelSearchQuery, IM_ARRAYSIZE(m_zettelSearchQuery));
    if (m_zettelSearchQuery[0] != '\0') {
      ImGui::SameLine();
      if (ImGui::SmallButton("X##ClearSearch")) {
        m_zettelSearchQuery[0] = '\0';
      }
    }

    // [+ Своя мысль] Player-authored custom notes button
    ImGui::SameLine(0, 12.0f);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.50f, 0.40f, 0.90f));
    if (ImGui::Button(uiRu("+ Своя мысль", "+ Custom Note"), ImVec2(105.0f, 22.0f))) {
      m_createNoteModalOpen = true;
    }
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s", uiRu("Записать собственное наблюдение, гипотезу или маяк в ментальную сеть Егорки с поддержкой [[Wikilinks]].",
                                   "Author your own observation, hypothesis, or beacon into Egorka's Second Brain with [[Wikilinks]]."));
    }

    // [♬ Магнитофон] Cosmic Ambient Deck toggle
    ImGui::SameLine(0, 8.0f);
    int curTape = m_audio.cassetteTape();
    const char* tapeIconsRu[4] = {"♬ Магнитофон", "▶ Дождь Парижа", "▶ Пульс Космоса", "▶ Эфир Пустоты"};
    const char* tapeIconsEn[4] = {"♬ Tape Deck", "▶ Paris Rain", "▶ Pulsar Beat", "▶ Deep Space"};
    bool isTapeOn = (curTape > 0);
    if (isTapeOn) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.55f, 0.35f, 0.95f));
    if (ImGui::Button(uiRu(tapeIconsRu[curTape], tapeIconsEn[curTape]), ImVec2(140.0f, 22.0f))) {
      m_cassetteDeckOpen = !m_cassetteDeckOpen;
    }
    if (isTapeOn) ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s", uiRu("Бортовой аналоговый кассетный магнитофон: процедурный эмбиент и звуки уюта в кабине.",
                                   "On-board analog cassette deck: procedural ambient and cozy cabin sounds."));
    }

    if (m_eurekaActive) {
      ImGui::SameLine(0, 15.0f);
      float remain = std::max(0.0f, m_eurekaDuration - m_eurekaTimer);
      ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.2f, 1.0f), "⚡ %s (%.1f c)",
                         uiRu("СИНТЕЗ ЭВРИКИ В ПРОЦЕССЕ", "EUREKA SYNTHESIS IN PROGRESS"), remain);
    }

    ImGui::Separator();
    ImGui::Spacing();

    // Two-column layout: Canvas (left) and Thought Inspector (right)
    float canvasWidth = ImGui::GetContentRegionAvail().x - 330.0f;
    if (canvasWidth < 300.0f) canvasWidth = 300.0f;
    float canvasHeight = ImGui::GetContentRegionAvail().y - 38.0f;
    if (canvasHeight < 200.0f) canvasHeight = 200.0f;

    // LEFT: Interactive 2D Graph Canvas
    ImGui::BeginChild("ZettelCanvas", ImVec2(canvasWidth, canvasHeight), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoMove);
    {
      ImDrawList* dl = ImGui::GetWindowDrawList();
      ImVec2 canvasP0 = ImGui::GetCursorScreenPos();
      ImVec2 canvasP1 = ImVec2(canvasP0.x + canvasWidth, canvasP0.y + canvasHeight);
      ImVec2 center = ImVec2(canvasP0.x + canvasWidth * 0.5f, canvasP0.y + canvasHeight * 0.5f);

      // Clip canvas area
      dl->PushClipRect(canvasP0, canvasP1, true);

      // Canvas background
      dl->AddRectFilled(canvasP0, canvasP1, IM_COL32(8, 12, 22, 255));

      // Coordinate grid lines
      for (float gx = canvasP0.x; gx < canvasP1.x; gx += 40.0f) {
        dl->AddLine(ImVec2(gx, canvasP0.y), ImVec2(gx, canvasP1.y), IM_COL32(25, 35, 55, 60));
      }
      for (float gy = canvasP0.y; gy < canvasP1.y; gy += 40.0f) {
        dl->AddLine(ImVec2(canvasP0.x, gy), ImVec2(canvasP1.x, gy), IM_COL32(25, 35, 55, 60));
      }

      // Draw decorative star dust
      for (int i = 0; i < 25; ++i) {
        float sx = canvasP0.x + std::fmod((float)(i * 97 + 31), canvasWidth);
        float sy = canvasP0.y + std::fmod((float)(i * 73 + 17), canvasHeight);
        float alpha = 0.3f + 0.2f * std::sin((float)glfwGetTime() * 1.5f + (float)i);
        dl->AddCircleFilled(ImVec2(sx, sy), 1.5f, ImColor(0.6f, 0.7f, 1.0f, alpha));
      }

      // 1. Force-Directed Layout Simulation step
      if (m_forceDirectedActive) {
        stepForceDirectedLayout(io.DeltaTime);
      }

      // 2. Eureka Animation Physics and Convergence
      if (m_eurekaActive) {
        m_eurekaTimer += io.DeltaTime;
        float u = std::clamp((m_eurekaTimer - 0.7f) / 1.3f, 0.0f, 1.0f);

        if (m_eurekaTimer >= 0.7f && m_eurekaTimer < 2.0f) {
          for (size_t i = 0; i < m_eurekaParentIds.size(); ++i) {
            ZettelNote* pn = m_zettelkasten.getNote(m_eurekaParentIds[i]);
            if (!pn || i >= m_eurekaStartPositions.size()) continue;
            float startX = m_eurekaStartPositions[i].first;
            float startY = m_eurekaStartPositions[i].second;

            if (m_eurekaModel == 0) {
              // Quantum Wave: fluid sinusoidal drift + gentle gravitational pull
              float waveX = 26.0f * std::sin(u * 9.42f + (float)i * 2.1f);
              float waveY = 20.0f * std::cos(u * 7.85f + (float)i * 1.7f);
              pn->posX = startX + (m_eurekaCenterX - startX) * (u * u * 0.7f) + waveX;
              pn->posY = startY + (m_eurekaCenterY - startY) * (u * u * 0.7f) + waveY;
            } else if (m_eurekaModel == 1) {
              // Orbital Constellation: Keplerian satellite orbit
              float dx = startX - m_eurekaCenterX;
              float dy = startY - m_eurekaCenterY;
              float r0 = std::hypot(dx, dy);
              float th0 = std::atan2(dy, dx);
              float currentR = r0 * (1.0f - 0.40f * u);
              float currentTh = th0 + 7.85f * u; // rotations
              pn->posX = m_eurekaCenterX + currentR * std::cos(currentTh);
              pn->posY = m_eurekaCenterY + currentR * std::sin(currentTh);
            } else {
              // Supernova Burst: inward implosion then shockwave expansion
              if (u < 0.50f) {
                float inU = u / 0.50f;
                pn->posX = startX + (m_eurekaCenterX - startX) * (inU * inU);
                pn->posY = startY + (m_eurekaCenterY - startY) * (inU * inU);
              } else {
                float outU = (u - 0.50f) / 0.50f;
                float angle = (float)i * (6.28318f / (float)m_eurekaParentIds.size()) + 0.5f;
                float outR = 30.0f + 85.0f * std::sin(outU * 1.5707f);
                pn->posX = m_eurekaCenterX + outR * std::cos(angle);
                pn->posY = m_eurekaCenterY + outR * std::sin(angle);
              }
            }
          }
        }

        // Phase 3 trigger at 2.0s: trigger recipe synthesis, radio congratulations & celestial chime!
        if (m_eurekaTimer >= 2.0f) {
          const ZettelSynthesisRecipe* rec = m_zettelkasten.getRecipe(m_eurekaRecipeId);
          if (rec && !rec->synthesized) {
            m_audio.playEurekaChime();
            m_zettelkasten.triggerSynthesisRecipe(m_eurekaRecipeId);
            saveZettelkastenFileNow();

            // Bridge Comms: Dr. Elena Rostova congratulates Egorka on cognitive breakthrough
            RadioMessage msg;
            msg.id = "radio_eureka_" + m_eurekaRecipeId;
            msg.callsignRu = "Др. Елена Ростова";
            msg.callsignEn = "Dr. Elena Rostova";
            msg.textRu = "Егорка, наши нейросенсоры фиксируют колоссальный всплеск ментального резонанса! Синтезировано знание: «" + rec->titleRu + "»!";
            msg.textEn = "Egorka, our neural telemetry detects a massive burst of cognitive resonance! Breakthrough synthesized: \"" + rec->titleEn + "\"!";
            msg.durationSec = 8.0;
            m_bridgeComms.queueMessage(msg, glfwGetTime());
          }
        }

        if (m_eurekaTimer >= m_eurekaDuration) {
          m_eurekaActive = false;
        }
      }

      auto& notes = m_zettelkasten.getNotes();
      double curTime = glfwGetTime();
      ImVec2 mousePos = io.MousePos;
      bool mouseClicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left);

      // Filtering helper (Obsidian Dataview)
      auto matchesFilter = [&](const ZettelNote& n) {
        if (m_categoryFilter == 0) return true;
        if (m_categoryFilter == 1) return n.isMasterNode;
        if (m_categoryFilter == 2) return n.categoryRu == "Память";
        if (m_categoryFilter == 3) return (n.categoryRu == "Физика" || n.categoryRu == "Синтез");
        if (m_categoryFilter == 4) return (n.categoryRu == "Стазис" || n.categoryRu == "Гравитация" || n.categoryRu == "Хроника");
        if (m_categoryFilter == 5) return (n.categoryRu == "Биосфера" || n.categoryRu == "Ковчег" || n.categoryRu == "Реликвия" || n.categoryRu == "Обещание");
        if (m_categoryFilter == 6) return (n.categoryRu == "Эхо" || n.categoryRu == "Фаза" || n.categoryRu == "Трансцендентность");
        if (m_categoryFilter == 7) return n.isCustom;
        return true;
      };

      // Quick Search helper (Obsidian Quick Switcher) with UTF-8 support
      auto toLowerUtf8 = [](const std::string& s) -> std::string {
        std::string res;
        res.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i) {
          unsigned char c1 = static_cast<unsigned char>(s[i]);
          if (c1 >= 'A' && c1 <= 'Z') {
            res.push_back(static_cast<char>(c1 + 32));
          } else if (c1 == 0xD0 && i + 1 < s.size()) {
            unsigned char c2 = static_cast<unsigned char>(s[i + 1]);
            if (c2 >= 0x90 && c2 <= 0x9F) {
              res.push_back(static_cast<char>(0xD0));
              res.push_back(static_cast<char>(c2 + 0x20));
              i++;
            } else if (c2 >= 0xA0 && c2 <= 0xAF) {
              res.push_back(static_cast<char>(0xD1));
              res.push_back(static_cast<char>(c2 - 0x20));
              i++;
            } else if (c2 == 0x81) {
              res.push_back(static_cast<char>(0xD1));
              res.push_back(static_cast<char>(0x91));
              i++;
            } else {
              res.push_back(static_cast<char>(c1));
            }
          } else {
            res.push_back(static_cast<char>(c1));
          }
        }
        return res;
      };

      std::string queryLower = toLowerUtf8(m_zettelSearchQuery);
      auto matchesSearch = [&](const ZettelNote& n) {
        if (queryLower.empty()) return true;
        if (toLowerUtf8(n.titleRu).find(queryLower) != std::string::npos) return true;
        if (toLowerUtf8(n.titleEn).find(queryLower) != std::string::npos) return true;
        if (toLowerUtf8(n.categoryRu).find(queryLower) != std::string::npos) return true;
        if (toLowerUtf8(n.categoryEn).find(queryLower) != std::string::npos) return true;
        if (toLowerUtf8(n.textRu).find(queryLower) != std::string::npos) return true;
        if (toLowerUtf8(n.textEn).find(queryLower) != std::string::npos) return true;
        if (toLowerUtf8(n.id).find(queryLower) != std::string::npos) return true;
        return false;
      };

      // Local graph focus helper (Obsidian Local Graph)
      auto isConnectedToSelection = [&](const std::string& id) {
        if (m_selectedZettelId.empty()) return true;
        if (id == m_selectedZettelId) return true;
        const ZettelNote* selNote = m_zettelkasten.getNote(m_selectedZettelId);
        if (!selNote) return true;
        for (const auto& lk : selNote->links) {
          if (lk == id) return true;
        }
        return false;
      };

      // =========================================================================
      // PASS 1: DRAW LINKS (BACKGROUND FEEDER AXONS & STANDARD LINKS)
      // =========================================================================
      for (const auto& n : notes) {
        if (!n.seedDiscovered) continue;
        ImVec2 posA = ImVec2(center.x + n.posX, center.y + n.posY);
        for (const auto& lkId : n.links) {
          const ZettelNote* linked = m_zettelkasten.getNote(lkId);
          if (!linked || !linked->seedDiscovered) continue;
          if (n.id > lkId) continue; // draw each undirected link once

          ImVec2 posB = ImVec2(center.x + linked->posX, center.y + linked->posY);
          bool isFeederLink = (n.isMasterNode && linked->depthLevel == 1) ||
                              (linked->isMasterNode && n.depthLevel == 1);

          bool localFocus = isConnectedToSelection(n.id) || isConnectedToSelection(lkId);
          float alphaMult = localFocus ? 1.0f : 0.25f;

          if (!queryLower.empty()) {
            bool searchMatch = matchesSearch(n) || matchesSearch(*linked);
            if (!searchMatch) alphaMult *= 0.18f;
          }

          if (isFeederLink) {
            // Radiant golden feeder axon link from background parent to Master Node
            float pulse = (0.75f + 0.25f * std::sin((float)curTime * 4.0f)) * alphaMult;
            dl->AddLine(posA, posB, ImColor(1.0f, 0.85f, 0.25f, pulse * 0.9f), 2.2f);
            dl->AddLine(posA, posB, ImColor(1.0f, 1.00f, 0.70f, pulse * 0.5f), 1.0f);

            // Flowing photon packet along feeder thread
            ImVec2 pFrom = (n.isMasterNode) ? posB : posA;
            ImVec2 pTo = (n.isMasterNode) ? posA : posB;
            float packetT = std::fmod((float)curTime * 1.4f + (float)(n.id[0] % 5) * 0.2f, 1.0f);
            ImVec2 pkt = ImVec2(pFrom.x + (pTo.x - pFrom.x) * packetT, pFrom.y + (pTo.y - pFrom.y) * packetT);
            dl->AddCircleFilled(pkt, 2.5f, ImColor(1.0f, 1.0f, 0.7f, 0.9f * alphaMult));
          } else {
            bool isSynth = n.synthesized && linked->synthesized;
            if (isSynth) {
              float pulse = (0.65f + 0.35f * std::sin((float)curTime * 3.5f)) * alphaMult;
              dl->AddLine(posA, posB, ImColor(1.00f, 0.85f, 0.30f, pulse), 2.5f);
              dl->AddLine(posA, posB, ImColor(1.00f, 1.00f, 1.00f, pulse * 0.7f), 1.0f);
            } else {
              dl->AddLine(posA, posB, IM_COL32(70, 110, 160, static_cast<int>(140 * alphaMult)), 1.5f);
            }
          }
        }
      }

      // If linking active, draw rubber-band line from source to mouse
      if (!m_linkingSourceId.empty()) {
        const ZettelNote* srcNote = m_zettelkasten.getNote(m_linkingSourceId);
        if (srcNote) {
          ImVec2 srcPos = ImVec2(center.x + srcNote->posX, center.y + srcNote->posY);
          dl->AddLine(srcPos, io.MousePos, IM_COL32(255, 200, 80, 220), 2.0f);
        }
      }

      // =========================================================================
      // PASS 2: DRAW NODES (LAYER 0: BACKGROUND PARENTS, THEN LAYER 1: FOREGROUND)
      // =========================================================================
      for (int pass = 0; pass < 2; ++pass) {
        for (auto& n : notes) {
          // pass 0: background layer (depthLevel == 1)
          // pass 1: foreground layer (depthLevel == 0)
          if ((pass == 0 && n.depthLevel != 1) || (pass == 1 && n.depthLevel == 1)) {
            continue;
          }

          ImVec2 nodePos = ImVec2(center.x + n.posX, center.y + n.posY);
          float dist = std::hypot(mousePos.x - nodePos.x, mousePos.y - nodePos.y);

          bool isBg = (n.depthLevel == 1);
          float baseR = isBg ? 12.0f : (n.isMasterNode ? 24.0f : 16.0f);
          float hoverR = isBg ? 15.0f : (n.isMasterNode ? 28.0f : 22.0f);
          float selR = isBg ? 14.0f : (n.isMasterNode ? 26.0f : 20.0f);

          bool hovered = (dist <= hoverR);
          bool selected = (m_selectedZettelId == n.id);
          float radius = hovered ? hoverR : (selected ? selR : baseR);

          bool localFocus = isConnectedToSelection(n.id);
          bool filterPass = matchesFilter(n);
          bool searchPass = matchesSearch(n);
          float alphaMult = (localFocus && filterPass && searchPass) ? 1.0f : 0.18f;

          // Color scheme by cluster
          ImU32 colFill = IM_COL32(40, 50, 70, isBg ? 120 : 220);
          ImU32 colGlow = IM_COL32(80, 110, 160, isBg ? 50 : 100);
          ImU32 colBorder = IM_COL32(100, 140, 200, isBg ? 160 : 255);

          if (n.isCustom) {
            colFill = IM_COL32(15, 60, 50, isBg ? 120 : 230);
            colGlow = IM_COL32(35, 210, 160, isBg ? 45 : 95);
            colBorder = IM_COL32(60, 240, 190, isBg ? 150 : 255);
          } else if (n.cluster == kClusterSolar) {
            colFill = IM_COL32(80, 55, 15, isBg ? 120 : 230);
            colGlow = IM_COL32(255, 180, 40, isBg ? 45 : 90);
            colBorder = IM_COL32(255, 200, 70, isBg ? 150 : 255);
          } else if (n.cluster == kClusterStasis) {
            colFill = IM_COL32(20, 50, 75, isBg ? 120 : 230);
            colGlow = IM_COL32(50, 180, 255, isBg ? 45 : 90);
            colBorder = IM_COL32(90, 210, 255, isBg ? 150 : 255);
          } else if (n.cluster == kClusterEden) {
            colFill = IM_COL32(15, 60, 35, isBg ? 120 : 230);
            colGlow = IM_COL32(50, 230, 120, isBg ? 45 : 90);
            colBorder = IM_COL32(80, 255, 150, isBg ? 150 : 255);
          } else if (n.cluster == kClusterMultiverse) {
            colFill = IM_COL32(65, 20, 75, isBg ? 120 : 230);
            colGlow = IM_COL32(220, 70, 255, isBg ? 45 : 90);
            colBorder = IM_COL32(240, 110, 255, isBg ? 150 : 255);
          }

          if (!n.seedDiscovered) {
            // Undiscovered seed: dim hollow grey circle
            dl->AddCircleFilled(nodePos, radius, IM_COL32(25, 30, 40, static_cast<int>(180 * alphaMult)));
            dl->AddCircle(nodePos, radius, IM_COL32(60, 70, 85, static_cast<int>(150 * alphaMult)), 16, 1.5f);
            dl->AddText(ImVec2(nodePos.x - 4.0f, nodePos.y - 7.0f),
                        IM_COL32(120, 130, 145, static_cast<int>(200 * alphaMult)), "?");
          } else {
            // Discovered node
            if (n.isMasterNode) {
              // Master Node: glorious outer corona and diamond border
              float auraR = radius + 9.0f + 3.0f * std::sin((float)curTime * 3.5f);
              dl->AddCircleFilled(nodePos, auraR, ImColor(1.0f, 0.85f, 0.25f, 0.25f * alphaMult));
              dl->AddCircle(nodePos, auraR * 0.9f, ImColor(1.0f, 0.90f, 0.40f, 0.40f * alphaMult), 32, 1.5f);

              dl->AddCircleFilled(nodePos, radius, IM_COL32(70, 45, 15, static_cast<int>(245 * alphaMult)));
              dl->AddCircle(nodePos, radius, selected ? IM_COL32(255, 255, 255, 255) : IM_COL32(255, 225, 90, 255),
                            8, selected ? 3.5f : 2.5f);

              // Center Star icon
              dl->AddText(ImVec2(nodePos.x - 5.0f, nodePos.y - 8.0f),
                          IM_COL32(255, 245, 180, static_cast<int>(255 * alphaMult)), "★");

              // Master Title
              std::string mTitle = uiRu(n.titleRu.c_str(), n.titleEn.c_str());
              if (mTitle.size() > 22) mTitle = mTitle.substr(0, 20) + "..";
              dl->AddText(ImVec2(nodePos.x - 40.0f, nodePos.y + radius + 4.0f),
                          ImColor(1.0f, 0.9f, 0.4f, alphaMult), mTitle.c_str());
            } else {
              // Standard node or background parent node
              if (n.synthesized) {
                float glowR = radius + 5.0f + 2.0f * std::sin((float)curTime * 4.0f);
                dl->AddCircleFilled(nodePos, glowR, colGlow);
              }
              dl->AddCircleFilled(nodePos, radius, colFill);
              dl->AddCircle(nodePos, radius, selected ? IM_COL32(255, 255, 255, 255) : colBorder,
                            isBg ? 16 : 24, selected ? 3.0f : (isBg ? 1.5f : 2.0f));

              // Node label or category initial
              const char* catInit = n.categoryRu.empty() ? "N" : n.categoryRu.substr(0, 2).c_str();
              float fontOffX = isBg ? 5.0f : 7.0f;
              float fontOffY = isBg ? 6.0f : 7.0f;
              dl->AddText(ImVec2(nodePos.x - fontOffX, nodePos.y - fontOffY),
                          IM_COL32(255, 255, 255, static_cast<int>(isBg ? 180 * alphaMult : 240 * alphaMult)),
                          catInit);

              // Title hint above/below node
              std::string shortTitle = uiRu(n.titleRu.c_str(), n.titleEn.c_str());
              if (shortTitle.size() > (isBg ? 16 : 20)) shortTitle = shortTitle.substr(0, isBg ? 14 : 18) + "..";
              dl->AddText(ImVec2(nodePos.x - 30.0f, nodePos.y + radius + 3.0f),
                          IM_COL32(200, 215, 235, static_cast<int>(isBg ? 140 * alphaMult : 220 * alphaMult)),
                          shortTitle.c_str());
            }

            // Handle click & drag
            if (hovered && mouseClicked) {
              if (!m_linkingSourceId.empty()) {
                if (m_linkingSourceId != n.id) {
                  m_zettelkasten.linkNotes(m_linkingSourceId, n.id);
                  saveZettelkastenFileNow();
                  checkZettelDetectiveEvents();

                  // Check if this newly forged link completed a breakthrough recipe!
                  const ZettelSynthesisRecipe* ready = m_zettelkasten.checkPendingSynthesis();
                  if (ready) {
                    startEurekaAnimation(ready->id, m_eurekaModel);
                  }
                }
                m_linkingSourceId.clear();
              } else {
                m_selectedZettelId = n.id;
              }
            }

            if (hovered && ImGui::IsMouseDown(ImGuiMouseButton_Left) && io.MouseDelta.x != 0.0f) {
              n.posX += io.MouseDelta.x;
              n.posY += io.MouseDelta.y;
            }
          }
        }
      }

      // =========================================================================
      // PASS 3: EUREKA VISUAL FX OVERLAYS (RIPPLES, FLARES, CELESTIAL SHOCKWAVES)
      // =========================================================================
      if (m_eurekaActive) {
        ImVec2 baryPos = ImVec2(center.x + m_eurekaCenterX, center.y + m_eurekaCenterY);

        // Phase 1 (0.0 .. 0.7s): «Бульк» (Expanding liquid ripple rings)
        if (m_eurekaTimer < 0.75f) {
          float ripT = m_eurekaTimer / 0.75f;
          float r1 = ripT * 260.0f;
          float r2 = std::max(0.0f, (ripT - 0.15f) * 260.0f);
          float r3 = std::max(0.0f, (ripT - 0.30f) * 260.0f);

          float a1 = (1.0f - ripT) * 255.0f;
          float a2 = (1.0f - ripT * 0.9f) * 210.0f;
          float a3 = (1.0f - ripT * 0.8f) * 160.0f;

          dl->AddCircle(baryPos, r1, IM_COL32(90, 220, 255, static_cast<int>(a1)), 48, 2.8f);
          dl->AddCircle(baryPos, r2, IM_COL32(255, 215, 80, static_cast<int>(a2)), 48, 2.0f);
          dl->AddCircle(baryPos, r3, IM_COL32(255, 255, 255, static_cast<int>(a3)), 48, 1.5f);

          // Droplet splash center dot
          float splashA = (1.0f - ripT * 1.5f);
          if (splashA > 0.0f) {
            dl->AddCircleFilled(baryPos, 8.0f * (1.0f - ripT), IM_COL32(255, 255, 255, static_cast<int>(splashA * 255.0f)));
          }
        }

        // Phase 3 & 4 (2.0 .. 3.2s): Breakthrough Celestial Starburst Flash
        if (m_eurekaTimer >= 2.0f && m_eurekaTimer < 3.2f) {
          float flashT = (m_eurekaTimer - 2.0f) / 1.2f;
          float flashAlpha = (1.0f - flashT);
          float flashR = 25.0f + 65.0f * std::sin(flashT * 1.5707f);

          dl->AddCircleFilled(baryPos, flashR, ImColor(1.0f, 0.95f, 0.7f, flashAlpha * 0.7f));
          dl->AddCircle(baryPos, flashR * 1.3f, ImColor(1.0f, 0.85f, 0.3f, flashAlpha * 0.5f), 32, 2.0f);

          // 8 radial light beams
          for (int ray = 0; ray < 8; ++ray) {
            float ang = (float)ray * (6.28318f / 8.0f) + (float)curTime * 0.5f;
            float rayLen = flashR * 1.8f;
            ImVec2 rEnd = ImVec2(baryPos.x + rayLen * std::cos(ang), baryPos.y + rayLen * std::sin(ang));
            dl->AddLine(baryPos, rEnd, ImColor(1.0f, 1.0f, 0.8f, flashAlpha * 0.8f), 2.0f);
          }
        }
      }

      // Cancel linking if clicked empty canvas space
      if (mouseClicked && !m_linkingSourceId.empty()) {
        bool anyHovered = false;
        for (const auto& n : notes) {
          if (!n.seedDiscovered) continue;
          ImVec2 np = ImVec2(center.x + n.posX, center.y + n.posY);
          if (std::hypot(mousePos.x - np.x, mousePos.y - np.y) <= 22.0f) {
            anyHovered = true;
            break;
          }
        }
        if (!anyHovered) m_linkingSourceId.clear();
      }

      dl->PopClipRect();
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // RIGHT: Thought Inspector
    ImGui::BeginChild("ZettelInspector", ImVec2(320.0f, canvasHeight), true);
    {
      const ZettelNote* sel = m_zettelkasten.getNote(m_selectedZettelId);
      if (!sel || !sel->seedDiscovered) {
        ImGui::TextColored(ImVec4(0.5f, 0.7f, 0.9f, 0.8f), "%s",
                           uiRu("ИНСПЕКТОР МЫСЛЕЙ", "THOUGHT INSPECTOR"));
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextWrapped(
            "%s",
            uiRu("Выберите узел в ментальном графе Егорки для изучения инсайта, "
                 "синтеза гармоник или установления связи с другими мыслями.\n\n"
                 "✦ Соединение ключевых мыслей рождает Эврику — кристаллизацию Master-узлов Нового Знания!\n"
                 "✦ 100% резонанс кластера открывает Истинный Финал!",
                 "Select a node in Egorka's mental graph to examine the insight, "
                 "synthesize harmonics, or link with other thoughts.\n\n"
                 "✦ Connecting key thoughts triggers Eureka — the birth of Master Breakthrough Nodes!\n"
                 "✦ 100% cluster resonance unlocks the True Ending!"));

        // Check if any recipe is waiting for synthesis
        const ZettelSynthesisRecipe* pending = m_zettelkasten.checkPendingSynthesis();
        if (pending) {
          ImGui::Spacing();
          ImGui::Separator();
          ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.2f, 1.0f), "✦ %s",
                             uiRu("ОТКРЫТ РЕЦЕПТ ЭВРИКИ!", "EUREKA RECIPE UNLOCKED!"));
          ImGui::TextWrapped("%s", uiRu(pending->titleRu.c_str(), pending->titleEn.c_str()));
          ImGui::Spacing();
          ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.55f, 0.1f, 0.95f));
          if (ImGui::Button(uiRu("✦ СИНТЕЗИРОВАТЬ ЭВРИКУ! ✦", "✦ SYNTHESIZE EUREKA! ✦"), ImVec2(-1.0f, 34.0f))) {
            startEurekaAnimation(pending->id, m_eurekaModel);
          }
          ImGui::PopStyleColor();
        }
      } else {
        // Node details
        if (sel->isCustom) {
          ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.65f, 1.0f), "★ %s",
                             uiRu(sel->titleRu.c_str(), sel->titleEn.c_str()));
          ImGui::TextColored(ImVec4(0.30f, 0.85f, 0.60f, 0.95f), "★ %s · %s",
                             uiRu("ЗАМЕТКА ПИЛОТА (CUSTOM)", "PILOT LOGBOOK NOTE"),
                             uiRu(sel->categoryRu.c_str(), sel->categoryEn.c_str()));
        } else if (sel->isMasterNode) {
          ImGui::TextColored(ImVec4(1.0f, 0.90f, 0.35f, 1.0f), "★ %s",
                             uiRu(sel->titleRu.c_str(), sel->titleEn.c_str()));
          ImGui::TextColored(ImVec4(1.0f, 0.70f, 0.20f, 0.95f), "★ %s · %s",
                             uiRu("МАСТЕР-УЗЕЛ ЭВРИКИ", "MASTER EUREKA NODE"),
                             ZettelGraph::getClusterTitleRu(sel->cluster).c_str());
        } else {
          ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.35f, 1.0f), "%s",
                             uiRu(sel->titleRu.c_str(), sel->titleEn.c_str()));
          ImGui::TextColored(ImVec4(0.4f, 0.7f, 0.9f, 0.9f), "%s · %s",
                             uiRu(sel->categoryRu.c_str(), sel->categoryEn.c_str()),
                             ZettelGraph::getClusterTitleRu(sel->cluster).c_str());
        }
        ImGui::Separator();

        // Status
        if (sel->synthesized) {
          ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.4f, 1.0f), "✔ %s",
                             uiRu("СИНТЕЗИРОВАНО (В РЕЗОНАНСЕ)", "SYNTHESIZED (IN RESONANCE)"));
        } else {
          ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "✦ %s",
                             uiRu("ТРЕБУЕТСЯ СИНТЕЗ МЫСЛИ", "SYNTHESIS REQUIRED"));
        }

        ImGui::Spacing();

        // Quote Box (only if character quote is provided)
        if (!sel->quoteRu.empty()) {
          ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.04f, 0.08f, 0.14f, 0.8f));
          ImGui::BeginChild("QuoteBox", ImVec2(0.0f, 90.0f), true);
          ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.65f, 1.0f), "%s:",
                             uiRu(sel->speakerRu.c_str(), sel->speakerEn.c_str()));
          ImGui::TextWrapped("«%s»", uiRu(sel->quoteRu.c_str(), sel->quoteEn.c_str()));
          ImGui::EndChild();
          ImGui::PopStyleColor();
        }

        ImGui::Spacing();

        // Detective Clues & Physical Evidence
        if (!sel->evidenceRu.empty()) {
          ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.02f, 0.08f, 0.12f, 0.85f));
          ImGui::BeginChild("EvidenceBox", ImVec2(0.0f, 75.0f), true);
          ImGui::TextColored(ImVec4(0.2f, 0.9f, 0.9f, 1.0f), "⌕ %s",
                             uiRu("[УЛИКА / ТЕЛЕМЕТРИЯ]", "[EVIDENCE / TELEMETRY]"));
          ImGui::TextWrapped("%s", uiRu(sel->evidenceRu.c_str(), sel->evidenceEn.c_str()));
          ImGui::EndChild();
          ImGui::PopStyleColor();
          ImGui::Spacing();
        }

        // Analytical Discrepancies & Questioning
        if (!sel->discrepancyRu.empty()) {
          ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.12f, 0.08f, 0.02f, 0.85f));
          ImGui::BeginChild("DiscrepancyBox", ImVec2(0.0f, 70.0f), true);
          ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.2f, 1.0f), "⚠ %s",
                             uiRu("[НЕСТЫКОВКА / АНОМАЛИЯ]", "[DISCREPANCY / ANOMALY]"));
          ImGui::TextWrapped("%s", uiRu(sel->discrepancyRu.c_str(), sel->discrepancyEn.c_str()));
          ImGui::EndChild();
          ImGui::PopStyleColor();
          ImGui::Spacing();
        }

        // Solved Detective Case Dossier
        for (const auto& c : m_zettelkasten.getDetectiveCases()) {
          if (c.solved && (c.noteA == sel->id || c.noteB == sel->id)) {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.15f, 0.12f, 0.02f, 0.9f));
            ImGui::BeginChild("CaseSolvedBox", ImVec2(0.0f, 85.0f), true);
            ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.2f, 1.0f), "★ %s: %s",
                               uiRu("РАССЛЕДОВАНИЕ ЗАВЕРШЕНО", "CASE SOLVED"),
                               uiRu(c.titleRu.c_str(), c.titleEn.c_str()));
            ImGui::TextWrapped("%s", uiRu(c.deductionRu.c_str(), c.deductionEn.c_str()));
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::Spacing();
            break;
          }
        }

        // Egorka's insight deduction
        ImGui::TextColored(ImVec4(0.85f, 0.85f, 0.5f, 0.9f), "✎ %s:",
                           uiRu("[ЗАМЕТКА ЕГОРКИ]", "[EGORKA'S DEDUCTION NOTE]"));
        renderTextWithWikilinks(uiRu(sel->textRu.c_str(), sel->textEn.c_str()));
        ImGui::Spacing();
        ImGui::Separator();

        // Foundational Parent Notes for Master Nodes
        if (sel->isMasterNode && !sel->parentIds.empty()) {
          ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.35f, 1.0f), "✦ %s (%zu):",
                             uiRu("Родительские нейроны (фоновый слой)", "Parent Neurons (Background Layer)"),
                             sel->parentIds.size());
          for (const auto& pId : sel->parentIds) {
            const ZettelNote* pn = m_zettelkasten.getNote(pId);
            if (pn) {
              std::string pill = std::string("☍ ") + uiRu(pn->titleRu.c_str(), pn->titleEn.c_str());
              ImGui::PushID(pId.c_str());
              if (ImGui::SmallButton(pill.c_str())) {
                m_selectedZettelId = pId;
              }
              ImGui::PopID();
              ImGui::SameLine();
              ImGui::TextColored(ImVec4(0.5f, 0.7f, 0.85f, 0.8f), "(%s)", uiRu(pn->categoryRu.c_str(), pn->categoryEn.c_str()));
            }
          }
          ImGui::Separator();
        }

        // Actions
        if (!sel->synthesized) {
          if (ImGui::Button(uiRu("✦ Синтезировать (Mind Matrix)", "✦ Synthesize (Mind Matrix)"),
                            ImVec2(-1.0f, 32.0f))) {
            m_mindSynthesizingId = sel->id;
            m_mindMiniGameActive = true;
            m_mindResonancePhase = 0.0f;
          }
        }

        // Check if this note or any recipe can trigger Eureka
        const ZettelSynthesisRecipe* pending = m_zettelkasten.checkPendingSynthesis();
        if (pending) {
          ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.55f, 0.1f, 0.95f));
          if (ImGui::Button(uiRu("✦ СИНТЕЗИРОВАТЬ ЭВРИКУ! ✦", "✦ SYNTHESIZE EUREKA! ✦"), ImVec2(-1.0f, 34.0f))) {
            startEurekaAnimation(pending->id, m_eurekaModel);
          }
          ImGui::PopStyleColor();
        }

        if (m_linkingSourceId == sel->id) {
          if (ImGui::Button(uiRu("✖ Отменить режим связывания", "✖ Cancel Linking"),
                            ImVec2(-1.0f, 26.0f))) {
            m_linkingSourceId.clear();
          }
        } else {
          if (ImGui::Button(uiRu("⟷ Протянуть связь (клик на другой узел)", "⟷ Link Thought (click other node)"),
                            ImVec2(-1.0f, 26.0f))) {
            m_linkingSourceId = sel->id;
          }
        }

        // Action: Delete custom player note
        if (sel->isCustom) {
          ImGui::Spacing();
          ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.70f, 0.22f, 0.22f, 0.85f));
          if (ImGui::Button(uiRu("✖ Удалить мысль пилота", "✖ Delete Pilot Thought"), ImVec2(-1.0f, 26.0f))) {
            std::string delId = sel->id;
            m_selectedZettelId.clear();
            m_zettelkasten.deleteCustomNote(delId);
            saveZettelkastenFileNow();
            m_audio.playClick();
          }
          ImGui::PopStyleColor();
        }

        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.6f, 0.8f, 1.0f, 1.0f), "%s (%zu):",
                           uiRu("Связанные мысли", "Linked thoughts"), sel->links.size());
        for (const auto& lkId : sel->links) {
          const ZettelNote* lkn = m_zettelkasten.getNote(lkId);
          if (lkn) {
            ImGui::BulletText("%s", uiRu(lkn->titleRu.c_str(), lkn->titleEn.c_str()));
            ImGui::SameLine();
            ImGui::PushID(lkId.c_str());
            if (ImGui::SmallButton(uiRu("разрыв", "unlink"))) {
              m_zettelkasten.unlinkNotes(sel->id, lkId);
              saveZettelkastenFileNow();
            }
            ImGui::PopID();
          }
        }
      }
    }
    ImGui::EndChild();

    ImGui::Spacing();
    if (ImGui::Button(uiRu("Закрыть (B / Esc)", "Close (B / Esc)"), ImVec2(160.0f, 28.0f))) {
      m_zettelkastenOpen = false;
    }
    ImGui::SameLine();
    if (ImGui::Button(uiRu("Сохранить состояние", "Save State"), ImVec2(160.0f, 28.0f))) {
      saveZettelkastenFileNow();
    }
  }
  ImGui::End();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(2);

  if (m_mindMiniGameActive) {
    drawMindMatrixMiniGame();
  }
  if (m_createNoteModalOpen) {
    drawCreateCustomNoteModal();
  }
  if (m_cassetteDeckOpen) {
    drawCassetteDeckControls();
  }
}

void AppGL::drawMindMatrixMiniGame() {
  const bool fontPushed = modernPushFont();
  ImGuiIO& io = ImGui::GetIO();
  ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(480.0f, 270.0f), ImGuiCond_Always);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.015f, 0.025f, 0.045f, 0.98f));
  ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.95f, 0.75f, 0.30f, 0.80f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.0f);

  const ImGuiWindowFlags fl = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize;
  if (ImGui::Begin(uiRu("Мини-игра: Квантовый Синтез Мысли (Mind Matrix)",
                        "Minigame: Quantum Thought Synthesis (Mind Matrix)"),
                   &m_mindMiniGameActive, fl)) {
    m_mindResonancePhase += io.DeltaTime * 3.0f;
    float currentHarmonic = 0.5f + 0.5f * std::sin(m_mindResonancePhase);

    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "✦ %s",
                       uiRu("РЕЗОНАТОР ВОЛН КАЗИМИРА", "CASIMIR WAVE RESONATOR"));
    ImGui::TextWrapped(
        "%s",
        uiRu("Поймайте фазу вакуумных флуктуаций в зоне синхронизации (58%..72%) "
             "для закрепления квантового инсайта.",
             "Capture the vacuum fluctuation phase within the resonance window (58%..72%) "
             "to crystallize the insight."));
    ImGui::Spacing();

    // Visual Wave Meter
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    float meterW = ImGui::GetContentRegionAvail().x;
    float meterH = 34.0f;
    ImVec2 p1 = ImVec2(p0.x + meterW, p0.y + meterH);

    dl->AddRectFilled(p0, p1, IM_COL32(15, 20, 30, 255), 6.0f);
    dl->AddRect(p0, p1, IM_COL32(60, 80, 110, 255), 6.0f);

    // Target Sweet Spot (0.58 .. 0.72)
    float targetX0 = p0.x + meterW * 0.58f;
    float targetX1 = p0.x + meterW * 0.72f;
    dl->AddRectFilled(ImVec2(targetX0, p0.y), ImVec2(targetX1, p1.y),
                      IM_COL32(40, 180, 80, 100), 4.0f);
    dl->AddRect(ImVec2(targetX0, p0.y), ImVec2(targetX1, p1.y),
                IM_COL32(80, 255, 120, 220), 4.0f);

    // Current Wave Needle
    float needleX = p0.x + meterW * currentHarmonic;
    bool inZone = (currentHarmonic >= 0.58f && currentHarmonic <= 0.72f);
    ImU32 needleCol = inZone ? IM_COL32(255, 255, 100, 255) : IM_COL32(100, 200, 255, 255);
    dl->AddLine(ImVec2(needleX, p0.y), ImVec2(needleX, p1.y), needleCol, 3.5f);

    ImGui::Dummy(ImVec2(meterW, meterH + 10.0f));

    if (inZone) {
      ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.4f, 1.0f), ">>> %s <<<",
                         uiRu("РЕЗОНАНС ДОСТИГНУТ! ЖМИТЕ СИНХРОНИЗИРОВАТЬ",
                              "RESONANCE REACHED! PRESS SYNCHRONIZE"));
    } else {
      ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.8f, 0.8f), "%s: %.1f%%",
                         uiRu("Текущая фаза", "Current phase"), currentHarmonic * 100.0f);
    }

    ImGui::Spacing();
    if (ImGui::Button(uiRu("⚡ СИНХРОНИЗИРОВАТЬ МЫСЛЬ", "⚡ SYNCHRONIZE THOUGHT"),
                      ImVec2(meterW, 36.0f))) {
      if (inZone) {
        m_zettelkasten.synthesizeNote(m_mindSynthesizingId);
        saveZettelkastenFileNow();
        m_audio.playChime();
        Toast t;
        t.title = uiRu("МЕНТАЛЬНЫЙ СИНТЕЗ", "MENTAL SYNTHESIS");
        t.desc = uiRu("Мысль успешно зафиксирована в нейросети!",
                      "Thought successfully crystallized in the neural matrix!");
        t.time = static_cast<float>(glfwGetTime());
        m_toasts.push_back(t);
        m_mindMiniGameActive = false;
      } else {
        m_audio.playBlip();
      }
    }

    if (ImGui::Button(uiRu("Отмена", "Cancel"), ImVec2(meterW, 24.0f))) {
      m_mindMiniGameActive = false;
    }
  }
  ImGui::End();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(2);
  if (fontPushed) ImGui::PopFont();
}

void AppGL::drawCreateCustomNoteModal() {
  const bool fontPushed = modernPushFont();
  ImGuiIO& io = ImGui::GetIO();
  ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
                          ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(520.0f, 380.0f), ImGuiCond_Appearing);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.02f, 0.03f, 0.05f, 0.98f));
  ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.35f, 0.80f, 0.65f, 0.85f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.0f);

  if (ImGui::Begin(uiRu("✦ Новая мысль пилота · Astro-Zettelkasten",
                        "✦ New Pilot Thought · Astro-Zettelkasten"),
                   &m_createNoteModalOpen)) {
    ImGui::TextColored(ImVec4(0.4f, 0.95f, 0.7f, 1.0f), "%s",
                       uiRu("ЗАПИСЬ В БОРТОВОЙ ДНЕВНИК ВТОРОГО МОЗГА",
                            "ENTRY IN THE SECOND BRAIN LOGBOOK"));
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::Text("%s:", uiRu("Заголовок мысли", "Thought Title"));
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##NoteTitle", uiRu("Например: Гипотеза о сингулярности Sgr A*",
                                                "e.g.: Sgr A* Singularity Hypothesis"),
                             m_newNoteTitle, IM_ARRAYSIZE(m_newNoteTitle));

    ImGui::Spacing();
    ImGui::Text("%s:", uiRu("Категория (тег)", "Category (Tag)"));
    const char* catNamesRu[5] = {"Гипотеза", "Наблюдение", "Маяк", "Теория", "Память"};
    const char* catNamesEn[5] = {"Hypothesis", "Observation", "Beacon", "Theory", "Memory"};
    for (int ci = 0; ci < 5; ++ci) {
      if (ci > 0) ImGui::SameLine();
      bool isSel = (m_newNoteCategory == ci);
      if (isSel) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.65f, 0.50f, 0.95f));
      if (ImGui::SmallButton(uiRu(catNamesRu[ci], catNamesEn[ci]))) {
        m_newNoteCategory = ci;
      }
      if (isSel) ImGui::PopStyleColor();
    }

    ImGui::Spacing();
    ImGui::Text("%s:", uiRu("Текст размышления (поддерживает [[ссылки]]):",
                            "Thought Reflection (supports [[wikilinks]]):"));
    ImGui::InputTextMultiline("##NoteText", m_newNoteText, IM_ARRAYSIZE(m_newNoteText),
                              ImVec2(-1.0f, 110.0f));

    ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.8f, 0.8f), "%s",
                       uiRu("Подсказка: используйте [[sol]], [[sgra]] или [[id_заметки]] для создания ссылок.",
                            "Tip: use [[sol]], [[sgra]], or [[note_id]] to create wikilinks."));

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    if (ImGui::Button(uiRu("✔ Записать мысль в граф", "✔ Add Thought to Graph"), ImVec2(230.0f, 32.0f))) {
      if (m_newNoteTitle[0] != '\0') {
        const char* chosenCat = catNamesRu[std::clamp(m_newNoteCategory, 0, 4)];
        float rx = static_cast<float>((std::rand() % 160) - 80);
        float ry = static_cast<float>((std::rand() % 120) - 60);
        m_zettelkasten.addCustomNote(m_newNoteTitle, m_newNoteText, chosenCat, rx, ry);
        saveZettelkastenFileNow();
        m_audio.playClick();
        m_newNoteTitle[0] = '\0';
        m_newNoteText[0] = '\0';
        m_createNoteModalOpen = false;
      }
    }
    ImGui::SameLine();
    if (ImGui::Button(uiRu("Отмена", "Cancel"), ImVec2(120.0f, 32.0f))) {
      m_createNoteModalOpen = false;
    }
  }
  ImGui::End();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(2);
  if (fontPushed) ImGui::PopFont();
}

void AppGL::drawCassetteDeckControls() {
  const bool fontPushed = modernPushFont();
  ImGui::SetNextWindowSize(ImVec2(420.0f, 260.0f), ImGuiCond_FirstUseEver);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.02f, 0.035f, 0.05f, 0.97f));
  ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.25f, 0.75f, 0.60f, 0.80f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);

  if (ImGui::Begin(uiRu("♬ Бортовой Кассетный Магнитофон (Cosmic Deck)",
                        "♬ Cosmic Ambient Cassette Deck"),
                   &m_cassetteDeckOpen)) {
    ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.70f, 1.0f), "♬ %s",
                       uiRu("АНАЛОГОВАЯ КАССЕТНАЯ ДЕКА КОКПИТА",
                            "ANALOG COCKPIT CASSETTE DECK"));
    ImGui::Separator();
    ImGui::Spacing();

    int curTape = m_audio.cassetteTape();
    const char* tapeTitlesRu[4] = {
      "Магнитофон выключен (Тишина)",
      "1. «Звуки Дома / Дождь над Сорбонной» (Paris Rain)",
      "2. «Пульс Космоса / Ритм Пульсара» (Pulsar Beat)",
      "3. «Эфир Пустоты / Резонанс Бездны» (Deep Space Void)"
    };
    const char* tapeTitlesEn[4] = {
      "Cassette Deck Off (Silence)",
      "1. «Sounds of Home / Paris Rain»",
      "2. «Cosmic Pulse / Pulsar Beat»",
      "3. «Deep Space Void / Ether Resonance»"
    };

    ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.35f, 1.0f), "%s: %s",
                       uiRu("Текущая кассета", "Current Tape"),
                       uiRu(tapeTitlesRu[curTape], tapeTitlesEn[curTape]));
    ImGui::Spacing();

    auto tapeBtn = [&](int id, const char* nameRu, const char* nameEn, const ImVec4& color) {
      bool active = (curTape == id);
      if (active) ImGui::PushStyleColor(ImGuiCol_Button, color);
      std::string label = (active ? "▶ " : "▷ ") + std::string(uiRu(nameRu, nameEn));
      if (ImGui::Button(label.c_str(), ImVec2(-1.0f, 28.0f))) {
        m_audio.setCassetteTape(id);
        m_audio.playClick();
      }
      if (active) ImGui::PopStyleColor();
    };

    tapeBtn(1, "Кассета 1: Звуки Дома (Парижский дождь + пианино)",
               "Tape 1: Sounds of Home (Paris Rain + Piano)", ImVec4(0.18f, 0.60f, 0.85f, 0.95f));
    tapeBtn(2, "Кассета 2: Пульс Космоса (Ритм пульсара 84 BPM)",
               "Tape 2: Cosmic Pulse (84 BPM Pulsar Beat)", ImVec4(0.85f, 0.60f, 0.15f, 0.95f));
    tapeBtn(3, "Кассета 3: Эфир Пустоты (4-голосный космический дрон)",
               "Tape 3: Deep Space Void (4-Voice Cosmic Drone)", ImVec4(0.65f, 0.35f, 0.90f, 0.95f));

    ImGui::Spacing();
    if (ImGui::Button(uiRu("■ Остановить воспроизведение / Извлечь",
                           "■ Stop Playback / Eject Tape"), ImVec2(-1.0f, 26.0f))) {
      m_audio.setCassetteTape(0);
      m_audio.playClick();
    }

    ImGui::Spacing();
    ImGui::Separator();
    float cVol = m_audio.cassetteVolume();
    ImGui::Text("%s:", uiRu("Громкость магнитофона", "Tape Volume"));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(180.0f);
    if (ImGui::SliderFloat("##TapeVol", &cVol, 0.0f, 1.0f, "%.2f")) {
      m_audio.setCassetteVolume(cVol);
    }
  }
  ImGui::End();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(2);
  if (fontPushed) ImGui::PopFont();
}

void AppGL::triggerGrandSynthesisClimax() {
  m_audio.playEurekaChime();
  RadioMessage msg;
  msg.id = "radio_grand_synthesis";
  msg.callsignRu = "Д-р Елена Ростова";
  msg.callsignEn = "Dr. Elena Rostova";
  msg.textRu = "Егорка! Все четыре потока мысли сошлись воедино: Солнце, Стазис, Эдем и Мультивселенная! "
               "Мы держим в руках саму ткань судьбы — соверши решающий выбор!";
  msg.textEn = "Egorka! All four streams of thought have converged: Solar, Stasis, Eden, and Multiverse! "
               "We hold the destiny of the cosmos in our hands — make your final choice!";
  msg.durationSec = 8.0;
  m_bridgeComms.queueMessage(msg, glfwGetTime());
  m_finaleChoiceOpen = true;
  m_zettelkastenOpen = false;
}


}  // namespace astro
