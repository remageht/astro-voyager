#include "AppGL.h"

#include "GLCompat.h"
#include <GLFW/glfw3.h>
#include "AppUiHelpers.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <stb_image.h>

#include "LaunchDiagnostics.h"
#include "ObjModel.h"
#include "Shader.h"
#include "Version.h"

namespace astro {
using detail::fuzzyMatch;
using detail::kPowerDownSeconds;
using detail::keyNameForCode;

// Время показа подсказок клавиш hero (секунды в главном меню): сбрасывается
// при открытии меню из полёта (AppGL.cpp) и при уходе на подстраницы.
float g_heroKeyElapsed = 0.0f;

namespace {

// Палитра «тихой обсерватории»: фон уступает живому Kerr/кораблю, акцент только для действия.
namespace menuui {
const ImVec4 kAccent(0.435f, 0.827f, 0.910f, 1.0f);
const ImVec4 kAccentDim(0.28f, 0.58f, 0.70f, 1.0f);
const ImVec4 kText(0.940f, 0.972f, 0.990f, 1.0f);
const ImVec4 kTextDim(0.720f, 0.790f, 0.850f, 1.0f);
const ImVec4 kTextMute(0.710f, 0.790f, 0.850f, 1.0f);
const ImU32 kNavBorder = IM_COL32(45, 72, 92, 150);
const ImU32 kNavBg = IM_COL32(8, 16, 26, 220);
const ImU32 kNavPrimaryBorder = IM_COL32(111, 211, 232, 210);
const ImU32 kNavPrimaryBg = IM_COL32(13, 30, 44, 240);
const ImU32 kLed = IM_COL32(111, 211, 232, 255);
const ImU32 kAccentU32 = IM_COL32(111, 211, 232, 255);
const ImU32 kRuleU32 = IM_COL32(36, 59, 74, 150);
const ImU32 kActionHoverBg = IM_COL32(15, 31, 45, 235);
const ImU32 kActionPressedBg = IM_COL32(22, 48, 65, 245);
const ImU32 kActionPrimaryHoverBg = IM_COL32(20, 52, 70, 245);
const ImU32 kActionText = IM_COL32(214, 228, 238, 255);
const ImU32 kActionSubtitle = IM_COL32(176, 198, 214, 255);
const ImU32 kRailBg = IM_COL32(5, 9, 14, 255);
const ImU32 kRailLine = IM_COL32(35, 55, 68, 180);
const ImU32 kPrimaryFill = IM_COL32(111, 211, 232, 255);
const ImU32 kPrimaryHoverFill = IM_COL32(145, 225, 244, 255);
const ImU32 kPrimaryPressedFill = IM_COL32(80, 180, 210, 255);
const ImU32 kPrimaryText = IM_COL32(5, 15, 22, 255);
const ImU32 kPrimarySubtitle = IM_COL32(20, 55, 70, 240);
const ImU32 kRowHoverBg = IM_COL32(14, 25, 36, 235);
const ImU32 kRowPressedBg = IM_COL32(20, 38, 52, 245);
const ImU32 kBrass = IM_COL32(199, 165, 106, 255);
const ImU32 kBrassDim = IM_COL32(170, 140, 92, 235);
const ImVec4 kBrassLabel(0.780f, 0.650f, 0.430f, 1.0f);

// v5.2.0: стеклянные панели, тонкие hairline-линии и статусные цвета.
// Бирюза остаётся цветом действия, латунь — цветом маршрута и «лорных» подписей.
const ImU32 kPanelBg = IM_COL32(9, 16, 25, 210);
const ImU32 kPanelBgSolid = IM_COL32(9, 16, 25, 245);
const ImU32 kPanelBorder = IM_COL32(120, 160, 180, 62);
const ImU32 kHairline = IM_COL32(255, 255, 255, 30);
const ImU32 kAccentSoft = IM_COL32(111, 211, 232, 28);
const ImU32 kAccentBorder = IM_COL32(111, 211, 232, 150);
const ImU32 kAccentText = IM_COL32(214, 245, 252, 255);
const ImU32 kSuccess = IM_COL32(123, 216, 143, 255);
const ImU32 kWarning = IM_COL32(224, 179, 106, 255);
const ImU32 kDanger = IM_COL32(224, 122, 106, 255);
const ImU32 kKeycapBg = IM_COL32(12, 20, 30, 255);
const ImU32 kKeycapBorder = IM_COL32(45, 72, 92, 220);
inline ImU32 accentAlpha(int a) {
  return (kAccentU32 & 0x00FFFFFFu) | (static_cast<ImU32>(a) << 24);
}
inline ImU32 alphaOf(ImU32 col, int a) {
  return (col & 0x00FFFFFFu) | (static_cast<ImU32>(a) << 24);
}
}  // namespace menuui

float drawTrackedText(ImDrawList* dl, ImFont* font, float size, ImVec2 p,
                      ImU32 col, const char* text, float tracking) {
  if (!font) font = ImGui::GetFont();
  float x = p.x;
  const char* current = text;
  while (*current) {
    const char* next = current;
    unsigned int codepoint = static_cast<unsigned char>(*next++);
    if (codepoint >= 0xC0 && (codepoint & 0xE0) == 0xC0 && *next) {
      codepoint = ((codepoint & 0x1F) << 6) | (static_cast<unsigned char>(*next++) & 0x3F);
    } else if (codepoint >= 0xE0 && (codepoint & 0xF0) == 0xE0 && next[0] && next[1]) {
      codepoint = ((codepoint & 0x0F) << 12) |
                  ((static_cast<unsigned char>(next[0]) & 0x3F) << 6) |
                  (static_cast<unsigned char>(next[1]) & 0x3F);
      next += 2;
    }
    (void)codepoint;
    dl->AddText(font, size, ImVec2(x, p.y), col, current, next);
    x += font->CalcTextSizeA(size, FLT_MAX, 0.0f, current, next).x + tracking;
    current = next;
  }
  return x - p.x;
}

// Тонкий шеврон вправо; рисуется линиями, чтобы не зависеть от глифов шрифта.
void drawChevron(ImDrawList* dl, ImVec2 c, float s, ImU32 col, float th = 1.5f) {
  dl->AddLine(ImVec2(c.x - s * 0.32f, c.y - s * 0.5f),
              ImVec2(c.x + s * 0.32f, c.y), col, th);
  dl->AddLine(ImVec2(c.x + s * 0.32f, c.y),
              ImVec2(c.x - s * 0.32f, c.y + s * 0.5f), col, th);
}

// Текст в одну строку с обрезкой по ширине и многоточием на границе UTF-8:
// длинные названия станций/подписи не должны уезжать под шеврон или пилюлю.
void drawTextClipped(ImDrawList* dl, ImVec2 p, ImU32 col, const char* text, float maxW,
                     ImFont* fontOverride = nullptr, float sizeOverride = 0.0f) {
  if (!text || maxW <= 8.0f) return;
  ImFont* font = fontOverride ? fontOverride : ImGui::GetFont();
  const float size = sizeOverride > 0.0f ? sizeOverride : ImGui::GetFontSize();
  if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, text).x <= maxW) {
    dl->AddText(p, col, text);
    return;
  }
  const char* ellipsis = "...";
  const float ellW = font->CalcTextSizeA(size, FLT_MAX, 0.0f, ellipsis).x;
  int end = static_cast<int>(std::strlen(text));
  auto atBoundary = [&](int e) {
    while (e > 0 && (static_cast<unsigned char>(text[e]) & 0xC0) == 0x80) --e;
    return e;
  };
  end = atBoundary(end);
  while (end > 0) {
    if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, text, text + end).x + ellW <= maxW) break;
    end = atBoundary(end - 1);
  }
  const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text, text + end).x;
  dl->AddText(p, col, text, text + end);
  dl->AddText(ImVec2(p.x + w, p.y), col, ellipsis);
}

// Клавиша-подсказка: 20 px, стеклянная рамка, по центру.
void drawKeycap(ImDrawList* dl, ImVec2 p, const char* key, float alphaScale = 1.0f) {
  if (alphaScale <= 0.001f) return;
  const ImVec2 ts = ImGui::CalcTextSize(key);
  const float w = std::max(22.0f, ts.x + 10.0f);
  const float h = 20.0f;
  dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h),
                    menuui::alphaOf(menuui::kKeycapBg, static_cast<int>(255.0f * alphaScale)), 4.0f);
  dl->AddRect(p, ImVec2(p.x + w, p.y + h),
              menuui::alphaOf(menuui::kKeycapBorder, static_cast<int>(220.0f * alphaScale)), 4.0f, 0, 1.0f);
  dl->AddText(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f),
              menuui::alphaOf(ImGui::GetColorU32(menuui::kTextDim),
                              static_cast<int>(255.0f * alphaScale)), key);
}

// Keycap + подпись в одну строку. Возвращает суммарную ширину.
float drawKeyHint(const char* key, const char* label) {
  const ImVec2 p = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  drawKeycap(dl, p, key);
  const ImVec2 ts = ImGui::CalcTextSize(label);
  const float w = std::max(22.0f, ImGui::CalcTextSize(key).x + 10.0f);
  dl->AddText(ImVec2(p.x + w + 7.0f, p.y + (20.0f - ts.y) * 0.5f),
              ImGui::GetColorU32(menuui::kTextMute), label);
  const float total = w + 7.0f + ts.x;
  ImGui::Dummy(ImVec2(total, 20.0f));
  return total;
}

// Заголовок секции в главном меню: подпись + короткая волосяная линия
// фиксированной длины. Линия до края колонки превращала правый край рейла
// в гребёнку разной длины.
void drawSectionLabel(const char* label, float width) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 p = ImGui::GetCursorScreenPos();
  const float labelSize = ImGui::GetFontSize() * 1.25f;
  const float textW = drawTrackedText(dl, ImGui::GetFont(), labelSize, p,
                                      ImGui::GetColorU32(menuui::kTextDim), label, 1.4f);
  const float textH = ImGui::GetTextLineHeight() * 1.25f;
  const float lineY = p.y + textH * 0.55f;
  const float lineX = p.x + textW + 12.0f;
  dl->AddLine(ImVec2(lineX, lineY), ImVec2(lineX + 44.0f, lineY),
              menuui::accentAlpha(120), 1.0f);
  ImGui::Dummy(ImVec2(width, textH));
}

// Секция настроек: акцентный тик + заголовок + hairline.
void menuSection(ImFont* headingFont, const char* label) {
  ImGui::Dummy(ImVec2(0.0f, 10.0f));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 p = ImGui::GetCursorScreenPos();
  const float avail = ImGui::GetContentRegionAvail().x;
  if (headingFont) ImGui::PushFont(headingFont);
  const ImVec2 ts = ImGui::CalcTextSize(label);
  dl->AddRectFilled(ImVec2(p.x, p.y + 2.0f), ImVec2(p.x + 2.0f, p.y + ts.y - 1.0f),
                    menuui::kAccentU32, 1.0f);
  dl->AddText(ImVec2(p.x + 10.0f, p.y), ImGui::GetColorU32(menuui::kText), label);
  if (headingFont) ImGui::PopFont();
  const float lineX = p.x + 10.0f + ts.x + 12.0f;
  if (lineX < p.x + avail) {
    dl->AddLine(ImVec2(lineX, p.y + ts.y * 0.55f),
                ImVec2(p.x + avail, p.y + ts.y * 0.55f),
                menuui::kHairline, 1.0f);
  }
  ImGui::Dummy(ImVec2(0.0f, ts.y + 2.0f));
}

// Заголовок внутренней страницы: [ 02 ] НАСТРОЙКИ + подзаголовок + линия.
void pageHeading(ImFont* headingFont, const char* index, const char* title, const char* subtitle) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 p = ImGui::GetCursorScreenPos();
  const float avail = ImGui::GetContentRegionAvail().x;
  ImFont* font = headingFont ? headingFont : ImGui::GetFont();
  const float titleSize = ImGui::GetFontSize() * 1.38f;
  const ImVec2 tsz = font->CalcTextSizeA(titleSize, 10000.0f, 0.0f, title);
  const float indexW = ImGui::CalcTextSize(index).x;
  const float titleX = p.x + 10.0f + indexW + 12.0f;

  dl->AddRectFilled(ImVec2(p.x, p.y + 3.0f), ImVec2(p.x + 2.0f, p.y + 20.0f),
                    menuui::kAccentU32, 1.0f);
  dl->AddText(ImVec2(p.x + 10.0f, p.y + 6.0f), menuui::kAccentU32, index);
  drawTextClipped(dl, ImVec2(titleX, p.y - 2.0f),
                  ImGui::GetColorU32(menuui::kText), title,
                  avail - (titleX - p.x) - 4.0f, font, titleSize);

  const float blockH = std::max(tsz.y, ImGui::GetTextLineHeight());
  const float subY = p.y + blockH + 3.0f;
  drawTextClipped(dl, ImVec2(p.x, subY), ImGui::GetColorU32(menuui::kTextDim), subtitle, avail);
  const float lineY = subY + ImGui::GetTextLineHeight() + 4.0f;
  dl->AddLine(ImVec2(p.x, lineY), ImVec2(p.x + avail, lineY), menuui::kHairline, 1.0f);
  ImGui::Dummy(ImVec2(0.0f, blockH + ImGui::GetTextLineHeight() + 12.0f));
}

// Кнопка «назад»: шеврон, подпись и Esc-клавиша справа.
bool drawBackRow(const char* label) {
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  const float availW = ImGui::GetContentRegionAvail().x;
  const ImVec2 size(std::min(std::max(availW, 180.0f), 340.0f), 36.0f);
  const bool pressed = ImGui::InvisibleButton(label, size);
  const bool hovered = ImGui::IsItemHovered();
  const bool focused = ImGui::IsItemFocused();
  const bool held = ImGui::IsItemActive();
  const bool hot = hovered || focused || held;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 p1(p0.x + size.x, p0.y + size.y);
  if (held) {
    dl->AddRectFilled(p0, p1, menuui::kRowPressedBg, 4.0f);
  } else if (hovered || focused) {
    dl->AddRectFilled(p0, p1, menuui::kRowHoverBg, 4.0f);
  }
  dl->AddRect(p0, p1, hot ? menuui::kNavPrimaryBorder : menuui::kPanelBorder,
              4.0f, 0, 1.0f);
  if (focused) {
    dl->AddRect(ImVec2(p0.x - 2.0f, p0.y - 2.0f), ImVec2(p1.x + 2.0f, p1.y + 2.0f),
                menuui::alphaOf(menuui::kAccentU32, 200), 6.0f, 0, 1.5f);
  }
  const float cy = p0.y + size.y * 0.5f;
  const float shift = hot ? 2.0f : 0.0f;
  const ImU32 backCol = hot ? menuui::kAccentU32 : ImGui::GetColorU32(menuui::kTextMute);
  dl->AddLine(ImVec2(p0.x + 18.0f + shift, cy), ImVec2(p0.x + 11.0f + shift, cy), backCol, 1.4f);
  dl->AddLine(ImVec2(p0.x + 11.0f + shift, cy), ImVec2(p0.x + 15.0f + shift, cy - 4.0f), backCol, 1.4f);
  dl->AddLine(ImVec2(p0.x + 11.0f + shift, cy), ImVec2(p0.x + 15.0f + shift, cy + 4.0f), backCol, 1.4f);
  dl->AddText(ImVec2(p0.x + 28.0f + shift, p0.y + (size.y - ImGui::GetTextLineHeight()) * 0.5f),
              hot ? menuui::kAccentText : menuui::kActionText, label);
  const char* esc = "Esc";
  const ImVec2 es = ImGui::CalcTextSize(esc);
  const float kw = std::max(22.0f, es.x + 10.0f);
  drawKeycap(dl, ImVec2(p1.x - kw - 10.0f, p0.y + (size.y - 20.0f) * 0.5f), esc);
  return pressed;
}

// Mission-control action: стеклянный primary и тихие строки навигации.
bool drawMenuAction(const char* label, const ImVec2& size, bool primary = false,
                    const char* subtitle = nullptr, int* outHoverKind = nullptr,
                    const char* keyHint = nullptr, float keyHintAlpha = 1.0f) {
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  const ImVec2 p1(p0.x + size.x, p0.y + size.y);
  const bool pressed = ImGui::InvisibleButton(label, size);
  const bool hovered = ImGui::IsItemHovered();
  const bool held = ImGui::IsItemActive();
  const bool focused = ImGui::IsItemFocused();
  const float tAnim = static_cast<float>(ImGui::GetTime());
  const float pulse = 0.5f + 0.5f * std::sin(tAnim * 2.4f);
  // Плавный вход/выход hover-состояния (~100 мс): без этого рамка и заливка
  // прыгали в один кадр при наведении и уводе мыши.
  ImGuiStorage* storage = ImGui::GetStateStorage();
  const ImGuiID itemId = ImGui::GetItemID();
  float hot = storage ? storage->GetFloat(itemId, 0.0f) : 0.0f;
  const float hotTarget = (hovered || focused || held) ? 1.0f : 0.0f;
  hot += (hotTarget - hot) * std::clamp(ImGui::GetIO().DeltaTime * 10.0f, 0.0f, 1.0f);
  if (storage) storage->SetFloat(itemId, hot);
  if ((hovered || focused || held) && outHoverKind) {
    *outHoverKind = primary ? 1 : 2;
  }

  ImDrawList* dl = ImGui::GetWindowDrawList();
  if (primary) {
    const ImU32 fill = held ? menuui::alphaOf(menuui::kAccentU32, 88)
                            : menuui::alphaOf(
                                  menuui::kAccentU32,
                                  52 + static_cast<int>(hot * (8.0f + 14.0f * pulse)));
    const ImU32 border = menuui::alphaOf(menuui::kAccentU32,
                                          150 + static_cast<int>(105.0f * hot));
    dl->AddRectFilled(p0, p1, fill, 8.0f);
    dl->AddRect(p0, p1, border, 8.0f, 0, 1.0f);
    dl->AddRectFilled(ImVec2(p0.x, p0.y + 10.0f),
                      ImVec2(p0.x + 2.0f + 1.5f * pulse * hot, p1.y - 10.0f),
                      menuui::kAccentU32, 1.0f);
    if (focused) {
      // Клавиатурный фокус статичен и не пульсирует: его легко отличить от hover.
      dl->AddRect(ImVec2(p0.x - 3.0f, p0.y - 3.0f), ImVec2(p1.x + 3.0f, p1.y + 3.0f),
                  menuui::alphaOf(menuui::kAccentU32, 205), 10.0f, 0, 1.5f);
    }
    if (held) {
      dl->AddRect(ImVec2(p0.x + 2.0f, p0.y + 2.0f), ImVec2(p1.x - 2.0f, p1.y - 2.0f),
                  menuui::alphaOf(menuui::kAccentU32, 55), 6.0f, 0, 1.0f);
    }
    if (hot > 0.35f) {
      const float band = 46.0f;
      const float sx = std::fmod(tAnim * 96.0f, size.x + band * 2.0f) - band;
      const float bx0 = std::max(p0.x, p0.x + sx);
      const float bx1 = std::min(p1.x, p0.x + sx + band);
      if (bx1 > bx0) {
        const ImU32 bandCol = menuui::alphaOf(menuui::kAccentU32,
                                               static_cast<int>(20.0f * hot));
        dl->AddRectFilledMultiColor(
            ImVec2(bx0, p0.y + 4.0f), ImVec2(bx1, p1.y - 4.0f),
            0, bandCol, bandCol, 0);
      }
    }

    const float textX = p0.x + 18.0f + 3.0f * hot;
    const ImVec2 tsz = ImGui::CalcTextSize(label);
    const ImVec2 ssz = subtitle ? ImGui::CalcTextSize(subtitle) : ImVec2(0.0f, 0.0f);
    const float totalH = tsz.y + (subtitle ? 4.0f + ssz.y : 0.0f);
    const float textY = p0.y + (size.y - totalH) * 0.5f;
    drawTextClipped(dl, ImVec2(textX, textY), menuui::kAccentText, label,
                    size.x - (textX - p0.x) - 44.0f);
    if (subtitle) {
      drawTextClipped(dl, ImVec2(textX, textY + tsz.y + 4.0f), menuui::kActionSubtitle,
                      subtitle, size.x - (textX - p0.x) - 44.0f);
    }
    drawChevron(dl, ImVec2(p1.x - 18.0f + 3.0f * hot, p0.y + size.y * 0.5f),
                10.0f, menuui::kAccentU32, 1.6f);
  } else {
    // В покое — без коробки и рамки: только тикет слева и текст. Тяжёлые
    // панели вокруг каждой строки дизайнер счёл устаревшими и перегруженными;
    // кликабельность держат крупный шрифт, кейкап, шеврон и hover-подложка.
    if (held || hot > 0.02f) {
      const ImU32 rowFill = held ? menuui::kRowPressedBg
                                 : menuui::alphaOf(menuui::kRowHoverBg,
                                                   static_cast<int>(235.0f * hot));
      dl->AddRectFilled(p0, p1, rowFill, 8.0f);
      dl->AddRectFilled(ImVec2(p0.x, p0.y + 9.0f),
                        ImVec2(p0.x + 2.0f + 1.0f * pulse * hot, p1.y - 9.0f),
                        menuui::alphaOf(menuui::kAccentU32,
                                        static_cast<int>(245.0f * std::max(hot, held ? 1.0f : 0.0f))), 1.0f);
      if (!held && hot > 0.35f) {
        const float band = 38.0f;
        const float sx = std::fmod(tAnim * 74.0f, size.x + band * 2.0f) - band;
        const float bx0 = std::max(p0.x, p0.x + sx);
        const float bx1 = std::min(p1.x, p0.x + sx + band);
        if (bx1 > bx0) {
          const ImU32 bandCol = menuui::alphaOf(menuui::kAccentU32,
                                                 static_cast<int>(13.0f * hot));
          dl->AddRectFilledMultiColor(
              ImVec2(bx0, p0.y + 6.0f), ImVec2(bx1, p1.y - 6.0f),
              0, bandCol, bandCol, 0);
        }
      }
    }
    if (!held && hot <= 0.02f) {
      dl->AddRectFilled(ImVec2(p0.x, p0.y + 9.0f), ImVec2(p0.x + 3.0f, p1.y - 9.0f),
                        menuui::alphaOf(menuui::kAccentU32, 110), 1.5f);
    }
    if (focused) {
      // Статичная внешняя рамка: фокус с клавиатуры не должен пульсировать.
      dl->AddRect(ImVec2(p0.x - 2.0f, p0.y - 2.0f), ImVec2(p1.x + 2.0f, p1.y + 2.0f),
                  menuui::alphaOf(menuui::kAccentU32, 220), 8.0f, 0, 1.5f);
    }
    const float textX = p0.x + 16.0f + 3.0f * hot;
    const ImVec2 tsz = ImGui::CalcTextSize(label);
    const ImVec2 ssz = subtitle ? ImGui::CalcTextSize(subtitle) : ImVec2(0.0f, 0.0f);
    const float totalH = tsz.y + (subtitle ? 3.0f + ssz.y : 0.0f);
    const float textY = p0.y + (size.y - totalH) * 0.5f;
    drawTextClipped(dl, ImVec2(textX, textY),
                    hot > 0.5f ? menuui::kAccentText : ImGui::GetColorU32(menuui::kText), label,
                    size.x - (textX - p0.x) - 44.0f);
    if (subtitle) {
      dl->AddText(ImVec2(textX, textY + tsz.y + 3.0f),
                  IM_COL32(176, 198, 214, 220), subtitle);
    }
    drawChevron(dl, ImVec2(p1.x - 16.0f + 3.0f * hot, p0.y + size.y * 0.5f), 8.0f,
                menuui::alphaOf(menuui::kAccentU32,
                                static_cast<int>(70.0f + 150.0f * hot)), 1.2f);
    if (keyHint) {
      const ImVec2 ks = ImGui::CalcTextSize(keyHint);
      const float kw = std::max(22.0f, ks.x + 10.0f);
      const float kx = p1.x - 34.0f - kw - 8.0f;
      // После затухания подсказок (hero) клавиша всё равно видна у строки
      // под курсором/фокусом: намерение выражено — подсказка уместна локально.
      const float kha = std::max(keyHintAlpha, hot * 0.85f);
      if (kx > textX + tsz.x + 8.0f) {
        drawKeycap(dl, ImVec2(kx, p0.y + (size.y - 20.0f) * 0.5f), keyHint, kha);
      }
    }
  }

  return pressed;
}

// Сегментная шкала подсистем
void drawTacticalSegmentedBar(const char* label, float fraction, int numSegments, ImU32 filledCol, ImU32 emptyCol, const ImVec2& size) {
  (void)label;
  ImVec2 pos = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImGui::Dummy(size);

  float segWidth = (size.x - (numSegments - 1) * 2.0f) / static_cast<float>(numSegments);
  int filled = static_cast<int>(fraction * numSegments + 0.5f);

  for (int i = 0; i < numSegments; ++i) {
    float x0 = pos.x + static_cast<float>(i) * (segWidth + 2.0f);
    float x1 = x0 + segWidth;
    ImVec2 minP(x0, pos.y);
    ImVec2 maxP(x1, pos.y + size.y);

    if (i < filled) {
      dl->AddRectFilled(minP, maxP, filledCol, 1.0f);
    } else {
      dl->AddRectFilled(minP, maxP, emptyCol, 1.0f);
    }
  }
}

// 360-градусный процедурный интерактивный радар сектора с анимацией захвата цели
void drawTacticalRadarWidget(ImDrawList* dl, const ImVec2& center, float radius, float time, std::string& selectedId, bool deepRadar, float lockTimer) {
  // Фоновый диск радара
  dl->AddCircleFilled(center, radius, IM_COL32(4, 18, 16, 200), 48);
  dl->AddCircle(center, radius, IM_COL32(16, 185, 129, 140), 48, 1.5f);

  // Концентрические кольца дальности
  dl->AddCircle(center, radius * 0.66f, IM_COL32(16, 185, 129, 60), 36, 1.0f);
  dl->AddCircle(center, radius * 0.33f, IM_COL32(16, 185, 129, 45), 24, 1.0f);

  // Координатные оси перекрестия
  dl->AddLine(ImVec2(center.x - radius, center.y), ImVec2(center.x + radius, center.y), IM_COL32(16, 185, 129, 50), 1.0f);
  dl->AddLine(ImVec2(center.x, center.y - radius), ImVec2(center.x, center.y + radius), IM_COL32(16, 185, 129, 50), 1.0f);

  // Вращающийся сканирующий луч радара (скорость зависит от тумблера)
  float sweepSpeed = deepRadar ? 1.4f : 2.6f;
  float angle = time * sweepSpeed;
  ImVec2 sweepEnd(center.x + std::cos(angle) * radius, center.y + std::sin(angle) * radius);
  dl->AddLine(center, sweepEnd, IM_COL32(52, 211, 153, 230), 1.8f);

  // Сектор угасающего свечения за лучом
  for (int s = 1; s <= 4; ++s) {
    float trailAngle = angle - static_cast<float>(s) * 0.08f;
    ImVec2 trailEnd(center.x + std::cos(trailAngle) * radius, center.y + std::sin(trailAngle) * radius);
    int alpha = 140 - s * 30;
    dl->AddLine(center, trailEnd, IM_COL32(16, 185, 129, alpha), 1.2f);
  }

  // Центральный маркер корабля Егорки (Astro-Voyager)
  dl->AddCircleFilled(center, 3.5f, IM_COL32(245, 158, 11, 255));
  dl->AddCircle(center, 5.5f, IM_COL32(251, 191, 36, 200), 16, 1.0f);

  // Интерактивные цели
  struct RadarTarget {
    const char* id;
    const char* label;
    ImVec2 offsetNorm;
    ImU32 col;
    float dotR;
  };

  const RadarTarget targets[] = {
      {"sol", "SOL", ImVec2(-0.45f, -0.28f), IM_COL32(251, 191, 36, 230), 3.5f},
      {"iss", "ISS", ImVec2(-0.35f, -0.18f), IM_COL32(56, 189, 248, 230), 2.5f},
      {"m13", "M13", ImVec2(0.52f, 0.35f), IM_COL32(167, 139, 250, 230), 3.0f},
      {"sgra", "SGR A*", ImVec2(0.18f, -0.58f), IM_COL32(236, 72, 153, 240), 4.0f},
      {"m31", "M31", ImVec2(-0.55f, 0.48f), IM_COL32(96, 165, 250, 230), 3.0f},
      {"m87", "M87", ImVec2(0.65f, -0.28f), IM_COL32(251, 146, 60, 230), 3.5f}
  };

  ImVec2 mousePos = ImGui::GetIO().MousePos;
  bool mouseClicked = ImGui::IsMouseClicked(0);

  for (const auto& t : targets) {
    ImVec2 pos(center.x + t.offsetNorm.x * radius, center.y + t.offsetNorm.y * radius);
    bool isSelected = (selectedId == t.id);

    // Hit-тест мыши для клика по радару
    float distToMouse = std::hypot(mousePos.x - pos.x, mousePos.y - pos.y);
    bool isHovered = (distToMouse < 14.0f);

    if (isHovered && mouseClicked) {
      selectedId = t.id;
      isSelected = true;
    }

    // Отрисовка маркера
    dl->AddCircleFilled(pos, t.dotR, t.col);
    dl->AddText(ImVec2(pos.x + 6.0f, pos.y - 7.0f), isHovered ? IM_COL32(255, 255, 255, 255) : t.col, t.label);

    // Рамка захвата цели (Target Lock) с анимированными угловыми скобками и вращением
    if (isSelected) {
      float tLock = std::min(lockTimer * 3.5f, 1.0f);
      float scaleFactor = 1.0f + 1.2f * (1.0f - tLock);
      float baseR = 9.5f;
      float lockR = baseR * scaleFactor + 1.2f * std::sin(time * 6.0f);

      const float bracketLen = 5.0f;
      float rotAngle = (1.0f - tLock) * 1.57f;
      auto rotatePoint = [&](float rx, float ry) -> ImVec2 {
        float cosA = std::cos(rotAngle);
        float sinA = std::sin(rotAngle);
        return ImVec2(pos.x + rx * cosA - ry * sinA, pos.y + rx * sinA + ry * cosA);
      };

      dl->AddLine(rotatePoint(-lockR, -lockR), rotatePoint(-lockR + bracketLen, -lockR), IM_COL32(251, 191, 36, 255), 1.8f);
      dl->AddLine(rotatePoint(-lockR, -lockR), rotatePoint(-lockR, -lockR + bracketLen), IM_COL32(251, 191, 36, 255), 1.8f);

      dl->AddLine(rotatePoint(lockR, -lockR), rotatePoint(lockR - bracketLen, -lockR), IM_COL32(251, 191, 36, 255), 1.8f);
      dl->AddLine(rotatePoint(lockR, -lockR), rotatePoint(lockR, -lockR + bracketLen), IM_COL32(251, 191, 36, 255), 1.8f);

      dl->AddLine(rotatePoint(-lockR, lockR), rotatePoint(-lockR + bracketLen, lockR), IM_COL32(251, 191, 36, 255), 1.8f);
      dl->AddLine(rotatePoint(-lockR, lockR), rotatePoint(-lockR, lockR - bracketLen), IM_COL32(251, 191, 36, 255), 1.8f);

      dl->AddLine(rotatePoint(lockR, lockR), rotatePoint(lockR - bracketLen, lockR), IM_COL32(251, 191, 36, 255), 1.8f);
      dl->AddLine(rotatePoint(lockR, lockR), rotatePoint(lockR, lockR - bracketLen), IM_COL32(251, 191, 36, 255), 1.8f);

      dl->AddCircle(pos, lockR * 0.75f, IM_COL32(251, 191, 36, static_cast<int>(140.0f * tLock)), 24, 1.0f);
    }
  }
}

// Физический анимированный тумблер с металлической фаской и LED-свечением
bool drawAnimatedTactileToggle(const char* label, bool& state, float& animPos, float dt,
                               ImU32 activeLedCol) {
  float targetPos = state ? 1.0f : 0.0f;
  animPos += (targetPos - animPos) * std::min(dt * 16.0f, 1.0f);

  ImVec2 p0 = ImGui::GetCursorScreenPos();
  const ImVec2 size(110.0f, 24.0f);
  ImVec2 p1(p0.x + size.x, p0.y + size.y);

  bool pressed = ImGui::InvisibleButton(label, size);
  bool hovered = ImGui::IsItemHovered();
  if (pressed) {
    state = !state;
  }

  ImDrawList* dl = ImGui::GetWindowDrawList();

  // Внешний паз
  dl->AddRectFilled(p0, p1, IM_COL32(10, 14, 18, 230), 4.0f);
  dl->AddRect(p0, p1, hovered ? IM_COL32(200, 215, 225, 200) : IM_COL32(60, 72, 82, 160), 4.0f, 0, 1.0f);

  // Светодиод
  ImVec2 ledPos(p0.x + 9.0f, p0.y + size.y * 0.5f);
  if (animPos > 0.05f) {
    float glowR = 5.5f + 2.0f * animPos;
    ImU32 glowCol = (activeLedCol & 0x00FFFFFF) | (static_cast<ImU32>(100.0f * animPos) << 24);
    dl->AddCircleFilled(ledPos, glowR, glowCol);
    dl->AddCircleFilled(ledPos, 3.0f, activeLedCol);
  } else {
    dl->AddCircleFilled(ledPos, 2.5f, IM_COL32(35, 40, 45, 255));
  }

  // Текст
  ImVec2 textPos(p0.x + 18.0f, p0.y + 4.5f);
  dl->AddText(textPos, state ? IM_COL32(240, 245, 250, 255) : IM_COL32(130, 140, 150, 200), label);

  // Слот ползунка справа
  const float slotW = 28.0f;
  const float slotH = 12.0f;
  ImVec2 slotMin(p1.x - slotW - 5.0f, p0.y + (size.y - slotH) * 0.5f);
  ImVec2 slotMax(slotMin.x + slotW, slotMin.y + slotH);
  dl->AddRectFilled(slotMin, slotMax, IM_COL32(5, 7, 9, 255), 5.0f);
  dl->AddRect(slotMin, slotMax, IM_COL32(35, 42, 50, 180), 5.0f, 0, 1.0f);

  // Металлическая ручка тумблера
  const float knobW = 12.0f;
  float knobX = slotMin.x + animPos * (slotW - knobW);
  ImVec2 knobMin(knobX, slotMin.y - 1.0f);
  ImVec2 knobMax(knobX + knobW, slotMax.y + 1.0f);

  ImU32 knobCol = state ? IM_COL32(215, 225, 235, 255) : IM_COL32(130, 140, 150, 255);
  dl->AddRectFilled(knobMin, knobMax, knobCol, 3.0f);
  dl->AddRect(knobMin, knobMax, IM_COL32(255, 255, 255, 140), 3.0f, 0, 1.0f);
  dl->AddLine(ImVec2(knobMin.x + knobW * 0.5f, knobMin.y + 2.5f),
              ImVec2(knobMin.x + knobW * 0.5f, knobMax.y - 2.5f),
              IM_COL32(50, 60, 70, 200), 1.0f);

  return pressed;
}

// CRT Анимация включения (раскрытие апертуры)
void drawCrtBootSequence(ImDrawList* dl, ImVec2 pos, ImVec2 size, float t) {
  ImVec2 center(pos.x + size.x * 0.5f, pos.y + size.y * 0.5f);
  if (t < 0.06f) {
    float k = t / 0.06f;
    float halfW = (size.x * 0.5f) * k;
    float beamH = 2.5f;
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(0, 0, 0, 255));
    dl->AddRectFilled(ImVec2(center.x - halfW, center.y - beamH),
                      ImVec2(center.x + halfW, center.y + beamH),
                      IM_COL32(255, 255, 255, 255), 2.0f);
    dl->AddRectFilled(ImVec2(center.x - halfW, center.y - beamH * 3.0f),
                      ImVec2(center.x + halfW, center.y + beamH * 3.0f),
                      IM_COL32(56, 189, 248, 140), 4.0f);
  } else if (t < 0.15f) {
    float k = (t - 0.06f) / 0.09f;
    float easeK = 1.0f - std::pow(1.0f - k, 3.0f);
    float halfH = (size.y * 0.5f) * easeK;

    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, center.y - halfH), IM_COL32(0, 0, 0, 255));
    dl->AddRectFilled(ImVec2(pos.x, center.y + halfH), ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(0, 0, 0, 255));

    dl->AddLine(ImVec2(pos.x, center.y - halfH), ImVec2(pos.x + size.x, center.y - halfH), IM_COL32(255, 255, 255, 220), 2.0f);
    dl->AddLine(ImVec2(pos.x, center.y + halfH), ImVec2(pos.x + size.x, center.y + halfH), IM_COL32(255, 255, 255, 220), 2.0f);

    int alpha = static_cast<int>(110.0f * (1.0f - k));
    dl->AddRectFilled(ImVec2(pos.x, center.y - halfH), ImVec2(pos.x + size.x, center.y + halfH),
                      IM_COL32(56, 189, 248, alpha));
  } else if (t < 0.19f) {
    float k = (t - 0.15f) / 0.04f;
    int alpha = static_cast<int>(50.0f * (1.0f - k));
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(255, 255, 255, alpha));
  }
}

// CRT Анимация выключения (схлопывание луча)
void drawCrtShutdownSequence(ImDrawList* dl, ImVec2 pos, ImVec2 size, float t) {
  ImVec2 center(pos.x + size.x * 0.5f, pos.y + size.y * 0.5f);
  if (t < 0.06f) {
    float k = t / 0.06f;
    float halfH = (size.y * 0.5f) * (1.0f - k);
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, center.y - halfH), IM_COL32(0, 0, 0, 255));
    dl->AddRectFilled(ImVec2(pos.x, center.y + halfH), ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(0, 0, 0, 255));
    dl->AddLine(ImVec2(pos.x, center.y - halfH), ImVec2(pos.x + size.x, center.y - halfH), IM_COL32(255, 255, 255, 255), 2.0f);
    dl->AddLine(ImVec2(pos.x, center.y + halfH), ImVec2(pos.x + size.x, center.y + halfH), IM_COL32(255, 255, 255, 255), 2.0f);
  } else {
    float k = (t - 0.06f) / 0.03f;
    float halfW = (size.x * 0.5f) * (1.0f - k);
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(0, 0, 0, 255));
    if (halfW > 1.0f) {
      dl->AddRectFilled(ImVec2(center.x - halfW, center.y - 2.0f),
                        ImVec2(center.x + halfW, center.y + 2.0f),
                        IM_COL32(255, 255, 255, 255));
    }
  }
}

// CRT Микро-глитч при переключении страниц
void drawCrtPageGlitch(ImDrawList* dl, ImVec2 pos, ImVec2 size, float t) {
  if (t >= 0.10f) return;
  float k = 1.0f - (t / 0.10f);
  for (int i = 0; i < 3; ++i) {
    float bandY = pos.y + size.y * (0.18f + 0.28f * i + 0.08f * std::sin(t * 35.0f + i));
    float bandH = 10.0f + 6.0f * k;
    int alpha = static_cast<int>(50.0f * k);
    dl->AddRectFilled(ImVec2(pos.x, bandY), ImVec2(pos.x + size.x, bandY + bandH),
                      IM_COL32(56, 189, 248, alpha));
    dl->AddLine(ImVec2(pos.x, bandY), ImVec2(pos.x + size.x, bandY),
                IM_COL32(255, 255, 255, static_cast<int>(110.0f * k)), 1.0f);
  }
}

// Кинематографичное выключение: питание садится, кадр схлопывается в щель,
// щель становится лучом и гаснет точкой. Медленнее и спокойнее CRT-shutdown,
// в акцентном цвете меню, чтобы не спорить с интерфейсом.
void drawPowerDownSequence(ImDrawList* dl, ImVec2 pos, ImVec2 size, float t) {
  const ImVec2 center(pos.x + size.x * 0.5f, pos.y + size.y * 0.5f);
  const ImU32 ink = IM_COL32(0, 0, 0, 255);
  if (t < 0.30f) {
    const float k = t / 0.30f;
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                      IM_COL32(0, 0, 0, static_cast<int>(150.0f * k)));
    const float sweepY = pos.y + size.y * k;
    dl->AddLine(ImVec2(pos.x, sweepY), ImVec2(pos.x + size.x, sweepY),
                menuui::accentAlpha(static_cast<int>(64.0f * (1.0f - k))), 1.0f);
    return;
  }
  if (t < 0.72f) {
    const float k = (t - 0.30f) / 0.42f;
    const float ease = k * k * (3.0f - 2.0f * k);
    const float halfH = std::max(3.0f, (size.y * 0.5f) * (1.0f - ease));
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, center.y - halfH), ink);
    dl->AddRectFilled(ImVec2(pos.x, center.y + halfH),
                      ImVec2(pos.x + size.x, pos.y + size.y), ink);
    const ImU32 edge =
        menuui::alphaOf(menuui::kAccentU32, 120 + static_cast<int>(135.0f * ease));
    dl->AddLine(ImVec2(pos.x, center.y - halfH), ImVec2(pos.x + size.x, center.y - halfH), edge, 1.0f);
    dl->AddLine(ImVec2(pos.x, center.y + halfH), ImVec2(pos.x + size.x, center.y + halfH), edge, 1.0f);
    return;
  }
  dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), ink);
  if (t < 0.96f) {
    const float k = (t - 0.72f) / 0.24f;
    const float halfW = (size.x * 0.5f) * (1.0f - k * k);
    if (halfW > 1.0f) {
      dl->AddRectFilled(ImVec2(center.x - halfW, center.y - 5.0f),
                        ImVec2(center.x + halfW, center.y + 5.0f),
                        menuui::accentAlpha(70));
      dl->AddRectFilled(ImVec2(center.x - halfW, center.y - 1.5f),
                        ImVec2(center.x + halfW, center.y + 1.5f),
                        IM_COL32(226, 250, 255, 255));
    }
    return;
  }
  const float k = std::min(1.0f, (t - 0.96f) / (kPowerDownSeconds - 0.96f));
  const float r = 5.0f * (1.0f - k) + 0.6f;
  const int a = static_cast<int>(255.0f * (1.0f - k));
  dl->AddCircleFilled(center, r * 3.2f, menuui::accentAlpha(a / 5));
  dl->AddCircleFilled(center, r * 1.7f, menuui::accentAlpha(a / 2));
  dl->AddCircleFilled(center, r, IM_COL32(236, 252, 255, a));
}

// Глиф питания: разомкнутая дуга со штрихом. Линии, а не глиф шрифта —
// иначе разойдётся с локалью и с набором кириллических юникодов.
void drawPowerGlyph(ImDrawList* dl, ImVec2 c, float r, ImU32 col) {
  const float gap = 0.42f;
  const float arc = 6.2831853f - 2.0f * gap;
  const int segs = 16;
  for (int i = 0; i < segs; ++i) {
    const float a0 = -1.5707963f + gap + arc * i / segs;
    const float a1 = -1.5707963f + gap + arc * (i + 1) / segs;
    dl->AddLine(ImVec2(c.x + std::cos(a0) * r, c.y + std::sin(a0) * r),
                ImVec2(c.x + std::cos(a1) * r, c.y + std::sin(a1) * r), col, 1.4f);
  }
  dl->AddLine(ImVec2(c.x, c.y - r * 1.35f), ImVec2(c.x, c.y - r * 0.12f), col, 1.6f);
}

}  // namespace

void AppGL::requestCloseMenu() {
  m_hasStartedFlight = true;
  m_menuClosing = true;
  m_menuCloseTimer = 0.0f;
  m_audio.playWhoosh();
}

void AppGL::requestAppExit() {
  if (m_exitDestructionSeq.isActive() || m_exitSequence) return;
  startExitDestruction();
  if (m_exitDestructionSeq.isActive()) return;
  m_exitSequence = true;
  m_exitTimer = 0.0f;
  m_audio.playJump();  // разряд питания: синус 200->30 Гц
}

unsigned int AppGL::updateMenuVideo(double time) {
  if (m_menuProceduralDisk) return 0;
  // 195 кадров по 30 fps; fmod ниже замыкает последовательность в рекурсивный
  // loop. Последний кадр почти совпадает с первым, поэтому шва нет.
  constexpr int frameCount = 195;
  constexpr double fps = 30.0;
  constexpr const char* kMenuVideoFramePattern =
      "res/video/menu/frame%03d.jpg";
  if (!m_menuVideoTried) {
    m_menuVideoTried = true;
    m_menuVideoStart = time;
    auto loadFrames = [&](const char* pattern) {
      m_menuVideoFrames.clear();
      for (int i = 0; i < frameCount; ++i) {
        char path[96];
        std::snprintf(path, sizeof(path), pattern, i);
        const std::string resolved = resolveAssetPath(path);
        std::ifstream file(resolved, std::ios::binary | std::ios::ate);
        if (!file) break;
        const auto size = file.tellg();
        if (size <= 0 || size > 8 * 1024 * 1024) break;
        std::vector<unsigned char> data(static_cast<size_t>(size));
        file.seekg(0);
        if (!file.read(reinterpret_cast<char*>(data.data()), size)) break;
        m_menuVideoFrames.push_back(std::move(data));
      }
      return m_menuVideoFrames.size() == static_cast<size_t>(frameCount);
    };
    loadFrames(kMenuVideoFramePattern);
  }
  if (m_menuVideoFrames.empty()) return 0;
  const double elapsed = std::max(0.0, time - m_menuVideoStart);
  const double loopSeconds = static_cast<double>(frameCount) / fps;
  const int index = std::min(frameCount - 1,
      static_cast<int>(std::fmod(elapsed, loopSeconds) * fps));
  if (index == m_menuVideoIdx) return m_menuVideoTex;
  const auto& data = m_menuVideoFrames[index];
  int width = 0, height = 0;
  unsigned char* pixels = stbi_load_from_memory(
      data.data(), static_cast<int>(data.size()), &width, &height, nullptr, 4);
  if (!pixels || width != 1280 || height != 720) {
    stbi_image_free(pixels);
    m_menuVideoFrames.clear();
    return 0;
  }
  if (m_menuVideoTex == 0) {
    m_menuVideoTex = uploadRgba(pixels, width, height);
  } else {
    glBindTexture(GL_TEXTURE_2D, m_menuVideoTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA,
                    GL_UNSIGNED_BYTE, pixels);
  }
  stbi_image_free(pixels);
  m_menuVideoIdx = index;
  return m_menuVideoTex;
}

unsigned int AppGL::loadMenuBackgroundTexture(const char* path) {
  if (!path) return 0;
  const std::string resolved = resolveAssetPath(path);
  int w = 0, h = 0;
  unsigned char* px = stbi_load(resolved.c_str(), &w, &h, nullptr, 4);
  if (!px) return 0;
  const unsigned int tex = uploadRgba(px, w, h);
  stbi_image_free(px);
  m_menuBgW = w;
  m_menuBgH = h;
  return tex;
}

void AppGL::ensureMenuBackground() {
  static constexpr const char* paths[] = {
      "res/textures/main_menu_bg.jpg",
      "res/textures/main_menu_bg_lagoon.png",
      "res/textures/main_menu_bg_crimson.png",
      "res/textures/main_menu_bg_emerald.png",
      "res/textures/main_menu_bg_violet.png"};
  static constexpr const char* motionPaths[] = {
      nullptr,
      "res/textures/main_menu_motion_lagoon.png",
      "res/textures/main_menu_motion_crimson.png",
      "res/textures/main_menu_motion_emerald.png",
      "res/textures/main_menu_motion_violet.png"};
  const int background = std::clamp(m_menuBackground, 0, 4);
  if (m_menuBgTex != 0 && glIsTexture(m_menuBgTex) == GL_TRUE &&
      m_loadedMenuBackground == background &&
      (background == 0 || (m_menuMotionMaskTex != 0 && glIsTexture(m_menuMotionMaskTex) == GL_TRUE))) {
    return;
  }
  if (m_menuBgTex != 0 && glIsTexture(m_menuBgTex) == GL_TRUE &&
      m_loadedMenuBackground == background && background > 0 &&
      (m_menuMotionMaskTex == 0 || glIsTexture(m_menuMotionMaskTex) != GL_TRUE)) {
    m_menuMotionMaskTex = loadUiTexture(motionPaths[background], nullptr, nullptr);
    return;
  }
  unsigned int nextTexture = loadMenuBackgroundTexture(paths[background]);
  if (nextTexture == 0 && background != 0) {
    nextTexture = loadMenuBackgroundTexture(paths[0]);
  }
  if (nextTexture == 0) return;
  const unsigned int nextMask =
      background > 0 ? loadUiTexture(motionPaths[background], nullptr, nullptr) : 0;
  if (m_menuBgTex != 0) glDeleteTextures(1, &m_menuBgTex);
  m_menuBgTex = nextTexture;
  m_menuMotionMaskTex = nextMask;
  m_loadedMenuBackground = background;
}

void AppGL::renderMenuBackdrop(int width, int height, double time) {
  if (width <= 0 || height <= 0) return;
  if (!m_menuSkyTried) {
    m_menuSkyTried = true;
    m_menuSkyShader =
        std::make_unique<Shader>("shaders/quad.vert", "shaders/menu.frag");
    m_menuSkyQuad = std::make_unique<ScreenQuad>();
  }
  ensureMenuBackground();
  const unsigned int videoTex = m_menuBackground == 0 ? updateMenuVideo(time) : 0;
  if (m_menuDiskMaskTex == 0) {
    m_menuDiskMaskTex = loadUiTexture("res/textures/main_menu_disk_mask.png", nullptr, nullptr);
  }
  if (!m_menuSkyShader || !m_menuSkyQuad) return;
  glViewport(0, 0, width, height);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  m_menuSkyShader->bind();
  m_menuSkyShader->setUniform1f("u_Time", static_cast<float>(time));
  m_menuSkyShader->setUniform2f("u_Res", static_cast<float>(width),
                                static_cast<float>(height));
  m_menuSkyShader->setUniform1f("u_BgAspect",
      static_cast<float>(std::max(m_menuBgW, 1)) / std::max(m_menuBgH, 1));
  m_menuSkyShader->setUniform1i("u_BgTex", 0);
  m_menuSkyShader->setUniform1i("u_DiskVideo", 1);
  m_menuSkyShader->setUniform1i("u_DiskMask", 2);
  m_menuSkyShader->setUniform1i("u_HasDiskVideo", videoTex ? 1 : 0);
  m_menuSkyShader->setUniform1i("u_AnimateDisk", m_menuBackground == 0 ? 1 : 0);
  m_menuSkyShader->setUniform1i("u_MotionMask", 3);
  m_menuSkyShader->setUniform1i("u_ScenicMode", m_menuBackground);
  float dimFactor = 1.0f;
  if (m_menuPage == 6) {
    if (m_workshopBackdropMode == 1) {
      dimFactor = 0.15f;  // Затемнение фона на 85%
    }
  }
  m_menuSkyShader->setUniform1f("u_DimFactor", dimFactor);
  m_menuSkyShader->setUniform1i("u_WorkshopStudio", (m_menuPage == 6 && m_workshopBackdropMode == 0) ? 1 : 0);
  // Плавная интерполяция hover-сигнала от пунктов главного меню.
  const bool heroActive = (m_inMenu && m_menuPage == 0 && !m_exitSequence);
  const float hoverTarget = heroActive ? m_menuHoverSignal : 0.0f;
  const float hoverLerp = std::clamp(ImGui::GetIO().DeltaTime * 9.0f, 0.0f, 1.0f);
  m_menuHover += (hoverTarget - m_menuHover) * hoverLerp;
  if (hoverTarget > 0.0f) m_menuHoverKind = m_menuHoverKindSignal;
  else if (m_menuHover < 0.01f) m_menuHoverKind = 0;
  m_menuSkyShader->setUniform1f("u_Hover", m_menuHover);
  m_menuSkyShader->setUniform1i("u_HoverKind", m_menuHoverKind);
  glActiveTexture(GL_TEXTURE3);
  glBindTexture(GL_TEXTURE_2D, m_menuMotionMaskTex);
  glActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D, m_menuDiskMaskTex);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, videoTex);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, m_menuBgTex);
  m_menuSkyQuad->draw();
  m_menuSkyShader->unbind();

  if (m_menuPage == 6) {
    renderWorkshop3D(width, height, time);
  }
}

namespace {

void drawFullscreenVideoFrame(unsigned int tex, int texW, int texH,
                              float screenW, float screenH) {
  ImDrawList* bgDl = ImGui::GetBackgroundDrawList();
  if (!bgDl) return;
  bgDl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(screenW, screenH), IM_COL32(0, 0, 0, 255));
  if (tex != 0 && texW > 0 && texH > 0) {
    const float srcAspect = static_cast<float>(texW) / static_cast<float>(texH);
    const float dstAspect = screenW / std::max(screenH, 1.0f);
    float drawW = screenW;
    float drawH = screenH;
    if (dstAspect > srcAspect) {
      drawW = screenH * srcAspect;
    } else {
      drawH = screenW / srcAspect;
    }
    const float x0 = 0.5f * (screenW - drawW);
    const float y0 = 0.5f * (screenH - drawH);
    bgDl->AddImage((ImTextureID)(intptr_t)tex,
                   ImVec2(x0, y0), ImVec2(x0 + drawW, y0 + drawH));
  }
}

}  // namespace

void AppGL::startIntroPlayback() {
  const std::string probe = resolveAssetPath("res/video/intro/frame_0001.jpg");
  if (m_videoIntroSeq.start(probe, 30.0)) {
    m_audio.stopFileVoices();
    m_audio.setMusicSuppressed(true);
    m_videoIntroSeq.uploadFrame(1, [this](const unsigned char* px, int w, int h) {
      return uploadRgba(px, w, h);
    });
  } else {
    m_audio.playRadioBeep();
    m_introDirector.start();
  }
}

void AppGL::stopIntroPlayback() {
  if (!m_videoIntroSeq.isActive()) return;
  m_videoIntroSeq.stop();
  m_audio.stopFileVoices();
  m_audio.setMusicSuppressed(false);
}

void AppGL::drawVideoIntroOverlay(float screenW, float screenH) {
  // Клик пропускает интро, как Space/Esc в run-loop; stopIntroPlayback глушит и звук.
  if (ImGui::IsMouseClicked(0)) {
    stopIntroPlayback();
    return;
  }
  drawFullscreenVideoFrame(m_videoIntroSeq.textureId(), m_videoIntroSeq.width(),
                           m_videoIntroSeq.height(), screenW, screenH);
  ImDrawList* bgDl = ImGui::GetBackgroundDrawList();
  if (!bgDl) return;

  const double tIntro = m_videoIntroSeq.elapsed();
  const float fade = tIntro < 0.8 ? static_cast<float>(tIntro / 0.8) : 1.0f;
  const int alpha = static_cast<int>(175.0f * std::clamp(fade, 0.0f, 1.0f));
  ImFont* font = m_mainMenuFont ? m_mainMenuFont : ImGui::GetFont();
  const float fontSize = std::clamp(screenH * 0.019f, 13.0f, 18.0f);
  const char* hint = uiRu("[ ПРОБЕЛ / ESC / КЛИК : ПРОПУСТИТЬ ]", "[ SPACE / ESC / CLICK : SKIP ]");
  const ImVec2 sz = font->CalcTextSizeA(fontSize, 10000.0f, 0.0f, hint);
  const ImVec2 pos(screenW - sz.x - 28.0f, screenH - sz.y - 22.0f);
  bgDl->AddRectFilled(ImVec2(pos.x - 10.0f, pos.y - 5.0f),
                      ImVec2(pos.x + sz.x + 10.0f, pos.y + sz.y + 5.0f),
                      IM_COL32(6, 10, 16, static_cast<int>(135.0f * fade)), 4.0f);
  bgDl->AddText(font, fontSize, pos, IM_COL32(190, 225, 240, alpha), hint);
}

void AppGL::startExitDestruction() {
  static constexpr const char* kExitSequences[] = {
      "res/video/exit_blackhole/frame_0001.jpg",
      "res/video/exit_lagoon/frame_0001.jpg",
      "res/video/exit_crimson/frame_0001.jpg",
      "res/video/exit_emerald/frame_0001.jpg",
      "res/video/exit_violet/frame_0001.jpg"};
  const int background = std::clamp(m_menuBackground, 0, 4);
  const std::string selected = resolveAssetPath(kExitSequences[background]);
  const std::string fallback = resolveAssetPath("res/video/exit/frame_0001.jpg");
  std::error_code ec;
  const std::string probe =
      (!selected.empty() && std::filesystem::exists(selected, ec)) ? selected : fallback;
  if (m_exitDestructionSeq.start(probe, 30.0)) {
    m_audio.stopFileVoices();
    m_audio.setMusicSuppressed(true);
    m_exitDestructionSeq.uploadFrame(1, [this](const unsigned char* px, int w, int h) {
      return uploadRgba(px, w, h);
    });
  }
}

void AppGL::drawExitDestructionOverlay(float screenW, float screenH) {
  drawFullscreenVideoFrame(m_exitDestructionSeq.textureId(), m_exitDestructionSeq.width(),
                           m_exitDestructionSeq.height(), screenW, screenH);
  ImDrawList* fgDl = ImGui::GetForegroundDrawList();
  if (!fgDl) return;

  const double tExit = m_exitDestructionSeq.elapsed();
  const float fadeIn = std::clamp(static_cast<float>(tExit / 0.35), 0.0f, 1.0f);
  const float fadeOut = (tExit > 3.2)
      ? std::clamp(static_cast<float>((3.95 - tExit) / 0.75), 0.0f, 1.0f)
      : 1.0f;
  const float alphaK = fadeIn * fadeOut;
  ImFont* font = m_mainMenuFont ? m_mainMenuFont : ImGui::GetFont();
  const float fontSize = std::clamp(screenH * 0.019f, 13.0f, 18.0f);

  const char* hint = uiRu("[ ПРОБЕЛ / ESC : ВЫЙТИ СЕЙЧАС ]", "[ SPACE / ESC : EXIT NOW ]");
  const ImVec2 hsz = font->CalcTextSizeA(fontSize, 10000.0f, 0.0f, hint);
  const ImVec2 hpos(screenW - hsz.x - 28.0f, screenH - hsz.y - 22.0f);
  fgDl->AddText(font, fontSize, hpos,
                IM_COL32(220, 225, 232, static_cast<int>(170.0f * alphaK)), hint);
}

void AppGL::startEntryTransitionVideo() {
  const Station* st = m_sceneManager ? m_sceneManager->getCurrentStation() : nullptr;
  m_entryTargetLabel = st ? st->name : "SOL";
  const std::string probe = resolveAssetPath("res/video/entry/frame_0001.jpg");

  if (m_entryVideoSeq.start(probe, 30.0)) {
    m_audio.stopFileVoices();
    m_audio.setMusicSuppressed(true);
    m_entryVideoSeq.uploadFrame(1, [this](const unsigned char* px, int w, int h) {
      return uploadRgba(px, w, h);
    });
  } else {
    // Видеоперехода нет — его роль выполняет экран загрузки (раньше первый
    // кадр полёта показывал статичную картинку на время компиляции сцены).
    m_loadingScreen.startContinueWarp(m_entryTargetLabel);
    startEntryFlight();
    m_loadingScreen.completeTask(0);  // станция назначения и точка входа выставлены
  }
}

void AppGL::stopEntryTransitionVideo() {
  if (!m_entryVideoSeq.isActive()) return;
  m_entryVideoSeq.stop();
  m_audio.stopFileVoices();
  m_audio.setMusicSuppressed(false);
  m_audio.playWarpReadyChime();
  m_prevSpeedPos = m_camera.position;
  m_camSpeed = 0.0f;
  // После видеоперехода первый игровой кадр компилирует сцену — экран
  // загрузки показывает прогресс вместо застывшего последнего кадра видео.
  m_loadingScreen.startContinueWarp(m_entryTargetLabel);
  m_loadingScreen.completeTask(0);  // станция назначения задана ещё в начале видеоперехода
}

void AppGL::drawEntryVideoOverlay(float screenW, float screenH) {
  drawFullscreenVideoFrame(m_entryVideoSeq.textureId(), m_entryVideoSeq.width(),
                           m_entryVideoSeq.height(), screenW, screenH);
  ImDrawList* fg = ImGui::GetForegroundDrawList();
  if (!fg) return;

  const float u = std::clamp(
      static_cast<float>(m_entryVideoSeq.elapsed() /
                         std::max(m_entryVideoSeq.durationSec(), 0.1)),
      0.0f, 1.0f);
  const float alphaK = (u < 0.10f) ? (u / 0.10f) : ((u > 0.86f) ? ((1.0f - u) / 0.14f) : 1.0f);
  const int aText = static_cast<int>(220.0f * std::clamp(alphaK, 0.0f, 1.0f));
  const int aBg = static_cast<int>(150.0f * std::clamp(alphaK, 0.0f, 1.0f));

  const std::string line = std::string(uiRu(
      "МАРШРУТ // ВСЕЛЕННАЯ -> ", "COURSE // UNIVERSE -> ")) + m_entryTargetLabel;
  ImFont* font = m_mainMenuFont ? m_mainMenuFont : ImGui::GetFont();
  const float fontSize = std::clamp(screenH * 0.019f, 13.0f, 18.0f);
  const ImVec2 sz = font->CalcTextSizeA(fontSize, 10000.0f, 0.0f, line.c_str());
  const ImVec2 pos(28.0f, screenH - sz.y - 36.0f);

  fg->AddRectFilled(ImVec2(pos.x - 10.0f, pos.y - 6.0f),
                    ImVec2(pos.x + sz.x + 12.0f, pos.y + sz.y + 12.0f),
                    IM_COL32(6, 12, 18, aBg), 4.0f);
  fg->AddText(font, fontSize, pos, IM_COL32(196, 236, 250, aText), line.c_str());
  fg->AddRectFilled(ImVec2(pos.x, pos.y + sz.y + 4.0f),
                    ImVec2(pos.x + sz.x * u, pos.y + sz.y + 6.0f),
                    IM_COL32(54, 212, 245, aText), 1.0f);

  const char* hint = uiRu("[ ПРОБЕЛ / ESC : ПРОПУСК ]", "[ SPACE / ESC : SKIP ]");
  const ImVec2 hsz = font->CalcTextSizeA(fontSize, 10000.0f, 0.0f, hint);
  fg->AddText(font, fontSize, ImVec2(screenW - hsz.x - 28.0f, screenH - hsz.y - 24.0f),
              IM_COL32(180, 215, 232, static_cast<int>(165.0f * alphaK)), hint);
}

void AppGL::startEntryFlight() {
  m_entryEndPos = m_camera.position;
  m_entryEndYaw = m_camera.yaw;
  m_entryEndPitch = m_camera.pitch;
  m_entryEndFov = m_sceneManager ? m_sceneManager->getSettings().fovDegrees : 60.0f;
  m_entryFlightTime = 0.0f;
  m_entryFlightDuration = 3.8f;
  m_entryFlightActive = true;

  const Station* st = m_sceneManager ? m_sceneManager->getCurrentStation() : nullptr;
  m_entryTargetLabel = st ? st->name : "SOL";
  m_audio.playWhoosh();
  updateEntryFlight(0.0f);
}

void AppGL::stopEntryFlight(bool snapToTarget) {
  if (!m_entryFlightActive) return;
  m_entryFlightActive = false;
  if (snapToTarget) {
    m_camera.position = m_entryEndPos;
    m_camera.yaw = m_entryEndYaw;
    m_camera.pitch = m_entryEndPitch;
  }
  m_prevSpeedPos = m_camera.position;
  m_camSpeed = 0.0f;
  warpdrive::setShip(false, 0.0f, 0.0f, 0.0f, 0.0f);
  warpdrive::setThruster(0.0f);
  warpdrive::setState(m_warpOn ? m_warpK : 0.0f, 0.0f);
  if (m_sceneManager) {
    m_sceneManager->getSettings().fovDegrees = m_entryEndFov;
    m_sceneManager->setSpeedFx(0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
    m_sceneManager->resetRelativity();
  }
}

void AppGL::updateEntryFlight(float deltaTime) {
  m_entryFlightTime += deltaTime;
  const float u = std::clamp(m_entryFlightTime / m_entryFlightDuration, 0.0f, 1.0f);
  if (u >= 1.0f) {
    stopEntryFlight(true);
    return;
  }

  // Smooth cubic easing: deep universe vista -> steep dive toward destination -> soft helm settle
  const float s = u * u * (3.0f - 2.0f * u);
  const double endLen = std::sqrt(m_entryEndPos.x * m_entryEndPos.x +
                                  m_entryEndPos.y * m_entryEndPos.y +
                                  m_entryEndPos.z * m_entryEndPos.z);
  Vec3 radialDir = (endLen > 0.5)
      ? Vec3(m_entryEndPos.x / endLen, m_entryEndPos.y / endLen, m_entryEndPos.z / endLen)
      : Vec3(0.45, 0.25, 0.85);
  const double dirNorm = std::sqrt(radialDir.x * radialDir.x + radialDir.y * radialDir.y +
                                   radialDir.z * radialDir.z);
  radialDir = Vec3(radialDir.x / dirNorm, radialDir.y / dirNorm, radialDir.z / dirNorm);

  Vec3 side(-radialDir.z, 0.0, radialDir.x);
  const double sideLen = std::sqrt(side.x * side.x + side.z * side.z);
  side = (sideLen > 0.01) ? Vec3(side.x / sideLen, 0.0, side.z / sideLen) : Vec3(1.0, 0.0, 0.0);
  const Vec3 orthoUp(
      radialDir.y * side.z - radialDir.z * side.y,
      radialDir.z * side.x - radialDir.x * side.z,
      radialDir.x * side.y - radialDir.y * side.x);

  const double spawnR = std::max(endLen, 12.0);
  const double cosmicR = std::max(spawnR * 6.5, 110.0);
  const double midR = spawnR * 2.15;

  const Vec3 p0(
      (radialDir.x * 0.62 - side.x * 0.64 + orthoUp.x * 0.45) * cosmicR,
      (radialDir.y * 0.62 - side.y * 0.64 + orthoUp.y * 0.45) * cosmicR,
      (radialDir.z * 0.62 - side.z * 0.64 + orthoUp.z * 0.45) * cosmicR);
  const Vec3 p1(
      (radialDir.x * 0.92 - side.x * 0.30 + orthoUp.x * 0.24) * midR,
      (radialDir.y * 0.92 - side.y * 0.30 + orthoUp.y * 0.24) * midR,
      (radialDir.z * 0.92 - side.z * 0.30 + orthoUp.z * 0.24) * midR);
  const Vec3& p2 = m_entryEndPos;

  const float omt = 1.0f - s;
  const Vec3 camPos(
      omt * omt * p0.x + 2.0f * omt * s * p1.x + s * s * p2.x,
      omt * omt * p0.y + 2.0f * omt * s * p1.y + s * s * p2.y,
      omt * omt * p0.z + 2.0f * omt * s * p1.z + s * s * p2.z);

  Vec3 vel(
      2.0f * omt * (p1.x - p0.x) + 2.0f * s * (p2.x - p1.x),
      2.0f * omt * (p1.y - p0.y) + 2.0f * s * (p2.y - p1.y),
      2.0f * omt * (p1.z - p0.z) + 2.0f * s * (p2.z - p1.z));
  const double vLen = std::sqrt(vel.x * vel.x + vel.y * vel.y + vel.z * vel.z);
  Vec3 velDir = (vLen > 1e-4) ? Vec3(vel.x / vLen, vel.y / vLen, vel.z / vLen) : radialDir;

  // Ship flies smoothly ahead into target well before dissolving cleanly into cockpit at u >= 0.88
  const double lead = 10.5 * static_cast<double>(omt) * (1.0 - 0.3 * s) + 1.2 * std::sin(3.14159 * u);
  const Vec3 shipPos(
      camPos.x + velDir.x * lead + side.x * (0.4 * std::sin(3.14159 * u)),
      camPos.y + velDir.y * lead - 0.45 * static_cast<double>(omt),
      camPos.z + velDir.z * lead + side.z * (0.4 * std::sin(3.14159 * u)));

  double shipYaw = 0.0, shipPitch = 0.0;
  computeLookYawPitch(shipPos, Vec3(shipPos.x + velDir.x * 10.0, shipPos.y + velDir.y * 10.0, shipPos.z + velDir.z * 10.0),
                      shipYaw, shipPitch);
  if (u < 0.88f) {
    warpdrive::setShip(true, static_cast<float>(shipPos.x), static_cast<float>(shipPos.y),
                       static_cast<float>(shipPos.z), static_cast<float>(shipYaw));
  } else {
    warpdrive::setShip(false, 0.0f, 0.0f, 0.0f, 0.0f);
  }

  const double cp = std::cos(m_entryEndPitch);
  const Vec3 endFwd(cp * std::cos(m_entryEndYaw), std::sin(m_entryEndPitch), cp * std::sin(m_entryEndYaw));
  const Vec3 endLook(m_entryEndPos.x + endFwd.x * 24.0,
                     m_entryEndPos.y + endFwd.y * 24.0,
                     m_entryEndPos.z + endFwd.z * 24.0);
  const float lookBlend = std::clamp((s - 0.55f) / 0.45f, 0.0f, 1.0f);
  const float lbSmooth = lookBlend * lookBlend * (3.0f - 2.0f * lookBlend);
  const Vec3 lookPt(
      shipPos.x * (1.0f - lbSmooth) * 0.55f + endLook.x * lbSmooth,
      shipPos.y * (1.0f - lbSmooth) * 0.55f + endLook.y * lbSmooth,
      shipPos.z * (1.0f - lbSmooth) * 0.55f + endLook.z * lbSmooth);

  m_camera.position = camPos;
  computeLookYawPitch(m_camera.position, lookPt, m_camera.yaw, m_camera.pitch);

  const float warpCurve = std::sin(3.14159f * std::clamp((u - 0.04f) / 0.72f, 0.0f, 1.0f));
  const float warpK = 0.82f * std::max(0.0f, warpCurve);
  const float speedK = 0.30f + 0.70f * std::sin(3.14159f * std::clamp(u / 0.90f, 0.0f, 1.0f));
  warpdrive::setThruster(speedK);
  warpdrive::setState(warpK, 0.0f);
  if (m_sceneManager) {
    m_sceneManager->setSpeedFx(speedK * 0.45f, speedK,
                               static_cast<float>(velDir.x),
                               static_cast<float>(velDir.y),
                               static_cast<float>(velDir.z), warpK);
    m_sceneManager->getSettings().fovDegrees = m_entryEndFov + 13.0f * speedK;
  }
}

void AppGL::drawEntryFlightHud(float screenW, float screenH) {
  ImDrawList* fg = ImGui::GetForegroundDrawList();
  if (!fg) return;

  const float u = std::clamp(m_entryFlightTime / std::max(m_entryFlightDuration, 0.1f), 0.0f, 1.0f);
  const float alphaK = (u < 0.12f) ? (u / 0.12f) : ((u > 0.85f) ? ((1.0f - u) / 0.15f) : 1.0f);
  const int aText = static_cast<int>(225.0f * std::clamp(alphaK, 0.0f, 1.0f));
  const int aBg = static_cast<int>(155.0f * std::clamp(alphaK, 0.0f, 1.0f));

  const char* phaseRu = (u < 0.38f)
      ? "01 // МАСШТАБ ВСЕЛЕННОЙ · ГИПЕРПРЫЖОК"
      : ((u < 0.76f) ? "02 // ПОДЛЁТ К ОБЪЕКТУ НАЗНАЧЕНИЯ"
                     : "03 // СТЫКОВКА С КОРАБЛЁМ · ВХОД В КОКПИТ");
  const char* phaseEn = (u < 0.38f)
      ? "01 // COSMIC SCALE · HYPER-APPROACH"
      : ((u < 0.76f) ? "02 // APPROACHING TARGET SECTOR"
                     : "03 // SHIP RENDEZVOUS · HELM LOCK");

  std::string line = std::string(uiRu(phaseRu, phaseEn)) + "  [" + m_entryTargetLabel + "]";
  ImFont* font = m_mainMenuFont ? m_mainMenuFont : ImGui::GetFont();
  const float fontSize = std::clamp(screenH * 0.019f, 13.0f, 18.0f);
  const ImVec2 sz = font->CalcTextSizeA(fontSize, 10000.0f, 0.0f, line.c_str());
  const ImVec2 pos(28.0f, screenH - sz.y - 36.0f);

  fg->AddRectFilled(ImVec2(pos.x - 10.0f, pos.y - 6.0f),
                    ImVec2(pos.x + sz.x + 12.0f, pos.y + sz.y + 12.0f),
                    IM_COL32(6, 12, 18, aBg), 4.0f);
  fg->AddText(font, fontSize, pos, IM_COL32(196, 236, 250, aText), line.c_str());
  fg->AddRectFilled(ImVec2(pos.x, pos.y + sz.y + 4.0f),
                    ImVec2(pos.x + sz.x * u, pos.y + sz.y + 6.0f),
                    IM_COL32(54, 212, 245, aText), 1.0f);

  const char* hint = uiRu("[ ПРОБЕЛ / ESC : ПРОПУСК ]", "[ SPACE / ESC : SKIP ]");
  const ImVec2 hsz = font->CalcTextSizeA(fontSize, 10000.0f, 0.0f, hint);
  fg->AddText(font, fontSize, ImVec2(screenW - hsz.x - 28.0f, screenH - hsz.y - 24.0f),
              IM_COL32(180, 215, 232, static_cast<int>(165.0f * alphaK)), hint);
}

void AppGL::renderIntroFrame(int width, int height, double time) {
  IntroRenderParams params;
  const glm::vec3 pos = m_introDirector.cameraPosition();
  const glm::vec3 target = m_introDirector.cameraTarget();
  const glm::vec3 up = m_introDirector.cameraUp();
  params.cameraPosition = Vec3(pos.x, pos.y, pos.z);
  params.cameraTarget = Vec3(target.x, target.y, target.z);
  params.cameraUp = Vec3(up.x, up.y, up.z);
  params.fovDegrees = m_introDirector.cameraFov();
  params.roll = m_introDirector.cameraRoll();
  params.shipModel = m_introDirector.shipModelMatrix();
  params.megastructureModel = m_introDirector.megastructureModelMatrix();
  params.bridgeModel = m_introDirector.bridgeModelMatrix();
  const float introTime = m_introDirector.currentTime();
  params.showShip = introTime >= 3.5f && introTime < 15.5f;
  params.showMegastructure = introTime >= 6.5f;
  params.showBridge = introTime >= 14.5f;
  params.speedFx = m_introDirector.warpDistortion();
  m_sceneManager->renderIntro(params, width, height, static_cast<float>(time));
}

void AppGL::drawMainMenuBackground(float screenW, float screenH) {
  ensureMenuBackground();

  ImDrawList* bgDl = ImGui::GetBackgroundDrawList();
  if (!bgDl) return;

  const bool shaderActive = (m_menuSkyShader && m_menuSkyQuad);
  if (!shaderActive) {
    if (m_menuBgTex != 0) {
      const float aspect = screenW / std::max(screenH, 1.0f);
      const float imageAspect = static_cast<float>(std::max(m_menuBgW, 1)) / std::max(m_menuBgH, 1);
      const ImVec2 scale(std::min(aspect / imageAspect, 1.0f), std::min(imageAspect / aspect, 1.0f));
      const ImVec2 uv0(0.5f - 0.5f * scale.x, 0.5f - 0.5f * scale.y);
      const ImVec2 uv1(0.5f + 0.5f * scale.x, 0.5f + 0.5f * scale.y);
      bgDl->AddImage((ImTextureID)(intptr_t)m_menuBgTex, ImVec2(0.0f, 0.0f), ImVec2(screenW, screenH), uv0, uv1);
    } else {
      bgDl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(screenW, screenH), menuui::kRailBg);
    }
  }
}

void AppGL::drawMainMenuHero(float screenW, float screenH) {
  ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(screenW, screenH), ImGuiCond_Always);
  ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                           ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                           ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground;

  ImGui::Begin("MainMenuHero", nullptr, flags);
  m_menuHoverSignal = 0.0f;
  m_menuHoverKindSignal = 0;
  auto recordActionHover = [&](int hoverKind) {
    if (hoverKind > 0) {
      m_menuHoverSignal = 1.0f;
      m_menuHoverKindSignal = hoverKind;
    }
  };
  const bool mainMenuFontPushed = m_mainMenuFont != nullptr;
  if (mainMenuFontPushed) ImGui::PushFont(m_mainMenuFont);

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float railW = std::clamp(screenW * 0.34f, 380.0f, 440.0f);
  const float leftMargin = 44.0f;
  const float contentW = railW - leftMargin * 2.0f;
  const bool compact = screenH < 760.0f;
  // Подсказки клавиш главного меню: видны первые ~5 с после запуска,
  // затем плавно гаснут и не мешают (сами хоткеи работают всегда).
  // Время копится только пока рисуется hero, поэтому при повторных
  // входах в меню за сессию подсказки не возвращаются.
  // В harness-е время пинится (s_harnessPinFps): подсказки не гаснут,
  // иначе кадр menu.png недетерминирован между прогонами.
  if (!s_harnessPinFps) g_heroKeyElapsed += ImGui::GetIO().DeltaTime;
  const float heroKeyAlpha = std::clamp((6.5f - g_heroKeyElapsed) / 1.5f, 0.0f, 1.0f);
  ImGui::SetWindowFontScale(compact ? 1.26f : 1.34f);

  // Рейл растворяется в кадре: длинное многоостановочное затухание. Короткий
  // линейный спад обрывался ровно на яркой части диска и читался как обрезка кадра.
  // Внутри каждого отрезка альфа интерполируется, а не квантуется полосами:
  // на светлом диске даже 30-пиксельные ступени дают видимый бандинг.
  static constexpr float kRailStops[][2] = {
      {0.0f, 1.0f},   {250.0f, 1.0f},  {420.0f, 0.92f}, {580.0f, 0.78f},
      {740.0f, 0.60f}, {900.0f, 0.40f}, {1060.0f, 0.20f}, {1180.0f, 0.08f},
      {1260.0f, 0.0f}};
  const int kRailStopCount = static_cast<int>(sizeof(kRailStops) / sizeof(kRailStops[0]));
  const float railScale = std::min(1.0f, screenW / 1260.0f);
  for (int s = 0; s + 1 < kRailStopCount; ++s) {
    const float x0 = kRailStops[s][0] * railScale;
    const float x1 = kRailStops[s + 1][0] * railScale;
    const int a0 = static_cast<int>(255.0f * kRailStops[s][1]);
    const int a1 = static_cast<int>(255.0f * kRailStops[s + 1][1]);
    dl->AddRectFilledMultiColor(ImVec2(x0, 0.0f), ImVec2(x1, screenH),
                                IM_COL32(5, 8, 13, a0), IM_COL32(5, 8, 13, a1),
                                IM_COL32(5, 8, 13, a1), IM_COL32(5, 8, 13, a0));
  }

  // Виньетка на арте: верх, низ и правый край.
  const float v = 110.0f;
  dl->AddRectFilledMultiColor(ImVec2(railW, 0.0f), ImVec2(screenW, v),
                              IM_COL32(0, 0, 0, 90), IM_COL32(0, 0, 0, 90),
                              IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
  dl->AddRectFilledMultiColor(ImVec2(railW, screenH - v), ImVec2(screenW, screenH),
                              IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                              IM_COL32(0, 0, 0, 110), IM_COL32(0, 0, 0, 110));
  dl->AddRectFilledMultiColor(ImVec2(screenW - v, 0.0f), ImVec2(screenW, screenH),
                              IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 80),
                              IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 80));

  const Station* curSt = m_sceneManager->getCurrentStation();
  // #322: свежий профиль (нет ни одного сейва, экспедиция не начата) —
  // «Продолжить · последнее сохранение» было бы ложью и уводило в песочницу
  // мимо пролога. Primary-кнопка честно становится стартом экспедиции.
  const bool freshProfile = !m_hasStartedFlight && !m_expedition.introSeen &&
                            m_visited.size() <= 1 &&
                            !saveFileExists(saveFilePath(SaveMode::Sandbox)) &&
                            !saveFileExists(saveFilePath(SaveMode::Adventure));
  const std::string contSubtitle =
      freshProfile ? std::string(uiRu("Новая сюжетная кампания", "New story campaign"))
      : curSt ? (curSt->name + uiRu(" · последнее сохранение", " · last save"))
              : uiRu("Нет сохранения", "No save");
  const char* contLabel = freshProfile ? uiRu("Начать экспедицию", "Start expedition")
                      : m_hasStartedFlight ? uiRu("Вернуться к штурвалу", "Resume flight")
                                           : uiRu("Продолжить", "Continue");

  float y = compact ? 26.0f : 46.0f;

  // Редакционный титр: маленький знак, крупное имя и курсивный девиз.
  dl->AddRectFilled(ImVec2(leftMargin, y + 8.0f), ImVec2(leftMargin + 22.0f, y + 10.0f),
                    menuui::kAccentU32, 1.0f);
  ImGui::SetCursorPos(ImVec2(leftMargin + 32.0f, y));
  const ImVec2 astroPos = ImGui::GetCursorScreenPos();
  drawTrackedText(dl, ImGui::GetFont(), ImGui::GetFontSize(), astroPos,
                  menuui::kAccentU32, "ASTRO", 3.2f);
  y += compact ? 22.0f : 30.0f;

  ImGui::SetCursorPos(ImVec2(leftMargin, y));
  if (m_mainMenuTitleFont) ImGui::PushFont(m_mainMenuTitleFont);
  const ImVec2 titlePos = ImGui::GetCursorScreenPos();
  float titleScale = compact ? 2.35f : 2.50f;
  float titleSize = 0.0f;
  for (;;) {
    ImGui::SetWindowFontScale(titleScale);
    titleSize = ImGui::GetFontSize();
    const float titleW =
        ImGui::GetFont()->CalcTextSizeA(titleSize, FLT_MAX, 0.0f, "VOYAGER").x + 0.3f * 6.0f;
    if (titleW <= contentW || titleScale <= 1.45f) break;
    titleScale -= 0.15f;
  }
  drawTrackedText(dl, ImGui::GetFont(), titleSize, ImVec2(titlePos.x, titlePos.y + 2.0f),
                  IM_COL32(0, 0, 0, 180), "VOYAGER", 0.3f);
  drawTrackedText(dl, ImGui::GetFont(), titleSize, ImVec2(titlePos.x, titlePos.y - 1.0f),
                  IM_COL32(255, 255, 255, 28), "VOYAGER", 0.3f);
  drawTrackedText(dl, ImGui::GetFont(), titleSize, titlePos,
                  ImGui::GetColorU32(menuui::kText), "VOYAGER", 0.3f);
  if (m_mainMenuTitleFont) ImGui::PopFont();
  ImGui::SetWindowFontScale(compact ? 1.26f : 1.34f);
  y += compact ? 46.0f : 60.0f;

  ImGui::SetCursorPos(ImVec2(leftMargin, y));
  ImGui::SetWindowFontScale(1.0f);
  if (m_mainMenuTaglineFont) ImGui::PushFont(m_mainMenuTaglineFont);
  ImGui::PushStyleColor(ImGuiCol_Text, menuui::kTextDim);
  ImGui::Text("%s", uiRu("Путешествие сквозь\nрелятивистскую вселенную",
                          "A journey through\na relativistic universe"));
  ImGui::PopStyleColor();
  if (m_mainMenuTaglineFont) ImGui::PopFont();
  ImGui::SetWindowFontScale(compact ? 1.26f : 1.34f);
  y += compact ? 40.0f : 48.0f;

  // Продолжить — главное действие экрана, поэтому primary-панель на том же языке,
  // что и строки навигации: залитый акцент, тикет слева, шеврон справа.
  ImGui::SetCursorPos(ImVec2(leftMargin, y));
  ImGui::SetItemDefaultFocus();
  const ImVec2 ctaSize(contentW, compact ? 56.0f : 72.0f);
  int ctaHoverKind = 0;
  if (drawMenuAction(contLabel, ctaSize, true, contSubtitle.c_str(), &ctaHoverKind)) {
    if (freshProfile) {
      m_audio.playJump();
      m_hasStartedFlight = true;
      startNewAdventure();
    } else {
      if (!m_hasStartedFlight) {
        m_audio.playWarpReadyChime();
        m_hasStartedFlight = true;
      }
      requestCloseMenu();
    }
  }
  recordActionHover(ctaHoverKind);
  y += ctaSize.y + (compact ? 14.0f : 26.0f);

  auto section = [&](const char* label) {
    y += compact ? 10.0f : 22.0f;  // единый отступ перед заголовком группы
    ImGui::SetCursorPos(ImVec2(leftMargin, y));
    drawSectionLabel(label, contentW);
    y += ImGui::GetTextLineHeight() + (compact ? 4.0f : 8.0f);
  };
  auto item = [&](const char* label, auto&& action, const char* tip,
                  const char* keyHint = nullptr) {
    ImGui::SetCursorPos(ImVec2(leftMargin, y));
    int rowHoverKind = 0;
    if (drawMenuAction(label, ImVec2(contentW, compact ? 33.0f : 44.0f),
                       false, nullptr, &rowHoverKind, keyHint, heroKeyAlpha)) {
      action();
    }
    recordActionHover(rowHoverKind);
    if (tip && (ImGui::IsItemHovered() || ImGui::IsItemFocused())) {
      ImGui::SetTooltip("%s", tip);
    }
    y += (compact ? 33.0f : 44.0f) + (compact ? 3.0f : 4.0f);
  };

  section(uiRu("ПОЛЁТ", "FLIGHT"));
  item(uiRu("Новая экспедиция", "New expedition"), [&] {
    m_audio.playJump();
    m_hasStartedFlight = true;
    startNewAdventure();
  }, uiRu("Начать новую сюжетную экспедицию", "Start a new story expedition"), "N");
  item(uiRu("Свободный полёт", "Free flight"), [&] {
    m_hasStartedFlight = true;
    requestCloseMenu();
  }, uiRu("Исследование галактики без сюжетных ограничений", "Explore without story limits"), "F");

  section(uiRu("ИССЛЕДОВАНИЕ", "EXPLORATION"));
  item(uiRu("Ангар моделей", "Model hangar"), [&] {
    m_prevMenuPage = 0;
    m_menuPage = 6;
    m_pageTransitionTimer = 0.0f;
    m_audio.playBlip();
  }, uiRu("Флот, колонии и станции в интерактивном ангаре", "Fleet, colonies and stations"), "W");
  item(uiRu("Архив и кодекс", "Archive & codex"), [&] {
    m_prevMenuPage = 0;
    m_menuPage = 5;
    m_pageTransitionTimer = 0.0f;
    m_audio.playBlip();
  }, uiRu("Журнал, открытия, голоса, справка и заметки релиза", "Journal, discoveries, voices, help and release notes"), "A");

  section(uiRu("СИСТЕМА", "SYSTEM"));
  item(uiRu("Настройки", "Settings"), [&] {
    m_prevMenuPage = 0;
    m_menuPage = 1;
    m_pageTransitionTimer = 0.0f;
    m_audio.playBlip();
  }, uiRu("Графика, звук, симуляция и управление", "Graphics, audio, simulation and controls"), "S");

  const float exitH = compact ? 34.0f : 38.0f;
  const float footBase = screenH - (compact ? 26.0f : 44.0f);
  const float exitTop = footBase - 26.0f - exitH;
  const float ruleY = exitTop - 14.0f;

  // Анимированная карточка текущего маршрута: сканирующая линия, пульс статуса
  // и орбитальный глиф. Реагирует на hover меню подсветкой рамки.
  {
    const Station* routeSt = m_sceneManager ? m_sceneManager->getCurrentStation() : nullptr;
    const std::string routeName =
        routeSt ? routeSt->name : uiRu("Маршрут не выбран", "No route selected");
    // Геометрия карточки — от реальной высоты строки увеличенного шрифта:
    // зашитые +9/+26px при масштабе 1.34 наезжали друг на друга.
    const float cardLineH = ImGui::GetTextLineHeight();
    const float cardLabelOff = 10.0f;
    const float cardNameOff = cardLabelOff + cardLineH + 3.0f;
    const float cardPillH = 19.0f;
    const float fullCardH = cardNameOff + cardLineH + 6.0f + cardPillH + 10.0f;
    const float desiredCardH = compact ? 56.0f : fullCardH;
    const float availCardH = ruleY - 12.0f - (y + 8.0f);
    const float routeCardH = std::min(desiredCardH, availCardH);
    const float routeCardY = (routeCardH < desiredCardH) ? (y + 8.0f)
                                                          : (ruleY - routeCardH - 12.0f);
    if (routeCardH >= 44.0f) {
      const ImVec2 cp(leftMargin, routeCardY);
      const ImVec2 cp1(leftMargin + contentW, routeCardY + routeCardH);
      // В harness-е анимации карточки пинятся: иначе sweep/pulse/orbit по
      // реальному GetTime() делают кадр menu.png недетерминированным.
      const float animT = s_harnessPinFps ? 0.0f : static_cast<float>(ImGui::GetTime());
      const float pulse = 0.5f + 0.5f * std::sin(animT * 1.8f);
      const bool cardHot = m_menuHoverSignal > 0.0f;
      const bool slimCard = routeCardH < fullCardH - 4.0f;  // полная схема не влезает
      dl->AddRectFilled(cp, cp1, menuui::kPanelBg, 10.0f);
      dl->AddRect(cp, cp1,
                  cardHot ? menuui::alphaOf(menuui::kAccentU32,
                                            105 + static_cast<int>(55 * pulse))
                          : menuui::kPanelBorder,
                  10.0f, 0, 1.0f);
      const float tickH = 18.0f + 6.0f * pulse;
      dl->AddRectFilled(ImVec2(cp.x, cp.y + (routeCardH - tickH) * 0.5f),
                        ImVec2(cp.x + 2.0f, cp.y + (routeCardH + tickH) * 0.5f),
                        menuui::alphaOf(menuui::kBrass, 170), 1.0f);
      const float sweepX = cp.x + std::fmod(animT * 46.0f, contentW);
      dl->AddLine(ImVec2(sweepX, cp.y + 6.0f), ImVec2(sweepX, cp1.y - 6.0f),
                  menuui::alphaOf(menuui::kAccentU32, 14 + static_cast<int>(18 * pulse)), 1.0f);
      dl->AddLine(ImVec2(sweepX - 16.0f, cp.y + 6.0f), ImVec2(sweepX - 16.0f, cp1.y - 6.0f),
                  menuui::alphaOf(menuui::kAccentU32, 7), 1.0f);
      dl->AddText(ImVec2(cp.x + 14.0f, cp.y + cardLabelOff),
                  ImGui::GetColorU32(menuui::kTextMute),
                  slimCard ? uiRu("МАРШРУТ", "ROUTE")
                           : uiRu("ТЕКУЩИЙ МАРШРУТ", "CURRENT ROUTE"));
      const ImVec2 nameSize = ImGui::CalcTextSize(routeName.c_str());
      drawTextClipped(dl, ImVec2(cp.x + 14.0f, cp.y + cardNameOff),
                      ImGui::GetColorU32(menuui::kText), routeName.c_str(),
                      slimCard ? (contentW - 200.0f) : (contentW - 90.0f));
      if (!slimCard && nameSize.x < contentW - 90.0f) {
        const ImU32 nodeCol = menuui::alphaOf(menuui::kAccentU32, 70);
        const float nameMidY = cp.y + cardNameOff + cardLineH * 0.5f;
        const float lineX0 = cp.x + 18.0f + nameSize.x;
        const float lineX1 = cp1.x - 58.0f;
        dl->AddLine(ImVec2(lineX0, nameMidY), ImVec2(lineX1, nameMidY), nodeCol, 1.0f);
        const float nodeT = std::fmod(animT * 0.22f, 1.0f);
        dl->AddCircleFilled(ImVec2(lineX0 + (lineX1 - lineX0) * nodeT, nameMidY),
                            2.2f, menuui::alphaOf(menuui::kAccentU32, 185), 12);
      }
      const bool ready = m_toggleWarpStandby;
      // Slim-карточка: короткий статус, иначе пилюля залезает на подпись маршрута.
      const char* status = slimCard ? (ready ? uiRu("ГОТОВ", "READY") : uiRu("ПАУЗА", "STANDBY"))
                                    : (ready ? uiRu("ГОТОВ К ПОЛЁТУ", "READY FOR FLIGHT")
                                             : uiRu("ОЖИДАНИЕ СИСТЕМ", "SYSTEMS STANDBY"));
      const ImU32 statusCol = ready ? menuui::kSuccess : menuui::kWarning;
      const ImVec2 sts = ImGui::CalcTextSize(status);
      const ImVec2 pillEnd(
          slimCard ? (cp1.x - 48.0f) : (cp.x + 14.0f + sts.x + 24.0f),
          slimCard ? (cp.y + cardLabelOff + cardPillH)
                   : (cp1.y - 10.0f));
      const ImVec2 pillP(pillEnd.x - (sts.x + 24.0f), pillEnd.y - cardPillH);
      dl->AddRectFilled(pillP, pillEnd, menuui::alphaOf(statusCol, 20 + static_cast<int>(16 * pulse)), cardPillH * 0.5f);
      dl->AddRect(pillP, pillEnd, menuui::alphaOf(statusCol, 90), cardPillH * 0.5f, 0, 1.0f);
      dl->AddCircleFilled(ImVec2(pillP.x + 9.0f, pillP.y + cardPillH * 0.5f), 2.0f + 1.1f * pulse, statusCol);
      dl->AddText(ImVec2(pillP.x + 16.0f, pillP.y + (cardPillH - sts.y) * 0.5f), statusCol, status);
      const ImVec2 oc(cp1.x - 30.0f, cp.y + routeCardH * 0.5f);
      dl->AddCircle(oc, 13.0f, menuui::alphaOf(menuui::kAccentU32, 55), 28, 1.0f);
      dl->AddCircleFilled(oc, 4.0f, menuui::alphaOf(menuui::kAccentU32, 150), 20);
      const float orbitAngle = animT * 0.9f;
      dl->AddCircleFilled(
          ImVec2(oc.x + 13.0f * std::cos(orbitAngle), oc.y + 13.0f * std::sin(orbitAngle)),
          2.3f, menuui::kAccentU32, 12);
    }
  }

  // Системный блок привязан к нижнему краю экрана, а не к списку: навигация
  // заканчивается на последней группе и не выглядит оборванной.
  const char* exitLabel = m_exitSequence ? uiRu("Питание отключается", "Powering down")
                                         : uiRu("Выход", "Exit");

  // Выход — системное действие, а не пункт навигации: тот же язык, что у primary,
  // но в статусном цвете опасности.
  ImGui::SetCursorPos(ImVec2(leftMargin, exitTop));
  const ImVec2 exitPos = ImGui::GetCursorScreenPos();
  const ImVec2 exitSize(contentW, exitH);
  const ImVec2 exitEnd(exitPos.x + exitSize.x, exitPos.y + exitSize.y);
  const bool exitPressed = ImGui::InvisibleButton("mainmenu_exit", exitSize);
  const bool exitLit = ImGui::IsItemHovered() || ImGui::IsItemFocused() ||
                       ImGui::IsItemActive() || m_exitSequence;
  if (exitLit && !m_exitSequence) {
    m_menuHoverSignal = 1.0f;
    m_menuHoverKindSignal = 3;
  }
  const ImU32 kDangerU32 = menuui::kDanger;
  dl->AddRectFilled(exitPos, exitEnd,
                    ImGui::IsItemActive() ? menuui::alphaOf(kDangerU32, 54)
                                          : (exitLit ? menuui::alphaOf(kDangerU32, 30) : 0),
                    4.0f);
  dl->AddRectFilled(ImVec2(exitPos.x, exitPos.y + 9.0f),
                    ImVec2(exitPos.x + 2.0f, exitEnd.y - 9.0f),
                    exitLit ? kDangerU32 : menuui::alphaOf(kDangerU32, 90), 1.0f);
  const ImU32 dangerText = exitLit ? IM_COL32(250, 214, 206, 255)
                                   : menuui::alphaOf(kDangerU32, 190);
  drawPowerGlyph(dl, ImVec2(exitPos.x + 25.0f, exitPos.y + exitSize.y * 0.5f), 7.0f,
                 exitLit ? IM_COL32(250, 214, 206, 255) : menuui::alphaOf(kDangerU32, 150));
  dl->AddText(ImVec2(exitPos.x + 44.0f,
                     exitPos.y + (exitSize.y - ImGui::GetTextLineHeight()) * 0.5f),
              dangerText, exitLabel);
  if (exitPressed) requestAppExit();

  dl->AddLine(ImVec2(leftMargin, ruleY), ImVec2(leftMargin + contentW, ruleY),
              menuui::kHairline, 1.0f);

  // Колофон: версия слева и тихая ссылка повтора интро справа, на одной базовой линии.
  const std::string verTag = std::string("v") + kVersion;
  ImFont* footFont = m_mainMenuFont ? m_mainMenuFont : ImGui::GetFont();
  const float footSize = 15.0f;
  dl->AddText(footFont, footSize, ImVec2(leftMargin, footBase - 10.0f),
              ImGui::GetColorU32(menuui::kTextMute), verTag.c_str());
  const char* replayLabel = uiRu("Повторить интро", "Replay intro");
  const float replayW = footFont->CalcTextSizeA(footSize, 10000.0f, 0.0f, replayLabel).x;
  const ImVec2 replayPos(leftMargin + contentW - replayW, footBase - 11.0f);
  ImGui::SetCursorPos(ImVec2(replayPos.x - 4.0f, replayPos.y - 4.0f));
  const bool replayPressed = ImGui::InvisibleButton("mainmenu_replay", ImVec2(replayW + 16.0f, 28.0f));
  dl->AddText(footFont, footSize, replayPos,
              (ImGui::IsItemHovered() || ImGui::IsItemFocused()) ? menuui::kAccentU32
                                     : menuui::alphaOf(menuui::kActionSubtitle, 200),
              replayLabel);
  if (replayPressed && !m_exitSequence) {
    startIntroPlayback();
    m_audio.playBlip();
  }

  if (m_exitSequence) {
    // На время анимации мышь перехвачена, чтобы повторный клик не породил второй проход.
    ImGui::SetCursorPos(ImVec2(0.0f, 0.0f));
    ImGui::InvisibleButton("mainmenu_exit_blocker", ImVec2(screenW, screenH));
    drawPowerDownSequence(dl, ImVec2(0.0f, 0.0f), ImVec2(screenW, screenH), m_exitTimer);
  }

  // Горячие клавиши.
  ImGuiIO& io = ImGui::GetIO();
  if (m_menuPage == 0 && !io.WantTextInput && !m_exitSequence) {
    if (ImGui::IsKeyPressed(ImGuiKey_N)) {
      m_audio.playJump();
      m_hasStartedFlight = true;
      startNewAdventure();
    } else if (ImGui::IsKeyPressed(ImGuiKey_F)) {
      m_hasStartedFlight = true;
      requestCloseMenu();
    } else if (ImGui::IsKeyPressed(ImGuiKey_W)) {
      m_menuPage = 6;
      m_pageTransitionTimer = 0.0f;
      m_audio.playBlip();
    } else if (ImGui::IsKeyPressed(ImGuiKey_S)) {
      m_menuPage = 1;
      m_pageTransitionTimer = 0.0f;
      m_audio.playBlip();
    } else if (ImGui::IsKeyPressed(ImGuiKey_A)) {
      m_menuPage = 5;
      m_pageTransitionTimer = 0.0f;
      m_audio.playBlip();
    } else if (ImGui::IsKeyPressed(ImGuiKey_I)) {
      startIntroPlayback();
      m_audio.playBlip();
    }
  }

  if (mainMenuFontPushed) ImGui::PopFont();
  ImGui::SetWindowFontScale(1.0f);
  ImGui::End();
}

void AppGL::menuGoBack() {
  m_storyOpen = false;
  m_codexOpen = false;
  const int previous = m_prevMenuPage;
  m_prevMenuPage = 0;
  m_menuPage = (previous > 0 && previous != m_menuPage) ? previous : 0;
  m_pageTransitionTimer = 0.0f;
  m_audio.playBlip();
}

void AppGL::drawMenu() {
  const bool fontPushed = modernPushFont();
  ImGuiIO& io = ImGui::GetIO();
  const float screenW = io.DisplaySize.x;
  const float screenH = io.DisplaySize.y;

  // 1. Кинематографичный живой фон Interstellar
  drawMainMenuBackground(screenW, screenH);

  m_radarLockTimer += io.DeltaTime;
  m_pageTransitionTimer += io.DeltaTime;
  if (m_menuBooting) {
    m_menuBootTimer += io.DeltaTime;
    if (m_menuBootTimer >= 0.20f) {
      m_menuBooting = false;
    }
  }
  if (m_menuClosing) {
    m_menuCloseTimer += io.DeltaTime;
    if (m_menuCloseTimer >= 0.09f) {
      m_inMenu = false;
      m_menuClosing = false;
      m_menuCloseTimer = 0.0f;
      if (!m_benchmarkMode && !m_slidesOpen) {
        startEntryTransitionVideo();
      }
    }
  }

  if (m_menuPage != 0) g_heroKeyElapsed = 0.0f;  // возврат в hero покажет подсказки снова

  // 2. Страница 0: Полноэкранный кинематографичный AAA Main Menu Hero
  if (m_menuPage == 0) {
    drawMainMenuHero(screenW, screenH);
    if (fontPushed) ImGui::PopFont();
    drawPatchNotesModal();
    return;
  }

  ImVec2 menuCenter(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);

  // Фиксированный монолитный белый аэрокосмический корпус для всех экранов
  const float termW = std::min(1180.0f, std::max(280.0f, io.DisplaySize.x * 0.94f));
  const float termH = std::min(std::clamp(io.DisplaySize.y * 0.92f, 240.0f, 740.0f),
                               std::max(240.0f, io.DisplaySize.y - 16.0f));
  // Вкладки живут отдельной плашкой слева НАД окном терминала (не в его шапке):
  // 40px высоты плашки + 8px зазор, окно терминала ниже на tabsBarH.
  const float tabsBarH = 48.0f;
  const float winH = std::max(160.0f, termH - tabsBarH);
  const float blockLeftX = menuCenter.x - termW * 0.5f;
  const float blockTopY = menuCenter.y - termH * 0.5f;

  ImGuiWindowFlags menuFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                               ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse;

  // Отдельная плашка вкладок слева над окном терминала — вне его корпуса,
  // на прозрачном фоне поверх арта (раньше вкладки были в шапке окна справа).
  {
    const char* tabLabels[4] = {
        uiRu("МЕНЮ", "MAIN"), uiRu("НАСТРОЙКИ", "SETTINGS"),
        uiRu("АНГАР", "HANGAR"), uiRu("АРХИВ", "ARCHIVE")};
    const int tabPages[4] = {0, 1, 6, 5};
    const float tabH = 32.0f;
    ImGui::SetNextWindowPos(ImVec2(blockLeftX, blockTopY), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(termW, tabsBarH - 8.0f), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 4.0f));
    const ImGuiWindowFlags tabsFlags =
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar;
    if (ImGui::Begin("##MenuTabs", nullptr, tabsFlags)) {
      ImGui::SetWindowFontScale(1.06f);
      ImDrawList* tdl = ImGui::GetWindowDrawList();
      auto headerTab = [&](const char* label, int pageIdx) {
        const ImVec2 ts = ImGui::CalcTextSize(label);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const ImVec2 size(ts.x + 26.0f, tabH);
        const ImVec2 p1(p.x + size.x, p.y + size.y);
        const bool pressed = ImGui::InvisibleButton(label, size);
        const bool hovered = ImGui::IsItemHovered();
        const bool focused = ImGui::IsItemFocused();
        const bool active = (m_menuPage == pageIdx) ||
                            (pageIdx == 5 && (m_menuPage == 2 || m_menuPage == 3 || m_menuPage == 4));
        if (active) {
          tdl->AddRectFilled(p, p1, IM_COL32(16, 34, 50, 215), 8.0f);
          tdl->AddRect(p, p1, menuui::alphaOf(menuui::kAccentU32, 120), 8.0f, 0, 1.0f);
        } else if (hovered || focused) {
          tdl->AddRectFilled(p, p1, IM_COL32(14, 25, 36, 180), 8.0f);
        }
        if (focused) {
          tdl->AddRect(ImVec2(p.x - 2.0f, p.y - 2.0f), ImVec2(p1.x + 2.0f, p1.y + 2.0f),
                       menuui::alphaOf(menuui::kAccentU32, 200), 10.0f, 0, 1.5f);
        }
        const ImU32 col = active ? ImGui::GetColorU32(menuui::kText)
                                 : ((hovered || focused) ? ImGui::GetColorU32(menuui::kTextDim)
                                                         : ImGui::GetColorU32(menuui::kTextMute));
        tdl->AddText(ImVec2(p.x + (size.x - ts.x) * 0.5f, p.y + (size.y - ts.y) * 0.5f), col, label);
        if (pressed && m_menuPage != pageIdx) {
          // Переход по вкладкам закрывает журнал/кодекс: иначе оверлей
          // остаётся висеть поверх другой страницы.
          m_storyOpen = false;
          m_codexOpen = false;
          m_prevMenuPage = 0;
          m_menuPage = pageIdx;
          m_pageTransitionTimer = 0.0f;
          m_audio.playBlip();
        }
      };
      ImGui::SetCursorPos(ImVec2(0.0f, 4.0f));
      for (int i = 0; i < 4; ++i) {
        if (i > 0) ImGui::SameLine(0.0f, 6.0f);
        headerTab(tabLabels[i], tabPages[i]);
      }
    }
    ImGui::End();
    ImGui::PopStyleVar();
  }

  // === Cold Obsidian Console Theme ===: обсидиановое стекло + бирюзовые акценты, без янтарной «радуги»
  const float winBgAlpha = (m_menuPage == 6) ? 0.0f : 0.96f;
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.012f, 0.020f, 0.030f, winBgAlpha));
  ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.47f, 0.63f, 0.71f, 0.20f));
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.07f, 0.14f, 0.22f, 0.85f));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.24f, 0.34f, 0.95f));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.13f, 0.32f, 0.44f, 1.00f));
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.90f, 0.95f, 0.99f, 1.00f));
  ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(0.25f, 0.40f, 0.52f, 0.50f));
  ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.05f, 0.10f, 0.16f, 0.90f));
  ImGui::PushStyleColor(ImGuiCol_CheckMark, ImVec4(0.36f, 0.80f, 0.98f, 1.00f));
  ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(0.24f, 0.52f, 0.68f, 1.00f));
  ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(0.36f, 0.80f, 0.98f, 1.00f));
  ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.10f, 0.26f, 0.38f, 0.90f));
  ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.15f, 0.38f, 0.52f, 0.98f));
  ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.20f, 0.50f, 0.66f, 1.00f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 5.0f));
  // Позиция/размер главного окна — непосредственно перед его Begin:
  // pending-настройки ImGui одни, окно вкладок выше перехватило бы их.
  ImGui::SetNextWindowPos(
      ImVec2(menuCenter.x, blockTopY + tabsBarH + winH * 0.5f), ImGuiCond_Always,
      ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(termW, winH), ImGuiCond_Always);
  ImGui::Begin("MainMenu", nullptr, menuFlags);
  ImGui::SetWindowFontScale(1.06f);

  // ==========================================
  // ТЁМНАЯ СТЕКЛЯННАЯ ШАПКА (АКТИВНА НА ВСЕХ СТРАНИЦАХ)
  // ==========================================
  {
    ImDrawList* tdl = ImGui::GetWindowDrawList();
    const ImVec2 tpos = ImGui::GetCursorScreenPos();
    const float gw = ImGui::GetContentRegionAvail().x;
    const float headerH = 52.0f;

    tdl->AddRectFilled(ImVec2(tpos.x - 4.0f, tpos.y - 4.0f),
                       ImVec2(tpos.x + gw + 4.0f, tpos.y + headerH),
                       menuui::kNavBg, 5.0f);
    tdl->AddLine(ImVec2(tpos.x - 4.0f, tpos.y + headerH),
                 ImVec2(tpos.x + gw + 4.0f, tpos.y + headerH),
                 menuui::kRuleU32, 1.0f);

    // Бренд: акцентный тик, имя модуля и системная подпись.
    // Вкладок в шапке больше нет — они отдельной плашкой над окном (см. ##MenuTabs).
    tdl->AddRectFilled(ImVec2(tpos.x + 12.0f, tpos.y + 16.0f),
                       ImVec2(tpos.x + 14.0f, tpos.y + 36.0f),
                       menuui::kAccentU32, 1.0f);
    tdl->AddText(ImVec2(tpos.x + 24.0f, tpos.y + 11.0f),
                 ImGui::GetColorU32(menuui::kText), "ASTRO-VOYAGER");
    tdl->AddText(ImVec2(tpos.x + 24.0f, tpos.y + 29.0f),
                 ImGui::GetColorU32(menuui::kTextMute),
                 uiRu("СМК-01 // МОДУЛЬ ЕГОРКИ", "SMK-01 // EGOR MODULE"));

    ImGui::SetCursorScreenPos(ImVec2(tpos.x, tpos.y + headerH + 8.0f));
  }

  const float availH = ImGui::GetContentRegionAvail().y;
  // Резервируем место под нижнюю аппаратную планку переключателей
  // Резерв под закреплённую строку «назад» (36+6) и нижнюю планку тумблеров (~44px).
  const float colAreaH = std::max(120.0f, availH - 88.0f);

  const bool workshopPage = (m_menuPage == 6);
  ImGui::PushStyleColor(ImGuiCol_ChildBg,
                        workshopPage ? ImVec4(0.0f, 0.0f, 0.0f, 0.0f)
                                     : ImVec4(0.024f, 0.043f, 0.063f, 0.88f));
  ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.47f, 0.63f, 0.71f, 0.30f));
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);

  if (m_menuPage == 1) {
    if (ImGui::BeginChild("##pageSettings", ImVec2(-1.0f, colAreaH), true)) {
      pageHeading(m_headingFont, "02", uiRu("НАСТРОЙКИ", "SETTINGS"),
                  uiRu("Изображение, корабль, управление и звук",
                       "Graphics, ship, controls and audio"));

      RenderSettings& menuSettings = m_sceneManager->getSettings();
      bool menuChanged = false;
      bool presetJustApplied = false;  // клик пресета не должен сбрасываться в Custom в конце кадра

      // Пресеты графики общие для быстрых настроек и вкладки «Графика».
      const float qBtnW =
          (ImGui::GetContentRegionAvail().x - 3.0f * ImGui::GetStyle().ItemSpacing.x) / 4.0f;
      const bool richPlanet = menuSettings.planetRelief && menuSettings.planetAtmosphere &&
                              menuSettings.planetHiResMesh;
      const PerfPreset presetNow = m_sceneManager->getPreset();
      auto presetBtn = [&](const char* label, bool active) {
        if (active) {
          ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.55f, 0.72f, 0.95f));
          ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.03f, 0.08f, 0.12f, 1.0f));
        }
        const bool pressed = ImGui::Button(label, ImVec2(qBtnW, 28.0f));
        if (pressed) presetJustApplied = true;
        if (active) ImGui::PopStyleColor(2);
        return pressed;
      };

      // Быстрые настройки: то, ради чего в меню заходят чаще всего, — на первом экране.
      menuSection(m_headingFont, uiRu("Быстрые настройки", "QUICK SETTINGS"));
      {
        // Подпись — фиксированная колонка слева, слайдер — справа от неё:
        // раньше подпись ImGui рисовал в конце длинного фрейма, и ползунок
        // оказывался в ~240px от своей подписи (главная претензия дизайнера).
        const float quickAvail = ImGui::GetContentRegionAvail().x;
        const char* quickVolText = uiRu("Общая громкость", "Master volume");
        const char* quickSensText =
            uiRu("Чувствительность мыши (1.00 — обычная)", "Mouse sensitivity (1.00 — normal)");
        const float quickLabelW =
            std::max(ImGui::CalcTextSize(quickVolText).x, ImGui::CalcTextSize(quickSensText).x);
        const float quickLabelCol =
            std::min(quickLabelW + 12.0f, std::max(200.0f, quickAvail * 0.45f));
        const float quickSliderW = std::max(120.0f, quickAvail - quickLabelCol - 8.0f);
        ImGui::TextUnformatted(quickVolText);
        ImGui::SameLine(quickLabelCol);
        ImGui::SetNextItemWidth(quickSliderW);
        if (ImGui::SliderInt("##quickVol", &m_audioVolume, 0, 100, "%d%%")) {
          m_audio.setVolume(static_cast<float>(m_audioVolume) / 100.0f);
        }
        ImGui::TextUnformatted(quickSensText);
        ImGui::SameLine(quickLabelCol);
        ImGui::SetNextItemWidth(quickSliderW);
        ImGui::SliderFloat("##quickSens", &m_mouseSensitivity, 0.3f, 3.0f, "%.2f");
        ImGui::PushID("quickPresets");
        if (presetBtn("Ultra", presetNow == PerfPreset::Ultra && richPlanet && m_aaMode == 1)) {
          m_sceneManager->applyPreset(PerfPreset::Ultra);
          menuSettings.planetRelief = true;
          menuSettings.planetAtmosphere = true;
          menuSettings.planetHiResMesh = true;
          m_sceneManager->setFxaa(true);
          m_aaMode = 1;
          menuChanged = true;
        }
        ImGui::SameLine();
        if (presetBtn("High", presetNow == PerfPreset::Med && richPlanet && m_aaMode == 1)) {
          m_sceneManager->applyPreset(PerfPreset::Med);
          menuSettings.planetRelief = true;
          menuSettings.planetAtmosphere = true;
          menuSettings.planetHiResMesh = true;
          m_sceneManager->setFxaa(true);
          m_aaMode = 1;
          menuChanged = true;
        }
        ImGui::SameLine();
        if (presetBtn("Balanced", presetNow == PerfPreset::Med && richPlanet && m_aaMode == 0)) {
          m_sceneManager->applyPreset(PerfPreset::Med);
          menuSettings.planetRelief = true;
          menuSettings.planetAtmosphere = true;
          menuSettings.planetHiResMesh = true;
          m_sceneManager->setFxaa(false);
          m_aaMode = 0;
          menuChanged = true;
        }
        ImGui::SameLine();
        if (presetBtn("Fast", presetNow == PerfPreset::Low && !richPlanet && m_aaMode == 0)) {
          m_sceneManager->applyPreset(PerfPreset::Low);
          menuSettings.planetRelief = false;
          menuSettings.planetAtmosphere = false;
          menuSettings.planetHiResMesh = false;
          m_sceneManager->setFxaa(false);
          m_aaMode = 0;
          menuChanged = true;
        }
        ImGui::PopID();
      }
      ImGui::Spacing();

      ImGui::PushStyleColor(ImGuiCol_Tab, ImVec4(0.05f, 0.09f, 0.14f, 0.55f));
      ImGui::PushStyleColor(ImGuiCol_TabHovered, ImVec4(0.10f, 0.22f, 0.32f, 0.85f));
      ImGui::PushStyleColor(ImGuiCol_TabActive, ImVec4(0.08f, 0.20f, 0.30f, 0.95f));
      ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, 4.0f);
      if (ImGui::BeginTabBar("##SettingsTabs", ImGuiTabBarFlags_None)) {
        if (ImGui::BeginTabItem(uiRu("Графика", "Graphics"))) {
          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Фон главного меню", "Main menu background"));
          const char* backgroundNames[] = {
              uiRu("Чёрная дыра (анимация)", "Black hole (animated)"),
              uiRu("Голубая лагуна", "Celestial Lagoon"),
              uiRu("Багровый горизонт", "Crimson Horizon"),
              uiRu("Изумрудная туманность", "Emerald Sanctuary"),
              uiRu("Фиолетовый рубеж", "Violet Frontier")};
          ImGui::SetNextItemWidth(340.0f);
          if (ImGui::Combo(uiRu("Фон", "Background"), &m_menuBackground, backgroundNames, 5)) {
            menuChanged = true;
          }
          ImGui::TextColored(menuui::kTextDim, "%s",
                             uiRu("Новый фон появится сразу и сохранится вместе с профилем.",
                                  "The new background appears immediately and is saved with your profile."));
          if (m_menuBackground == 0) {
            ImGui::Spacing();
            if (ImGui::Checkbox(uiRu("Процедурный GPU-диск (0% CPU)", "Procedural GPU Disk (0% CPU)"),
                                &m_menuProceduralDisk)) {
              menuChanged = true;
            }
            ImGui::TextColored(menuui::kTextDim, "%s",
                               uiRu("Шейдерный аккреционный диск на GPU без распаковки 195 JPEG-кадров на CPU.",
                                    "Procedural GPU accretion disk with zero CPU JPEG decompression overhead."));
          }


          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Поверхности планет и атмосфера (v4.3.0)", "Planetary Surfaces & Atmosphere (v4.3.0)"));
          menuChanged |= ImGui::Checkbox(uiRu("LOD-сетка сферы (128x256 полигонов)", "Hi-Res Sphere LOD (128x256 mesh)"), &menuSettings.planetHiResMesh);
          menuChanged |= ImGui::Checkbox(uiRu("Топографический рельеф (FBM Bump Map)", "Topographic Relief (FBM Bump Map)"), &menuSettings.planetRelief);
          menuChanged |= ImGui::Checkbox(uiRu("Рэлеевская атмосфера (Rayleigh-Mie)", "Rayleigh-Mie Atmosphere Scattering"), &menuSettings.planetAtmosphere);

          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Трассировка лучей в ОТО (черные дыры)", "Ray tracing (black holes)"));
          const char* rayNames[] = {"Low", "Med", "Ultra", "Custom"};
          int rayPreset = static_cast<int>(m_sceneManager->getPreset());
          if (ImGui::Combo("Ray quality", &rayPreset, rayNames, 4)) {
            m_userOverrodePreset = true;
            m_benchmarking = false;
            if (rayPreset >= 0 && rayPreset <= 2) {
              m_sceneManager->applyPreset(static_cast<PerfPreset>(rayPreset));
            } else {
              m_sceneManager->setPreset(PerfPreset::Custom);
            }
          }
          if (ImGui::SliderFloat("Shell radius", &menuSettings.shellRadius, 10.0f,
                                 60.0f, "%.0f")) {
            menuChanged = true;
          }
          if (ImGui::SliderFloat("Step size", &menuSettings.stepSize, 0.01f, 0.12f,
                                 "%.3f")) {
            menuChanged = true;
          }
          if (ImGui::SliderInt("Max steps", &menuSettings.maxSteps, 100, 2000)) {
            menuChanged = true;
          }
          menuChanged |=
              ImGui::Checkbox("Ship reflections", &menuSettings.shipReflections);
          menuChanged |=
              ImGui::Checkbox("Sky gravitational redshift", &menuSettings.gravRedshift);
          menuChanged |=
              ImGui::Checkbox("Sky RKF45 adaptive march", &menuSettings.rkf45Adaptive);
          if (ImGui::SliderFloat(uiRu("Спин Керра (a/M)", "Kerr Spin (a/M)"),
                                 &menuSettings.kerrSpin, 0.0f, 0.998f, "%.3f")) {
            menuChanged = true;
          }
          if (ImGui::SmallButton("0.00 (Schwarzschild)")) {
            menuSettings.kerrSpin = 0.0f;
            menuChanged = true;
          }
          ImGui::SameLine();
          if (ImGui::SmallButton("0.70 (Kerr)")) {
            menuSettings.kerrSpin = 0.70f;
            menuChanged = true;
          }
          ImGui::SameLine();
          if (ImGui::SmallButton("0.998 (Gargantua)")) {
            menuSettings.kerrSpin = 0.998f;
            menuChanged = true;
          }
          if (ImGui::Checkbox(uiRu("Авто-спин Керра по каталогу ЧД",
                                   "Auto Kerr spin by BH catalog"),
                              &menuSettings.autoKerrSpin)) {
            if (menuSettings.autoKerrSpin && m_sceneManager &&
                m_sceneManager->getCurrentStation() &&
                m_sceneManager->getCurrentStation()->type == StationType::BlackHole) {
              menuSettings.kerrSpin = static_cast<float>(
                  std::clamp(m_sceneManager->getCurrentStation()->params.kerrSpin, 0.0, 0.998));
            }
            menuChanged = true;
          }

          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Сглаживание и экспозиция", "Anti-aliasing"));
          const char* aaNames[] = {"Off", "FXAA"};
          if (ImGui::Combo("AA mode", &m_aaMode, aaNames, 2)) {
            m_sceneManager->setFxaa(m_aaMode == 1);
          }
          float menuExposure = m_sceneManager->getExposure();
          if (ImGui::SliderFloat("Exposure", &menuExposure, 0.3f, 2.0f, "%.2f")) {
            m_sceneManager->setExposure(menuExposure);
            menuChanged = true;
          }

          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Кинематография и цветокоррекция (v4.4.0)", "Cinematography & Color Grading (v4.4.0)"));
          const char* menuGradeNames[] = {
            uiRu("Линейный / Raw Neutral", "Linear / Raw Neutral"),
            uiRu("Интерстеллар янтарь", "Interstellar Amber"),
            uiRu("Киберпанк неон", "Cyberpunk Neon"),
            uiRu("NASA Kodak Tri-X 400", "NASA Kodak Tri-X 400"),
            uiRu("Техниколор винтаж", "Technicolor Vintage")
          };
          menuChanged |= ImGui::Combo(uiRu("Цветокоррекция (LUT)", "Color Grade (LUT)"), &menuSettings.colorGrade, menuGradeNames, 5);
          menuChanged |= ImGui::SliderFloat(uiRu("Виньетка линзы", "Lens Vignette"), &menuSettings.filmicVignette, 0.0f, 1.0f, "%.2f");
          menuChanged |= ImGui::Checkbox(uiRu("Гравитационно-волновой интерферометр (GW)", "Gravitational Wave Detector (GW)"), &m_showGwDetector);

          ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(uiRu("Корабль", "Ship"))) {
          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Корпус и двигатели", "Ship"));
          const char* hullNames[] = {ship::kShipStyleNames[0], ship::kShipStyleNames[1],
                                     ship::kShipStyleNames[2], ship::kShipStyleNames[3],
                                     ship::kShipStyleNames[4]};
          int hullSel = m_shipStyle;
          if (ImGui::Combo("Hull", &hullSel, hullNames, ship::kShipStyleCount)) {
            setShipStyleNow(hullSel);
          }
          const char* engineNames[] = {"Red", "Ion", "Emerald", "Plasma"};
          ImGui::Combo("Engine", &menuSettings.enginePalette, engineNames, 4);

          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Интерьер 3D-кокпита (v4.2.0)", "3D Cockpit Interior (v4.2.0)"));
          ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "%s",
                             uiRu("Режим обзора: клавиша [V] переключает Кокпит / Корма / Обзор",
                                  "Camera view: [V] toggles Cockpit / Chase / Overview"));
          ImGui::TextColored(ImVec4(0.6f, 0.65f, 0.7f, 1.0f), "%s",
                             uiRu("В кабине активны: инерция перегрузок, фотохромное автозатемнение и коллиматорный HUD.",
                                  "Active in cockpit: G-force inertia, photochromic auto-tint and collimated HUD."));

          ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(uiRu("Полёт", "Flight"))) {
          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Сложность экспедиции", "Game"));
          const char* diffNames[] = {
              uiRu("Лёгкая", "Easy"), uiRu("Обычная", "Normal"), uiRu("Сложная", "Hard")};
          ImGui::SetNextItemWidth(340.0f);
          ImGui::Combo(uiRu("Сложность", "Difficulty"), &m_difficulty, diffNames, 3);
          const DifficultyTuning menuTune = difficultyTuning(m_difficulty);
          ImGui::SetWindowFontScale(0.85f);
          ImGui::TextColored(
              menuui::kTextDim,
              uiRu("Стоимость прыжка ×%.1f, дозаправка у звезды ×%.1f, радиация ×%.1f, подсказки: %s",
                   "Jump cost x%.1f, star refuel x%.1f, radiation x%.1f, hints: %s"),
              menuTune.jumpCostK, menuTune.starFuelK, menuTune.radiationK,
              menuTune.hints ? uiRu("вкл", "on") : uiRu("выкл", "off"));
          ImGui::SetWindowFontScale(1.06f);  // базовый масштаб задаётся в drawMenu

          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Небесные элементы", "Celestial elements"));
          menuChanged |= ImGui::Checkbox("Disk", &menuSettings.diskOn);
          menuChanged |= ImGui::Checkbox("Labels", &m_showLabels);
          bool menuOrbits = m_sceneManager->showOrbits();
          if (ImGui::Checkbox("Orbits", &menuOrbits)) {
            m_sceneManager->setShowOrbits(menuOrbits);
            menuChanged = true;
          }
          bool menuBelt = m_sceneManager->showBelt();
          if (ImGui::Checkbox("Belt", &menuBelt)) {
            m_sceneManager->setShowBelt(menuBelt);
            menuChanged = true;
          }
          ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(uiRu("Управление и Звук", "Controls & Audio"))) {
          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Управление", "Controls"));
          ImGui::SliderFloat("Mouse sensitivity", &m_mouseSensitivity, 0.3f, 3.0f,
                             "%.2f");
          ImGui::Checkbox("Invert look Y", &m_invertY);
          {
            struct KeyRow {
              const char* label;
              int* key;
            };
            const KeyRow keyRows[5] = {{uiRu("Колония", "Colony"), &m_keyColony},
                                       {uiRu("Режим камеры", "Camera view"), &m_keyView},
                                       {uiRu("Навигация", "Navigation"), &m_keyMap},
                                       {uiRu("Журнал", "Journal"), &m_keyJournal},
                                       {uiRu("Кинотур", "Cine tour"), &m_keyTour}};
            for (int i = 0; i < 5; ++i) {
              ImGui::TextUnformatted(keyRows[i].label);
              ImGui::SameLine(180.0f);
              const bool capturing = (m_captureKeyFor == i);
              const std::string keyLabel =
                  keyNameForCode(*keyRows[i].key) +
                  (capturing ? uiRu(" <нажмите клавишу>", " <press a key>") : "");
              const std::string btnId =
                  keyLabel + "##keybind" + std::to_string(i);
              if (ImGui::Button(btnId.c_str(), ImVec2(180.0f, 28.0f))) {
                m_captureKeyFor = capturing ? -1 : i;
              }
            }
            if (ImGui::Button(uiRu("Сбросить клавиши", "Reset keys"), ImVec2(160.0f, 28.0f))) {
              m_keyColony = 67;
              m_keyView = 86;
              m_keyMap = 78;
              m_keyJournal = 74;
              m_keyTour = 84;
              m_captureKeyFor = -1;
              menuChanged = true;
            }
          }

          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Горячие клавиши главного меню", "Main menu shortcuts"));
          const char* menuShortcuts[8][2] = {
              {"Enter", uiRu("Продолжить", "Continue")},
              {"N", uiRu("Новая экспедиция", "New expedition")},
              {"F", uiRu("Свободный полёт", "Free flight")},
              {"W", uiRu("Ангар моделей", "Model hangar")},
              {"S", uiRu("Настройки", "Settings")},
              {"A", uiRu("Архив и кодекс", "Archive & codex")},
              {"I", uiRu("Повторить интро", "Replay intro")},
              {"Esc", uiRu("Назад", "Back")},
          };
          const float shortcutsX = ImGui::GetCursorPosX();
          const float shortcutsY = ImGui::GetCursorPosY();
          const float shortcutsCol = ImGui::GetContentRegionAvail().x * 0.5f;
          for (int i = 0; i < 8; ++i) {
            ImGui::SetCursorPos(ImVec2(shortcutsX + (i % 2) * shortcutsCol,
                                       shortcutsY + (i / 2) * 24.0f));
            drawKeyHint(menuShortcuts[i][0], menuShortcuts[i][1]);
          }
          ImGui::SetCursorPosY(shortcutsY + 4.0f * 24.0f);

          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Геймпад / Контроллер (Steam Deck)", "Gamepad / Controller (Steam Deck)"));
          const bool padConn = m_gamepad.isConnected();
          ImGui::TextColored(padConn ? ImVec4(0.2f, 1.0f, 0.4f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f),
                             "%s: %s", uiRu("Статус контроллера", "Controller Status"),
                             padConn ? (m_gamepad.isGamepadActive() ? uiRu("Активен", "Active") : uiRu("Подключен (в режиме ожидания)", "Connected (Standby)"))
                                     : uiRu("Не обнаружен (используется клавиатура/мышь)", "Not detected (using Mouse/KB)"));

          float stickDz = m_gamepad.getStickDeadzone();
          if (ImGui::SliderFloat(uiRu("Мертвая зона стиков", "Stick Deadzone"), &stickDz, 0.05f, 0.40f, "%.2f")) {
            m_gamepad.setStickDeadzone(stickDz);
          }
          float trigDz = m_gamepad.getTriggerDeadzone();
          if (ImGui::SliderFloat(uiRu("Мертвая зона триггеров", "Trigger Deadzone"), &trigDz, 0.02f, 0.30f, "%.2f")) {
            m_gamepad.setTriggerDeadzone(trigDz);
          }
          int styleIdx = static_cast<int>(m_gamepad.getGamepadStyle());
          const char* styleNames[] = {"Xbox [A/B/X/Y]", "PlayStation (X/O/Square/Triangle)", "Steam Deck ([A/B], [View]/[Menu])", "Generic"};
          if (ImGui::Combo(uiRu("Стиль глифов", "Button Glyphs"), &styleIdx, styleNames, 4)) {
            m_gamepad.setGamepadStyle(static_cast<GamepadStyle>(styleIdx));
          }

          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Аудиосистема", "View and audio"));
          if (ImGui::SliderInt("Volume", &m_audioVolume, 0, 100)) {
            m_audio.setVolume(static_cast<float>(m_audioVolume) / 100.0f);
          }
          bool menuMuted = m_audio.isMuted();
          if (ImGui::Checkbox("Mute", &menuMuted)) {
            m_audio.toggleMute();
          }
          bool voiceEnabled = m_audio.isEgorkaVoiceEnabled();
          if (ImGui::Checkbox(uiRu("Голос бортового ИИ (Егорка-6)", "Ship AI Voice (Egorka-6)"), &voiceEnabled)) {
            m_audio.setEgorkaVoiceEnabled(voiceEnabled);
          }
          int densityIdx = static_cast<int>(m_audio.egorkaVoiceDensity());
          const char* densityNames[] = {
              uiRu("Полная (все реплики и авионика)", "Full (all cues & avionics)"),
              uiRu("Только критические (угрозы и тревоги)", "Critical Only (warnings & alarms)"),
              uiRu("Отключено", "Muted")};
          if (ImGui::Combo(uiRu("Плотность подсказок Егорки", "Egorka Voice Density"), &densityIdx, densityNames, 3)) {
            m_audio.setEgorkaVoiceDensity(static_cast<astro::AudioEngine::EgorkaVoiceDensity>(densityIdx));
          }
          float voiceVol = m_audio.egorkaVoiceVolume();
          if (ImGui::SliderFloat(uiRu("Громкость голоса ИИ", "AI Voice Volume"), &voiceVol, 0.0f, 1.0f, "%.2f")) {
            m_audio.setEgorkaVoiceVolume(voiceVol);
          }
          ImGui::SameLine();
          if (ImGui::Button(uiRu("Тест##settingsVoice", "Test Voice##settingsVoice"))) {
            if (!m_audio.isInitialized()) {
              m_audio.ensureInitialized();
              m_audio.setVolume(static_cast<float>(m_audioVolume) / 100.0f);
              m_audioWasInit = true;
            }
            m_audio.playEgorkaVoice(AudioEngine::EgorkaVoiceCue::SysOnline);
          }

          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Камера и FOV", "Camera"));
          menuChanged |= ImGui::SliderFloat("FOV", &menuSettings.fovDegrees, 30.0f,
                                            110.0f, "%.1f deg");
          ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(uiRu("Доступность", "Accessibility"))) {
          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Масштабирование интерфейса", "UI Scaling"));
          ImGui::TextColored(ImVec4(0.55f, 0.75f, 0.95f, 1.0f), "%s",
                             uiRu("Адаптация для экранов 2K/4K и комфортного чтения",
                                  "Adaptation for 2K/4K displays and readability"));
          if (ImGui::SliderFloat("UI Scale", &m_uiScale, 1.0f, 2.0f, "%.2fx")) {
            ImGui::GetIO().FontGlobalScale = m_uiScale;
          }
          const float btnW = 95.0f;
          if (ImGui::Button("100% (1.0x)", ImVec2(btnW, 0.0f))) { m_uiScale = 1.0f; ImGui::GetIO().FontGlobalScale = 1.0f; }
          ImGui::SameLine();
          if (ImGui::Button("125% (1.25x)", ImVec2(btnW, 0.0f))) { m_uiScale = 1.25f; ImGui::GetIO().FontGlobalScale = 1.25f; }
          ImGui::SameLine();
          if (ImGui::Button("150% (1.5x)", ImVec2(btnW, 0.0f))) { m_uiScale = 1.5f; ImGui::GetIO().FontGlobalScale = 1.5f; }

          if (ImGui::Button("175% (1.75x)", ImVec2(btnW, 0.0f))) { m_uiScale = 1.75f; ImGui::GetIO().FontGlobalScale = 1.75f; }
          ImGui::SameLine();
          if (ImGui::Button("200% (2.0x)", ImVec2(btnW, 0.0f))) { m_uiScale = 2.0f; ImGui::GetIO().FontGlobalScale = 2.0f; }
          ImGui::SameLine();
          if (ImGui::Button(uiRu("Сброс", "Reset"), ImVec2(btnW, 0.0f))) { m_uiScale = 1.0f; ImGui::GetIO().FontGlobalScale = 1.0f; }

          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Цветовые палитры (Дальтонизм)", "Color Palettes (Colorblind)"));
          const char* palNames[] = {
            "Default (Cyan / Amber)",
            "Protanopia (Blue / Yellow - Red-blind)",
            "Deuteranopia (Cyan / Orange - Green-blind)",
            "Tritanopia (Teal / Rose - Blue-blind)",
            "High Contrast (Monochrome / Yellow - WCAG AAA)"
          };
          ImGui::Combo(uiRu("Режим палитры", "Palette Mode"), &m_colorblindMode, palNames, 5);

          AccessiblePalette curPal = getAccessiblePalette(m_colorblindMode);
          ImGui::TextUnformatted(uiRu("Образцы цветов палитры:", "Palette Color Swatches:"));
          auto drawSwatch = [](const char* name, const Vec3& col, bool last = false) {
            ImGui::ColorButton(name, ImVec4(static_cast<float>(col.x), static_cast<float>(col.y), static_cast<float>(col.z), 1.0f),
                               ImGuiColorEditFlags_NoTooltip, ImVec2(24, 24));
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", name);
            if (!last) ImGui::SameLine();
          };
          drawSwatch("Primary", curPal.primary);
          drawSwatch("Secondary", curPal.secondary);
          drawSwatch("Warning", curPal.warning);
          drawSwatch("Hazard", curPal.hazard);
          drawSwatch("Success", curPal.success, true);
          ImGui::NewLine();

          ImGui::Spacing();
          menuSection(m_headingFont, uiRu("Аудио-визуальные сигналы", "Audio-Visual Cues"));
          ImGui::Checkbox(uiRu("Звуковой сигнал авионики при сближении со станцией",
                               "Avionics audio cue on docking proximity"), &m_audioProximityCue);
          ImGui::Checkbox(uiRu("Высококонтрастный прицел (увеличенная толщина)",
                               "High contrast reticle (thicker crosshair)"), &m_highContrastReticle);
          ImGui::Checkbox(uiRu("Zero-UI: Контекстный HUD полета (скрывать интерфейс в круизе)",
                               "Zero-UI: Contextual Flight HUD (auto-hide in cruise)"), &m_zeroUiMode);
          ImGui::Checkbox(uiRu("Авто-скрытие панелей классического HUD в полёте (появление при движении мыши, краю экрана или контексте)",
                               "Auto-hide classic HUD panels in flight (appear on mouse move, screen edge or context)"), &m_autoHideHudChrome);

          ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
      }
      ImGui::PopStyleVar();
      ImGui::PopStyleColor(3);
      if (menuChanged && !presetJustApplied) {
        m_userOverrodePreset = true;
        m_benchmarking = false;
        m_sceneManager->setPreset(PerfPreset::Custom);
      }

      ImGui::Spacing();
    }
    ImGui::EndChild();
  } else if (m_menuPage == 2) {
    if (ImGui::BeginChild("##pageHelp", ImVec2(-1.0f, colAreaH), true)) {
      pageHeading(m_headingFont, "03", uiRu("БОРТОВАЯ СПРАВКА", "AVIONICS HELP"),
                  uiRu("Управление, процедуры и горячие клавиши",
                       "Controls, procedures and hotkeys"));
      drawHelpContent();
    }
    ImGui::EndChild();
  } else if (m_menuPage == 3) {
    if (ImGui::BeginChild("##pageVersion", ImVec2(-1.0f, colAreaH), true)) {
      const std::string verSubtitle =
          std::string("ASTRO-VOYAGER v") + kVersion + " — " +
          uiRu("чёрные дыры Керра, колонии и ремастеры кораблей",
               "Kerr black holes, colonies and ship remasters");
      pageHeading(m_headingFont, "05", uiRu("ПРИМЕЧАНИЯ К ВЫПУСКУ", "RELEASE NOTES"),
                  verSubtitle.c_str());

      auto releaseHeading = [&](const char* title) {
        ImGui::Spacing();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float lineH = ImGui::GetTextLineHeight();
        dl->AddRectFilled(p, ImVec2(p.x + 2.0f, p.y + lineH),
                          menuui::kAccentU32, 1.0f);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10.0f);
        if (m_headingFont) ImGui::PushFont(m_headingFont);
        ImGui::TextColored(menuui::kAccent, "%s", title);
        if (m_headingFont) ImGui::PopFont();
        const float lineY = ImGui::GetCursorScreenPos().y + 2.0f;
        dl->AddLine(ImVec2(p.x, lineY),
                    ImVec2(p.x + ImGui::GetContentRegionAvail().x, lineY),
                    menuui::kHairline, 1.0f);
        ImGui::Spacing();
      };

      auto releaseBullet = [&](const char* text) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float baseX = ImGui::GetCursorPosX();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        dl->AddCircleFilled(ImVec2(p.x + 3.0f, p.y + ImGui::GetTextLineHeight() * 0.45f),
                            2.0f, menuui::kAccentU32, 12);
        ImGui::SetCursorPosX(baseX + 14.0f);
        const float wrapX = baseX + 14.0f +
                            std::min(ImGui::GetContentRegionAvail().x, 920.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, menuui::kText);
        ImGui::PushTextWrapPos(wrapX);
        ImGui::TextWrapped("%s", text);
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::SetCursorPosX(baseX);
        ImGui::Spacing();
      };

      if (ImGui::BeginTabBar("##PatchNotesTabsTerminal")) {
        if (ImGui::BeginTabItem(uiRu("Что нового (v5.1.17)", "What's New (v5.1.17)"))) {
          releaseHeading(uiRu("01  Вращающиеся чёрные дыры Керра и события глубокого космоса",
                              "01  Kerr Rotating Black Holes & Deep Space Events"));
          releaseBullet(uiRu("Параметр спина, эргосфера, тень Бардина и увлечение систем отсчёта Лензе–Тирринга.",
                             "Spin parameter, ergosphere, Bardeen shadow and Lense–Thirring frame dragging."));
          releaseBullet(uiRu("Случайные встречи: сигналы SOS, блуждающие астероиды и зонды-реликты с радар-сканером.",
                             "Emergent encounters: SOS signals, rogue asteroids and relic probes with a radar scanner."));

          releaseHeading(uiRu("02  Кинематографичное главное меню",
                              "02  Cinematic Main Menu"));
          releaseBullet(uiRu("Пять сцен отлёта от каждого фона меню и живой аккреционный диск при наведении на пункты.",
                             "Five exit departure sequences, one per menu background, and a live accretion disk on hover."));
          releaseBullet(uiRu("Быстрые настройки громкости, чувствительности мыши и качества графики — на первом экране настроек.",
                             "Quick volume, mouse sensitivity and graphics-quality controls on the first settings screen."));

          releaseHeading(uiRu("03  Колонии: районы, посадка и энергосеть",
                              "03  Colonies: Districts, Landing & Power Grid"));
          releaseBullet(uiRu("Девять функциональных районов поселения с дорогами к хабам и столичным центром.",
                             "Nine functional settlement districts with hub roads and a capital civic anchor."));
          releaseBullet(uiRu("Здания стоят на локальной нормали поверхности; электросеть видна только вблизи.",
                             "Buildings sit on the local surface normal; the power grid appears only up close."));

          releaseHeading(uiRu("04  Ремастеры кораблей",
                              "04  Ship Remasters"));
          releaseBullet(uiRu("Interstellar Ark: закрытый герметичный барабан, бронированный командный модуль, полые сопла.",
                             "Interstellar Ark: closed pressure drum, armored command module, hollow engine bells."));
          releaseBullet(uiRu("Ring Ship: усиленные кольца варпа, бронированные обтекатели и ребристая корма.",
                             "Ring Ship: reinforced warp rings, armored fairings and a ribbed stern cluster."));

          releaseHeading(uiRu("05  Оптимизация ассетов",
                              "05  Asset Optimization"));
          releaseBullet(uiRu("Пакет моделей сжат с 3,47 ГБ до ~228 МБ без потери качества; загрузчик моделей усилен валидацией.",
                             "Model pack shrunk from 3.47 GB to ~228 MB without quality loss; model loader validation hardened."));
          ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(uiRu("Хронология (v4.5 - v4.7)", "History (v4.5 - v4.7)"))) {
          releaseHeading(uiRu("v4.7.0  Экстремальные релятивистские явления",
                              "v4.7.0  Extreme Relativistic Phenomena"));
          releaseBullet(uiRu("Приливное разрушение звезды AT2019qiz с дебрис-диском и релятивистской аккреционной вспышкой.",
                             "Tidal disruption of AT2019qiz with a debris stream and relativistic accretion flare."));
          releaseBullet(uiRu("Звёздные ясли «Столпы Творения» (M16) с ионизационными фронтами и глобулами EGGs.",
                             "Pillars of Creation (M16) with photo-evaporation fronts and evaporating gaseous globules."));
          releaseBullet(uiRu("Пульсарный ветер Крабовидной туманности с тороидальным магнитным полем и релятивистскими виспами.",
                             "Crab Nebula pulsar wind with a toroidal magnetic field and relativistic synchrotron wisps."));

          releaseHeading(uiRu("v4.6.0  Астрофизика сверхновых и радиопереговоры",
                              "v4.6.0  Astrophysics & Bridge Chatter"));
          releaseBullet(uiRu("Внегалактическая сверхновая SN 1987A с тройным световым кольцом и радиоактивным распадом.",
                             "Extragalactic Supernova SN 1987A with a triple light ring and radioactive decay."));
          releaseBullet(uiRu("Килоновая GW170817: слияние нейтронных звёзд и синтез тяжёлых элементов r-процесса.",
                             "Kilonova GW170817: neutron-star merger and r-process heavy-element synthesis."));
          releaseBullet(uiRu("Сюжетные радиопереговоры экипажа при сближении с ключевыми космическими объектами.",
                             "Narrative crew radio chatter when approaching major celestial destinations."));

          releaseHeading(uiRu("v4.5.0  Романтическая линия и диалоги",
                              "v4.5.0  Story Romance & Dialogues"));
          releaseBullet(uiRu("Романтические диалоги и воспоминания Егорки в сюжетном журнале и слайдах.",
                             "Romantic dialogues and Egorka's personal memories in the story journal and slides."));
          ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem(uiRu("План версий (Roadmap)", "Milestone Roadmap"))) {
          releaseHeading(uiRu("Жизненный цикл Astro Voyager",
                              "Astro Voyager Release Lifecycle"));
          releaseBullet(uiRu("v1.0 - v4.1  Pre-Alpha: физика, чёрные дыры, Солнечная система и прототип сюжетной кампании.",
                             "v1.0 - v4.1  Pre-Alpha: physics, black holes, Solar system and story campaign prototype."));
          releaseBullet(uiRu("v4.2 - v4.4  Alpha & Beta: 3D-кокпит, PBR планет, атмосфера, кинорежим и гравитационно-волновой интерферометр.",
                             "v4.2 - v4.4  Alpha & Beta: 3D cockpit, planetary PBR, atmosphere, cinematography and GW interferometer."));
          releaseBullet(uiRu("v4.5 - v4.7  Astrophysics Suite: романтика, сверхновые, килоновые, TDE, Столпы Творения и пульсарный ветер.",
                             "v4.5 - v4.7  Astrophysics Suite: romance, supernovae, kilonovae, TDE, Pillars of Creation and Crab pulsar wind."));
          releaseBullet(uiRu("v4.8.0  Science & Zettelkasten: научные высадки, XRF-спектрометрия, граф знаний и семь финалов.",
                             "v4.8.0  Science & Zettelkasten: landings, XRF spectrometry, knowledge graph and seven endings."));
          releaseBullet(uiRu("v5.1 - v5.3  Релизная полировка: Керр, районы колоний, ремастеры кораблей; подготовка первого релиза на игровые площадки.",
                             "v5.1 - v5.3  Release polish: Kerr, colony districts, ship remasters; first store release in preparation."));
          ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
      }

    }
    ImGui::EndChild();
  } else if (m_menuPage == 5) {
    if (ImGui::BeginChild("##pageArchive", ImVec2(-1.0f, colAreaH), true)) {
      pageHeading(m_headingFont, "06", uiRu("АРХИВ И КОДЕКС", "ARCHIVE & CODEX"),
                  uiRu("Журнал, кодекс, голоса и справка",
                       "Journal, codex, voices and help"));

      auto archiveOverlay = [&](const char* label, const char* hint, bool& openFlag) {
        const float rowW = ImGui::GetContentRegionAvail().x;
        if (drawMenuAction(label, ImVec2(rowW, 48.0f), false, hint)) {
          m_prevMenuPage = 5;
          if (&openFlag == &m_storyOpen) m_codexOpen = false;
          else m_storyOpen = false;
          openFlag = true;
          m_audio.playBlip();
        }
        ImGui::Dummy(ImVec2(0.0f, 4.0f));
      };

      auto archiveEntry = [&](const char* label, const char* hint, int pageIdx) {
        const float rowW = ImGui::GetContentRegionAvail().x;
        if (drawMenuAction(label, ImVec2(rowW, 48.0f), false, hint)) {
          m_storyOpen = false;
          m_codexOpen = false;
          m_prevMenuPage = m_menuPage;
          m_menuPage = pageIdx;
          m_pageTransitionTimer = 0.0f;
          m_audio.playBlip();
        }
        ImGui::Dummy(ImVec2(0.0f, 4.0f));
      };

      archiveOverlay(uiRu("БОРТОВОЙ ЖУРНАЛ", "PILOT LOGBOOK"),
                     uiRu("Хроника экспедиции", "Expedition chronicle"), m_storyOpen);
      archiveOverlay(uiRu("КОДЕКС ОТКРЫТИЙ", "DISCOVERY CODEX"),
                     uiRu("Открытия и наука", "Discoveries and science"), m_codexOpen);
      archiveEntry(uiRu("КАТАЛОГ ГОЛОСОВ ЭКИПАЖА", "CREW VOICE ARCHIVE"),
                   uiRu("Реплики экипажа", "Crew voice lines"), 4);
      archiveEntry(uiRu("БОРТОВАЯ СПРАВКА И УПРАВЛЕНИЕ", "HELP & FLIGHT CONTROLS"),
                   uiRu("Клавиши и процедуры", "Keys and procedures"), 2);
      archiveEntry(uiRu("ПРИМЕЧАНИЯ К ВЫПУСКУ", "RELEASE NOTES"),
                   uiRu("История изменений", "Changelog"), 3);

    }
    ImGui::EndChild();
  } else if (m_menuPage == 4) {
    drawVoiceCatalogPage(colAreaH);
  } else if (m_menuPage == 6) {
    drawWorkshopPage(colAreaH);
  } else {
    if (ImGui::BeginChild("##pageFallback", ImVec2(-1.0f, colAreaH), true)) {
      pageHeading(m_headingFont, "03", uiRu("БОРТОВАЯ СПРАВКА", "AVIONICS HELP"),
                  uiRu("Управление, процедуры и горячие клавиши",
                       "Controls, procedures and hotkeys"));
      drawHelpContent();
    }
    ImGui::EndChild();
  }
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(2);

  // Закреплённая строка: «назад» всегда видна без прокрутки страницы.
  ImGui::Dummy(ImVec2(0.0f, 6.0f));
  {
    const ImVec2 footerRowPos = ImGui::GetCursorScreenPos();
    const float footerAvailW = ImGui::GetContentRegionAvail().x;
    const char* backLabel = uiRu("Назад в главное меню", "Back to main menu");
    int backDest = 0;
    if (m_menuPage == 2 || m_menuPage == 3 || m_menuPage == 4) {
      backLabel = uiRu("Назад в архив", "Back to archive");
      backDest = 5;
    }
    if (drawBackRow(backLabel)) {
      m_storyOpen = false;
      m_codexOpen = false;
      m_prevMenuPage = (backDest == 5) ? 5 : m_menuPage;
      m_menuPage = backDest;
      m_pageTransitionTimer = 0.0f;
      m_audio.playBlip();
    }
    if (m_menuPage == 1) {
      ImGui::SetCursorScreenPos(ImVec2(footerRowPos.x + std::max(0.0f, footerAvailW - 308.0f),
                                       footerRowPos.y));
      if (ImGui::Button(uiRu("Сохранить (F9)", "Save (F9)"), ImVec2(150.0f, 36.0f))) {
        saveProfileNow(false);
      }
      ImGui::SameLine();
      if (ImGui::Button(uiRu("Загрузить (F10)", "Load (F10)"), ImVec2(150.0f, 36.0f))) {
        loadProfileNow(false);
      }
      if (!m_saveStatus.empty()) {
        drawTextClipped(ImGui::GetWindowDrawList(),
                        ImVec2(footerRowPos.x + 348.0f, footerRowPos.y + 9.0f),
                        IM_COL32(102, 199, 158, 255), m_saveStatus.c_str(),
                        std::max(0.0f, footerAvailW - 348.0f - 316.0f));
      }
      ImGui::SetCursorScreenPos(ImVec2(footerRowPos.x, footerRowPos.y + 36.0f));
    }
  }
  ImGui::Dummy(ImVec2(0.0f, 2.0f));

  // ==========================================
  // НИЖНЯЯ ПАНЕЛЬ: АППАРАТНЫЕ ТУМБЛЕРЫ И СВЕТОДИОДЫ (АКТИВНА НА ВСЕХ СТРАНИЦАХ)
  // ==========================================
  ImGui::Dummy(ImVec2(0.0f, 4.0f));
  {
    ImDrawList* sdl = ImGui::GetWindowDrawList();
    const ImVec2 sp = ImGui::GetCursorScreenPos();
    sdl->AddLine(ImVec2(sp.x, sp.y), ImVec2(sp.x + ImGui::GetContentRegionAvail().x, sp.y),
                 menuui::kHairline, 1.0f);
  }
  ImGui::Dummy(ImVec2(0.0f, 6.0f));

  {
    const float barW = ImGui::GetContentRegionAvail().x;
    if (m_menuPage == 6) {
      ImDrawList* bdl = ImGui::GetWindowDrawList();
      const ImVec2 bpos = ImGui::GetCursorScreenPos();
      bdl->AddRectFilled(ImVec2(bpos.x - 4.0f, bpos.y - 4.0f),
                         ImVec2(bpos.x + barW + 4.0f, bpos.y + 36.0f),
                         IM_COL32(6, 12, 18, 235), 4.0f);
    }
    if (drawAnimatedTactileToggle(uiRu("Варп", "WARP"), m_toggleWarpStandby, m_togglePosWarp,
                                  io.DeltaTime, menuui::kLed)) {
      m_audio.playBlip();
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s", uiRu("Готовность варп-ядра", "Warp standby"));
    }
    ImGui::SameLine(0.0f, 8.0f);
    if (drawAnimatedTactileToggle(uiRu("Щиты", "SHIELDS"), m_toggleShieldEco, m_togglePosShield,
                                  io.DeltaTime, IM_COL32(70, 180, 215, 255))) {
      m_audio.playBlip();
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s", uiRu("Щиты: эконом / полные", "Shield eco / full"));
    }
    ImGui::SameLine(0.0f, 8.0f);
    if (drawAnimatedTactileToggle(uiRu("Радар", "SCANNER"), m_toggleDeepRadar, m_togglePosScanner,
                                  io.DeltaTime, IM_COL32(110, 215, 235, 255))) {
      m_audio.playBlip();
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s", uiRu("Глубокий радар", "Deep radar"));
    }
    ImGui::SameLine(0.0f, 8.0f);
    if (drawAnimatedTactileToggle("CRT FX", m_menuCrtFx, m_togglePosCrt, io.DeltaTime,
                                  IM_COL32(120, 160, 185, 255))) {
      m_audio.playBlip();
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s", uiRu("Анимации и CRT-эффекты меню", "Menu animation & CRT FX"));
    }

    // Центральный шильдик: только на широких барах, иначе печатается поверх тумблеров.
    if (barW >= 1040.0f) {
      ImGui::SameLine();
      ImGui::SetCursorPosX(barW * 0.5f - 80.0f);
      ImGui::TextColored(menuui::kTextMute, "UNIT BETA-7 // ATLAS-AERO");
    }

    // Светодиоды статуса: честные состояния, на узких барах — только WARP справа.
    const ImVec4 ledOff(0.3f, 0.36f, 0.42f, 1.0f);
    if (barW >= 720.0f) {
      if (barW >= 980.0f) {
        ImGui::SameLine(barW - 195.0f);
      } else {
        ImGui::SameLine(barW - 70.0f);
      }
      ImGui::TextColored(m_toggleWarpStandby ? menuui::kAccent : ledOff, "● WARP");
      if (barW >= 980.0f) {
        ImGui::SameLine();
        ImGui::TextColored(!m_exitSequence ? ImVec4(0.35f, 0.80f, 0.94f, 1.0f) : ledOff, "● PWR");
        ImGui::SameLine();
        ImGui::TextColored(m_audio.isEgorkaVoicePlaying() ? menuui::kAccentDim : ledOff, "● COMM");
      }
    }
  }

  // ==========================================
  // ФИЗИКА ЭКРАНА: ТЕНЬ ФАСКИ, CRT-СТРОКИ, БОЛТЫ И АНИМАЦИИ ПЕРЕХОДОВ
  // ==========================================
  {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 wpos = ImGui::GetWindowPos();
    ImVec2 wsz = ImGui::GetWindowSize();

    // 1. Угловые скобы корпуса вместо белых болтов.
    const float arm = 18.0f;
    const ImU32 br = menuui::alphaOf(menuui::kAccentU32, 70);
    const ImVec2 corners[4] = {
        ImVec2(wpos.x + 8.0f, wpos.y + 8.0f),
        ImVec2(wpos.x + wsz.x - 8.0f, wpos.y + 8.0f),
        ImVec2(wpos.x + 8.0f, wpos.y + wsz.y - 8.0f),
        ImVec2(wpos.x + wsz.x - 8.0f, wpos.y + wsz.y - 8.0f)};
    for (int i = 0; i < 4; ++i) {
      const float sx = (i % 2 == 0) ? 1.0f : -1.0f;
      const float sy = (i < 2) ? 1.0f : -1.0f;
      dl->AddLine(corners[i], ImVec2(corners[i].x + arm * sx, corners[i].y), br, 1.2f);
      dl->AddLine(corners[i], ImVec2(corners[i].x, corners[i].y + arm * sy), br, 1.2f);
    }

    // 2. Оптические эффекты CRT (если включены)
    if (m_menuCrtFx) {
      // Внутренняя тень от белого борта (Inner Drop Shadow)
      const float shadowD = 14.0f;
      // Верхний край
      dl->AddRectFilledMultiColor(wpos, ImVec2(wpos.x + wsz.x, wpos.y + shadowD),
                                  IM_COL32(0, 0, 0, 130), IM_COL32(0, 0, 0, 130),
                                  IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
      // Левый край
      dl->AddRectFilledMultiColor(wpos, ImVec2(wpos.x + shadowD, wpos.y + wsz.y),
                                  IM_COL32(0, 0, 0, 100), IM_COL32(0, 0, 0, 0),
                                  IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 100));
      // Правый край
      dl->AddRectFilledMultiColor(ImVec2(wpos.x + wsz.x - shadowD, wpos.y), ImVec2(wpos.x + wsz.x, wpos.y + wsz.y),
                                  IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 100),
                                  IM_COL32(0, 0, 0, 100), IM_COL32(0, 0, 0, 0));
      // Нижний край
      dl->AddRectFilledMultiColor(ImVec2(wpos.x, wpos.y + wsz.y - shadowD), ImVec2(wpos.x + wsz.x, wpos.y + wsz.y),
                                  IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                                  IM_COL32(0, 0, 0, 90), IM_COL32(0, 0, 0, 90));

      // Диагональный стеклянный блик (Glass Reflection Sheen)
      dl->AddTriangleFilled(wpos, ImVec2(wpos.x + wsz.x * 0.45f, wpos.y), ImVec2(wpos.x, wpos.y + wsz.y * 0.65f),
                            IM_COL32(255, 255, 255, 4));

      // Горизонтальные строки развертки CRT (Scanlines) с шагом 4px
      for (float y = wpos.y; y < wpos.y + wsz.y; y += 4.0f) {
        dl->AddLine(ImVec2(wpos.x, y), ImVec2(wpos.x + wsz.x, y), IM_COL32(0, 0, 0, 8), 1.0f);
      }
    }

    // 3. Анимации переключения экранов, загрузки CRT и отключения питания
    drawCrtPageGlitch(dl, wpos, wsz, m_pageTransitionTimer);
    if (m_menuBooting) {
      drawCrtBootSequence(dl, wpos, wsz, m_menuBootTimer);
    }
    if (m_menuClosing) {
      drawCrtShutdownSequence(dl, wpos, wsz, m_menuCloseTimer);
    }
  }

  ImGui::End();
  ImGui::PopStyleVar(4);
  ImGui::PopStyleColor(14);
  if (fontPushed) ImGui::PopFont();

  if (m_storyOpen && m_menuPage == 5) drawStoryPanel();
  if (m_codexOpen && m_menuPage == 5) drawCodex();
  drawPatchNotesModal();
}

void AppGL::drawVoiceCatalogPage(float areaH) {
  struct VoiceCatalogEntry {
    AudioEngine::EgorkaVoiceCue cue;
    int category; // 0: female crew, 1: story dialogue, 2: telemetry
    const char* speakerRu;
    const char* speakerEn;
    const char* roleRu;
    const char* roleEn;
    ImU32 accentColor;
    const char* filename;
    const char* titleRu;
    const char* titleEn;
    const char* triggerRu;
    const char* triggerEn;
    const char* quoteRu;
    const char* quoteEn;
  };

  static const VoiceCatalogEntry kVoiceEntries[] = {
    // --- Экипаж (Женский состав и бортовой голос ИИ) ---
    {AudioEngine::EgorkaVoiceCue::MiaM16, 0,
     "Миа Сато", "Mia Sato", "ПИЛОТ", "PILOT", IM_COL32(244, 63, 94, 255),
     "mia_m16.wav", "Столпы Творения M16", "M16 Pillars of Creation",
     "Подлёт к туманности Орел M16 (Пилот Миа Сато)", "Approach to Eagle Nebula M16 (Pilot Mia Sato)",
     "«Столпы Творения прямо по курсу... Четыре световых года молекулярного водорода. Здесь рождаются новые звёздные миры.»",
     "\"Pillars of Creation straight ahead... Four light-years of molecular hydrogen. This is where new stellar worlds are born.\""},

    {AudioEngine::EgorkaVoiceCue::MiaM1, 0,
     "Миа Сато", "Mia Sato", "ПИЛОТ", "PILOT", IM_COL32(251, 113, 133, 255),
     "mia_m1.wav", "Пульсар M1 Крабовидный", "M1 Crab Pulsar",
     "Подлёт к пульсару M1 (Пилот Миа Сато)", "Approach to Crab Pulsar M1 (Pilot Mia Sato)",
     "«Ого, слышите пульсар M1? Строчит как бешеный метроном — тридцать ударов в секунду! Врубаю дефлекторы, держитесь за кофе!»",
     "\"Whoa, hear pulsar M1? Ticking like a frantic metronome — thirty beats a second! Deflectors up, hold onto your coffee!\""},

    {AudioEngine::EgorkaVoiceCue::MiaAt2019qiz, 0,
     "Миа Сато", "Mia Sato", "ПИЛОТ", "PILOT", IM_COL32(253, 164, 175, 255),
     "mia_at2019qiz.wav", "Приливной разрыв звезды AT2019qiz", "AT2019qiz Tidal Disruption",
     "Подлёт к ЧД AT2019qiz (Пилот Миа Сато)", "Approach to AT2019qiz TDE (Pilot Mia Sato)",
     "«Вы только гляньте в обзорный блистер... Чёрная дыра буквально рвёт звезду на части! Плазма летит огненным вихрем... Жутко красиво, аж дух захватывает!»",
     "\"Just look out the viewport... The black hole is ripping that star to shreds! Plasma spiraling in a fiery maelstrom... Terrifyingly breathtaking!\""},

    {AudioEngine::EgorkaVoiceCue::MiaTouchdown, 0,
     "Миа Сато", "Mia Sato", "ПИЛОТ", "PILOT", IM_COL32(52, 211, 153, 255),
     "mia_touchdown.wav", "Мягкая посадка на планету", "Soft Planetary Touchdown",
     "Мягкая посадка на грунт (Пилот Миа Сато)", "Gentle Planetary Landing (Pilot Mia Sato)",
     "«Есть мягкое касание! Стойки в замках, сели как по маслу. Ну что, капитан, чай допиваем — и на выход! Планета сама себя не исследует.»",
     "\"Smooth touchdown confirmed! Struts locked, soft as silk. Well, Captain, finish your tea and suit up! This world won't explore itself.\""},

    {AudioEngine::EgorkaVoiceCue::ElenaSgra, 0,
     "Елена Ростова", "Elena Rostova", "АСТРОФИЗИК", "ASTROPHYSICIST", IM_COL32(168, 85, 247, 255),
     "elena_sgra.wav", "Стрелец A* и эргосфера", "Sagittarius A* & Ergosphere",
     "Вход в эргосферу Sgr A* (Астрофизик Елена Ростова)", "Entering Sgr A* Ergosphere (Astrophysicist Elena)",
     "«Внимание мостику. Мы вошли в эргосферу сверхмассивной чёрной дыры Стрелец A*. Увлечение инерциальных систем отсчёта предельное. Наблюдаю гравитационное красное смещение...»",
     "\"Bridge attention. We have entered the ergosphere of Sagittarius A*. Frame-dragging is extreme. Recording gravitational redshift...\""},

    {AudioEngine::EgorkaVoiceCue::ElenaM87, 0,
     "Елена Ростова", "Elena Rostova", "АСТРОФИЗИК", "ASTROPHYSICIST", IM_COL32(192, 132, 252, 255),
     "elena_m87.wav", "Релятивистский джет M87*", "M87* Relativistic Jet",
     "Наблюдение джета галактики M87 (Астрофизик Елена Ростова)", "Observation of M87 Jet (Astrophysicist Elena)",
     "«Фиксирую релятивистский джет галактики M87. Пять тысяч световых лет чистой синхротронной плазмы. Поляризация излучения подтверждает спиральные магнитные поля.»",
     "\"Detecting relativistic jet from galaxy M87. Five thousand light-years of pure synchrotron plasma. Radiation polarization confirms helical magnetic fields.\""},

    {AudioEngine::EgorkaVoiceCue::AuroraSysOnline, 0,
     "ИИ Аврора", "AI Aurora", "СУДОВОЙ ИИ", "SHIP AI", IM_COL32(56, 189, 248, 255),
     "aurora_sys_online.wav", "Женский бортовой голос Аврора", "Female Avionics Voice Aurora",
     "Инициализация бортовых систем (ИИ Аврора)", "Avionics System Initialization (AI Aurora)",
     "«Бортовые системы судна активированы. Добро пожаловать на мостик, капитан. Все узлы функционируют штатно.»",
     "\"Shipboard avionics online. Welcome to the bridge, Captain. All systems functioning normally.\""},

    // --- Сюжетные радиодиалоги Егорки ---
    {AudioEngine::EgorkaVoiceCue::DialOj287, 1,
     "Егорка-6", "Egorka-6", "БОРТИНЖЕНЕР", "FLIGHT ENGINEER", IM_COL32(245, 158, 11, 255),
     "dial_oj287.wav", "OJ 287 (Сверхмассивная пара ЧД)", "OJ 287 Binary Black Hole",
     "Подлёт к сверхмассивной ЧД OJ 287 (Диалог)", "Approach to supermassive binary OJ 287",
     "«Капитан, глянь на гравитационный интерферометр! OJ 287... Двойная чёрная дыра, восемнадцать миллиардов масс Солнца! Меньшая дыра пробивает аккреционный диск каждые двенадцать лет...»",
     "\"Captain, look at the interferometer! OJ 287... Binary black hole, eighteen billion solar masses! The smaller hole punches through the disk every twelve years...\""},

    {AudioEngine::EgorkaVoiceCue::DialHyperdisk, 1,
     "Егорка-6", "Egorka-6", "БОРТИНЖЕНЕР", "FLIGHT ENGINEER", IM_COL32(234, 179, 8, 255),
     "dial_hyperdisk.wav", "Гипердиск аккреции", "Accretion Hyperdisk",
     "Наблюдение аккреционного диска чёрной дыры (Диалог)", "Observation of relativistic accretion disk",
     "«Ого, посмотри на этот аккреционный диск... Температура на внутреннем радиусе — миллионы кельвинов, детекторы рентгена зашкаливают! Если подойдём ближе — нас расплющит гравитацией.»",
     "\"Whoa, look at that accretion disk... Millions of Kelvin at the inner edge, X-ray sensors maxed out! Any closer and tidal forces will flatten us.\""},

    {AudioEngine::EgorkaVoiceCue::DialGw170817, 1,
     "Егорка-6", "Egorka-6", "БОРТИНЖЕНЕР", "FLIGHT ENGINEER", IM_COL32(217, 119, 6, 255),
     "dial_gw170817.wav", "Килонова GW170817 (Слияние)", "Kilonova GW170817 Merger",
     "Детектирование килоновой GW170817 (Диалог)", "Kilonova GW170817 Detection",
     "«Детекторы гравитационных волн сработали! GW170817... Слияние двух нейтронных звёзд. В этой вспышке рождается больше золота и платины, чем во всей нашей галактике!»",
     "\"GW detectors firing! GW170817... Binary neutron star merger. That flare synthesizes more gold and platinum than our entire galaxy!\""},

    {AudioEngine::EgorkaVoiceCue::DialSn1987a, 1,
     "Егорка-6", "Egorka-6", "БОРТИНЖЕНЕР", "FLIGHT ENGINEER", IM_COL32(249, 115, 22, 255),
     "dial_sn1987a.wav", "Сверхновая SN 1987A", "Supernova SN 1987A",
     "Подлёт к сверхновой 1987A в БМО (Диалог)", "Approach to Supernova 1987A in LMC",
     "«Сверхновая 1987A в Большом Магеллановом Облаке... Эти три люминесцентных кольца светятся как жемчужное ожерелье в пустоте. До чего же красиво погибает звезда...»",
     "\"Supernova 1987A in the Large Magellanic Cloud... Those three glowing rings look like a pearl necklace in the void. A dying star is truly magnificent...\""},

    {AudioEngine::EgorkaVoiceCue::DialHardLanding, 1,
     "Егорка-6", "Egorka-6", "БОРТИНЖЕНЕР", "FLIGHT ENGINEER", IM_COL32(239, 68, 68, 255),
     "dial_hard_landing.wav", "Жёсткая посадка на грунт", "Hard Surface Touchdown",
     "Посадка с высокой вертикальной скоростью (Диалог)", "High vertical speed touchdown",
     "«Ух... Касание жестковато вышло! Амортизаторы скрипят, но корпус цел, герметичность в норме. Ну и денёк... Зато сели!»",
     "\"Oof... That was a bumpy landing! Dampers groaned, but the hull is intact and pressure holds. What a day... But we made it!\""},

    {AudioEngine::EgorkaVoiceCue::DialDrillEureka, 1,
     "Егорка-6", "Egorka-6", "БОРТИНЖЕНЕР", "FLIGHT ENGINEER", IM_COL32(16, 185, 129, 255),
     "dial_drill_eureka.wav", "Эврика бурения керна", "Drill Core Eureka",
     "Успешный отбор глубокого керна буром (Диалог)", "Successful extraction of geological core",
     "«Есть контакт бура! Керн поднят... Капитан, ты не поверишь — в образце кристаллический гексагональный кремний и следы эндогенной воды! Это открытие года!»",
     "\"Drill contact solid! Core sample secured... Captain, you won't believe this: crystalline hexagonal silicon and endogenous water traces! Discovery of the year!\""},

    // --- Авионика и телеметрия Егорки-6 ---
    {AudioEngine::EgorkaVoiceCue::SysOnline, 2,
     "Егорка-6", "Egorka-6", "БОРТОВОЙ ИИ", "SHIP AI", IM_COL32(0, 229, 255, 255),
     "sys_online.wav", "Системы корабля в норме", "Ship Systems Online",
     "Старт полета / загрузка корабля", "Flight start / ship boot",
     "«Приветствую на мостике, капитан! Системы корабля в полном порядке, я готов к полёту. Куда держим курс?»",
     "\"Welcome aboard, Captain! Ship systems operational, ready for departure. What are our coordinates?\""},

    {AudioEngine::EgorkaVoiceCue::WarpOn, 2,
     "Егорка-6", "Egorka-6", "БОРТОВОЙ ИИ", "SHIP AI", IM_COL32(179, 136, 255, 255),
     "warp_on.wav", "Варп-привод запущен", "Warp Engaged",
     "Включение варп-двигателя (W / кнопка)", "Warp drive engagement",
     "«Варп-привод запущен! Пространство поплыло, держись крепче, капитан — погнали!»",
     "\"Warp drive engaged! Spacetime warping, hang on tight, Captain — here we go!\""},

    {AudioEngine::EgorkaVoiceCue::WarpOff, 2,
     "Егорка-6", "Egorka-6", "БОРТОВОЙ ИИ", "SHIP AI", IM_COL32(124, 77, 255, 255),
     "warp_off.wav", "Выход из варпа", "Warp Disengaged",
     "Выход из варпа на субсвет", "Warp exit to sub-light",
     "«Выходим из варпа! Гравитационная волна рассеяна, мы на досветовой скорости.»",
     "\"Exiting warp! Gravitational wave dispersed, sub-light velocity restored.\""},

    {AudioEngine::EgorkaVoiceCue::GearDown, 2,
     "Егорка-6", "Egorka-6", "БОРТОВОЙ ИИ", "SHIP AI", IM_COL32(100, 255, 218, 255),
     "gear_down.wav", "Шасси выпущены", "Landing Gear Down",
     "Выпуск посадочных опор (G)", "Landing gear deployment",
     "«Посадочные опоры выпущены и зафиксированы. Готов к посадке на грунт.»",
     "\"Landing struts deployed and locked. Ready for surface touchdown.\""},

    {AudioEngine::EgorkaVoiceCue::GearUp, 2,
     "Егорка-6", "Egorka-6", "БОРТОВОЙ ИИ", "SHIP AI", IM_COL32(30, 215, 96, 255),
     "gear_up.wav", "Шасси убраны", "Landing Gear Up",
     "Уборка посадочных опор (G)", "Landing gear retraction",
     "«Посадочные опоры убраны. Корабль в полётной конфигурации.»",
     "\"Landing struts retracted. Vessel in flight configuration.\""},

    {AudioEngine::EgorkaVoiceCue::DockOk, 2,
     "Егорка-6", "Egorka-6", "БОРТОВОЙ ИИ", "SHIP AI", IM_COL32(0, 230, 118, 255),
     "dock_ok.wav", "Стыковка завершена", "Docking Complete",
     "Успешная стыковка со станцией (E)", "Successful station docking",
     "«Стыковочный шлюз захвачен, давление выровнено. Стыковка завершена успешно.»",
     "\"Docking clamp secured, pressure equalized. Docking sequence complete.\""},

    {AudioEngine::EgorkaVoiceCue::UndockOk, 2,
     "Егорка-6", "Egorka-6", "БОРТОВОЙ ИИ", "SHIP AI", IM_COL32(64, 196, 255, 255),
     "undock_ok.wav", "Отстыковка завершена", "Undocking Complete",
     "Расстыковка со станцией", "Station undocking",
     "«Шлюз расстыкован, отходим от станции на маневровых двигателях.»",
     "\"Airway uncoupled, backing away from station on thrusters.\""},

    {AudioEngine::EgorkaVoiceCue::FuelLow, 2,
     "Егорка-6", "Egorka-6", "БОРТОВОЙ ИИ", "SHIP AI", IM_COL32(255, 171, 0, 255),
     "fuel_low.wav", "Критический уровень топлива", "Low Fuel Alert",
     "Топливо < 15%", "Fuel reserves < 15%",
     "«Внимание, уровень топлива критический! Требуется дозаправка или орбитальная станция.»",
     "\"Warning, fuel reserves critical! Refueling or docking station required.\""},

    {AudioEngine::EgorkaVoiceCue::ShieldLow, 2,
     "Егорка-6", "Egorka-6", "БОРТОВОЙ ИИ", "SHIP AI", IM_COL32(255, 82, 82, 255),
     "shield_low.wav", "Пробитие щитов", "Shield Depleted",
     "Щиты = 0%", "Deflector shields breached",
     "«Тревога, щиты перегружены! Защитное поле отключено, корпус уязвим!»",
     "\"Alert, deflector overloaded! Shield collapsed, hull exposed!\""},

    {AudioEngine::EgorkaVoiceCue::TerrainWarn, 2,
     "Егорка-6", "Egorka-6", "БОРТОВОЙ ИИ", "SHIP AI", IM_COL32(255, 23, 68, 255),
     "terrain_warn.wav", "Опасность рельефа (Terrain)", "Terrain Proximity Hazard",
     "Высота < 300м при опасном спуске", "Low altitude terrain hazard",
     "«Опасное сближение с поверхностью! Выравнивай корабль, капитан, разобьёмся!»",
     "\"Terrain proximity warning! Pull up, Captain, impact imminent!\""},

    {AudioEngine::EgorkaVoiceCue::OrbitOk, 2,
     "Егорка-6", "Egorka-6", "БОРТОВОЙ ИИ", "SHIP AI", IM_COL32(24, 255, 255, 255),
     "orbit_ok.wav", "Орбита стабилизирована", "Orbit Stabilized",
     "Выход на стабильную кеплерову орбиту", "Stable orbital trajectory achieved",
     "«Орбита стабилизирована. Корабль на круговой траектории, гравитационный захват в норме.»",
     "\"Orbit stabilized. Vessel on circular path, gravitational capture normal.\""}
  };
  const size_t kNumVoiceEntries = sizeof(kVoiceEntries) / sizeof(kVoiceEntries[0]);

  if (ImGui::BeginChild("##pageVoiceCatalog", ImVec2(-1.0f, areaH), true)) {
    pageHeading(m_headingFont, "04", uiRu("КАТАЛОГ ГОЛОСОВ", "VOICE CATALOG"),
                uiRu("Миа Сато, Елена Ростова, Егорка-6 и ИИ Аврора",
                     "Mia Sato, Elena Rostova, Egorka-6 and AI Aurora"));

    // Панель быстрого управления звуком и статусом
    {
      float voiceVol = m_audio.egorkaVoiceVolume() * 100.0f;
      ImGui::SetNextItemWidth(160.0f);
      if (ImGui::SliderFloat(uiRu("Громкость##VoiceVol", "Voice Vol##VoiceVol"), &voiceVol, 0.0f, 100.0f, "%.0f%%")) {
        m_audio.setEgorkaVoiceVolume(voiceVol / 100.0f);
      }
      ImGui::SameLine(0.0f, 16.0f);
      bool voiceEnabled = m_audio.isEgorkaVoiceEnabled();
      if (ImGui::Checkbox(uiRu("Озвучка вкл##VoiceEnabled", "Voice Enabled##VoiceEnabled"), &voiceEnabled)) {
        m_audio.setEgorkaVoiceEnabled(voiceEnabled);
      }
      ImGui::SameLine(0.0f, 16.0f);
      if (ImGui::Button(uiRu("СТОП РЕПЛИКУ", "STOP PLAYBACK"), ImVec2(140.0f, 22.0f))) {
        m_audio.stopCurrentVoiceCue();
        m_audio.playBlip();
      }
      ImGui::SameLine(0.0f, 16.0f);
      const int activeCue = m_audio.currentEgorkaVoiceCue();
      const bool isPlaying = m_audio.isEgorkaVoicePlaying();
      if (isPlaying && activeCue >= 0) {
        ImGui::TextColored(menuui::kAccent, "[ %s: CUE #%d ]",
                           uiRu("ВОСПРОИЗВЕДЕНИЕ", "PLAYING"), activeCue);
      } else {
        ImGui::TextColored(menuui::kTextMute, "[ %s ]",
                           uiRu("ОЖИДАНИЕ ВЫБОРА", "IDLE"));
      }
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Категории каталога: сегментные вкладки по ширине текста (как в шапке меню).
    const char* voiceTabLabels[4] = {
        uiRu("Экипаж: Миа и Елена (7)", "Crew: Mia & Elena (7)"),
        uiRu("Сюжетные диалоги Егорки (6)", "Egorka Story Dialogues (6)"),
        uiRu("Авионика и телеметрия Егорки (11)", "Egorka Avionics & Telemetry (11)"),
        uiRu("Все реплики (24)", "All Voice Lines (24)")};
    const float voiceRowX = ImGui::GetCursorScreenPos().x;
    const float voiceRowRight = voiceRowX + ImGui::GetContentRegionAvail().x;
    float voiceNextX = voiceRowX;
    bool voiceFirstInRow = true;
    for (int tab = 0; tab < 4; ++tab) {
      const ImVec2 ts = ImGui::CalcTextSize(voiceTabLabels[tab]);
      const float w = ts.x + 18.0f;
      if (!voiceFirstInRow && voiceNextX + w > voiceRowRight) {
        voiceFirstInRow = true;  // естественный перенос на следующую строку
      } else if (!voiceFirstInRow) {
        ImGui::SameLine(0.0f, 4.0f);
      }
      ImGui::PushID(tab);
      const ImVec2 p = ImGui::GetCursorScreenPos();
      const bool pressed = ImGui::InvisibleButton(voiceTabLabels[tab], ImVec2(w, 28.0f));
      const bool hovered = ImGui::IsItemHovered();
      const bool focused = ImGui::IsItemFocused();
      const bool active = (m_voiceCatalogTab == tab);
      ImDrawList* vdl = ImGui::GetWindowDrawList();
      if (active || hovered || focused) {
        vdl->AddRectFilled(p, ImVec2(p.x + w, p.y + 28.0f), menuui::kRowHoverBg, 4.0f);
      }
      const ImU32 col = active ? menuui::kAccentText
                               : ((hovered || focused) ? ImGui::GetColorU32(menuui::kText)
                                                       : ImGui::GetColorU32(menuui::kTextDim));
      vdl->AddText(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + (28.0f - ts.y) * 0.5f), col,
                   voiceTabLabels[tab]);
      if (active) {
        vdl->AddRectFilled(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + 26.0f),
                           ImVec2(p.x + (w + ts.x) * 0.5f, p.y + 28.0f),
                           menuui::kAccentU32, 1.0f);
      } else if (hovered || focused) {
        vdl->AddRectFilled(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + 27.0f),
                           ImVec2(p.x + (w + ts.x) * 0.5f, p.y + 28.0f),
                           menuui::alphaOf(menuui::kAccentU32, focused ? 160 : 90), 1.0f);
      }
      ImGui::PopID();
      voiceNextX = p.x + w + 4.0f;
      voiceFirstInRow = false;
      if (pressed && m_voiceCatalogTab != tab) {
        m_voiceCatalogTab = tab;
        m_audio.playBlip();
      }
    }

    // Фильтр работает на всех вкладках, а не только на сводной.
    ImGui::Spacing();
    ImGui::SetNextItemWidth(300.0f);
    ImGui::InputTextWithHint("##VoiceSearchFilter",
                             uiRu("Поиск по тексту, файлу или роли...", "Search text, file or role..."),
                             m_voiceSearchFilter, sizeof(m_voiceSearchFilter));
    if (m_voiceSearchFilter[0] != '\0') {
      ImGui::SameLine();
      if (ImGui::Button(uiRu("Очистить", "Clear"))) {
        m_voiceSearchFilter[0] = '\0';
      }
    }

    ImGui::Spacing();

    // Область карточек с прокруткой
    const float scrollH = areaH - 142.0f;
    if (ImGui::BeginChild("##VoiceCardsScroll", ImVec2(-1.0f, scrollH), false)) {
      const float availW = ImGui::GetContentRegionAvail().x;
      const int numCols = (availW >= 680.0f) ? 2 : 1;
      const float colW = (numCols == 2) ? ((availW - 10.0f) * 0.5f) : availW;
      const float cardH = 210.0f;  // запас под двухстрочный триггер + цитату 72px + кнопку

      auto matchesFilter = [&](const VoiceCatalogEntry& e) {
        if (m_voiceSearchFilter[0] == '\0') return true;
        const std::string needle = detail::casefoldUtf8(m_voiceSearchFilter);

        auto matchStr = [&](const char* s) {
          if (!s) return false;
          return detail::casefoldUtf8(s).find(needle) != std::string::npos;
        };
        return matchStr(e.titleRu) || matchStr(e.titleEn) ||
               matchStr(e.speakerRu) || matchStr(e.speakerEn) ||
               matchStr(e.roleRu) || matchStr(e.roleEn) ||
               matchStr(e.filename) || matchStr(e.quoteRu) || matchStr(e.quoteEn);
      };

      int renderedIdx = 0;
      for (size_t i = 0; i < kNumVoiceEntries; ++i) {
        const auto& e = kVoiceEntries[i];
        if (m_voiceCatalogTab != 3 && e.category != m_voiceCatalogTab) {
          continue;
        }
        if (!matchesFilter(e)) {
          continue;
        }

        if (numCols == 2 && (renderedIdx % 2 != 0)) {
          ImGui::SameLine(0.0f, 10.0f);
        }

        ImGui::PushID(static_cast<int>(i));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.04f, 0.07f, 0.11f, 0.85f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.20f, 0.28f, 0.38f, 0.70f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 8.0f));

        char cardChildId[32];
        snprintf(cardChildId, sizeof(cardChildId), "##vcard_%d", static_cast<int>(i));
        if (ImGui::BeginChild(cardChildId, ImVec2(colW, cardH), true,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
          ImDrawList* cdl = ImGui::GetWindowDrawList();
          const ImVec2 cp = ImGui::GetCursorScreenPos();

          // Левая акцентная полоса цвета персонажа
          cdl->AddRectFilled(ImVec2(cp.x - 10.0f, cp.y - 8.0f),
                             ImVec2(cp.x - 6.0f, cp.y - 8.0f + cardH),
                             e.accentColor, 2.0f);

          // Строка 1: Бейдж роли + Персонаж и Название
          ImGui::TextColored(ImVec4(
              ((e.accentColor >> 0) & 0xFF) / 255.0f,
              ((e.accentColor >> 8) & 0xFF) / 255.0f,
              ((e.accentColor >> 16) & 0xFF) / 255.0f, 1.0f),
              "[%s]", uiRu(e.roleRu, e.roleEn));
          ImGui::SameLine();
          ImGui::TextColored(ImVec4(0.92f, 0.95f, 0.98f, 1.0f), "%s · %s",
                             uiRu(e.speakerRu, e.speakerEn), uiRu(e.titleRu, e.titleEn));

          // Имя файла — отдельной строкой справа: на одной строке с названием
          // оно перекрывалось при длинных заголовках реплик.
          const float fnTextW = ImGui::CalcTextSize(e.filename).x;
          ImGui::SetCursorPosX(std::max(colW - fnTextW - 24.0f, 10.0f));
          ImGui::TextColored(menuui::kTextMute, "%s", e.filename);

          // Строка 2: Триггерная ситуация (wrap: длинные описания не должны
          // уезжать за правый край карточки)
          ImGui::PushTextWrapPos(colW - 22.0f);
          ImGui::TextColored(menuui::kTextDim, "%s",
                             uiRu(e.triggerRu, e.triggerEn));
          ImGui::PopTextWrapPos();

          ImGui::Spacing();

          // Окно расшифровки цитаты
          ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.02f, 0.04f, 0.06f, 0.60f));
          ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 6.0f));
          char quoteId[32];
          snprintf(quoteId, sizeof(quoteId), "##quote_%d", static_cast<int>(i));
          if (ImGui::BeginChild(quoteId, ImVec2(colW - 14.0f, 72.0f), false,
                                ImGuiWindowFlags_NoScrollbar)) {
            ImGui::PushTextWrapPos(colW - 22.0f);
            ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 0.95f), "%s",
                               uiRu(e.quoteRu, e.quoteEn));
            ImGui::PopTextWrapPos();
          }
          ImGui::EndChild();
          ImGui::PopStyleVar();
          ImGui::PopStyleColor();

          ImGui::Spacing();

          // Кнопка воспроизведения с динамическим отслеживанием
          const bool isThisPlaying = (m_audio.currentEgorkaVoiceCue() == static_cast<int>(e.cue) &&
                                      m_audio.isEgorkaVoicePlaying());
          if (isThisPlaying) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.42f, 0.52f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.15f, 0.52f, 0.64f, 1.0f));
            if (ImGui::Button(uiRu("ИГРАЕТ... (НАЖМИТЕ ДЛЯ СТОПА)##PBtn",
                                   "PLAYING... (CLICK TO STOP)##PBtn"), ImVec2(colW - 14.0f, 32.0f))) {
              m_audio.stopCurrentVoiceCue();
            }
            ImGui::PopStyleColor(2);
          } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.07f, 0.14f, 0.22f, 0.85f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.13f, 0.34f, 0.46f, 0.98f));
            if (ImGui::Button(uiRu("ПРОСЛУШАТЬ РЕПЛИКУ##PBtn",
                                   "PLAY VOICE CUE##PBtn"), ImVec2(colW - 14.0f, 32.0f))) {
              if (!m_audio.isInitialized()) {
                m_audio.ensureInitialized();
                m_audio.setVolume(static_cast<float>(m_audioVolume) / 100.0f);
                m_audioWasInit = true;
              }
              m_audio.playEgorkaVoice(e.cue, 0.0f, true);
            }
            ImGui::PopStyleColor(2);
          }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
        ImGui::PopID();

        ++renderedIdx;
      }
    }
    ImGui::EndChild();

    // Нижняя кнопка возврата
  }
  ImGui::EndChild();
}

namespace {
struct WorkshopAssetEntry {
  const char* id;
  const char* nameRu;
  const char* nameEn;
  int category; // 0: Fleet, 1: Colony, 2: Stations, 3: Celestial
  const char* objPath;
  const char* texBase;
  const char* sharedBase;
  float defaultDist;
  const char* descRu;
  const char* descEn;
};

static const WorkshopAssetEntry kWorkshopCatalog[] = {
  // === 0: Флот и корабли (Fleet) ===
  {"dart", "Разведчик «Дротик»", "Dart Interceptor", 0,
   "res/models/dart.obj", "res/models/dart", nullptr, 4.5f,
   "Сверхзвуковой суборбитальный перехватчик с дельта-крылом. Оснащен высокореактивными соплами ориентации и усиленным носовым обтекателем.",
   "Supersonic suborbital interceptor with delta wings, high-thrust reaction thrusters and reinforced nose radome."},

  {"shuttle", "Исследовательский челнок", "Exploration Shuttle", 0,
   "res/models/shuttle.obj", "res/models/shuttle", nullptr, 4.8f,
   "Многоцелевой десантный транспорт с несущим композитным корпусом и панорамным блистером кабины. Предназначен для челночных рейсов на поверхность.",
   "Multipurpose dropship explorer with lifting body composite hull and panoramic cockpit blister for surface atmospheric sorties."},

  {"ring_ship", "Кольцевой варп-крейсер", "Tri-Ring Warp Cruiser", 0,
   "res/models/ring_ship.obj", "res/models/ring_ship", nullptr, 5.5f,
   "Тяжелый дальний эксплорер с тройной системой колец Алькубьерре. Кольцевые тороиды генерируют деформацию метрики пространства-времени.",
   "Heavy deep-space explorer equipped with a triple Alcubierre warp ring system generating spacetime metric deformation."},

  {"mining_dreadnought", "Добывающий дредноут", "Mining Dreadnought", 0,
   "res/models/mining_dreadnought.obj", "res/models/mining_dreadnought", nullptr, 5.5f,
   "Индустриальный колониальный транспорт высокой грузоподъемности. Усиленный нос с магнитными захватами и тяжелыми буровыми лазерами.",
   "Heavy-lift industrial colonial transport with magnetic grappling anchors and heavy plasma mining arrays."},

  {"voyager", "Звёздный странник «Вояджер»", "Star Voyager", 0,
   "res/models/voyager.obj", "res/models/voyager", nullptr, 6.5f,
   "Флагманский исследовательский звездолёт первой межзвёздной экспедиции к чёрной дыре Керра. Автономный научный комплекс глубокого космоса с центробежным кольцом обитания.",
   "Flagship exploration starship of the first interstellar mission to the Kerr black hole. Autonomous deep-space scientific complex with centrifugal habitat ring."},

  {"dragon", "Пилотируемый корабль «Дракон»", "Dragon Capsule", 0,
   "res/models/dragon.obj", "res/models/dragon", nullptr, 4.5f,
   "Экипажная капсула с аэродинамическим термозащитным экраном PICA-X и встроенными маневровыми двигателями SuperDraco.",
   "Crew capsule featuring PICA-X aerodynamic heat shield and integrated SuperDraco abort thruster pods."},

  {"soyuz", "Орбитальный корабль «Союз»", "Soyuz Spacecraft", 0,
   "res/models/soyuz.obj", "res/models/soyuz", nullptr, 4.5f,
   "Легендарный модульный космический корабль: бытовой отсек, спускаемый аппарат и приборно-агрегатный модуль с солнечными батареями.",
   "Legendary modular spacecraft: orbital module, descent capsule, and instrumentation propulsion module with solar arrays."},

  {"sail", "Фотонный парусник", "Solar Sail Probe", 0,
   "res/models/sail.obj", "res/models/sail", nullptr, 4.5f,
   "Беспилотный нанозонд Starshot с шестигранной карбоновой рамой, мембраной из золотого каптона, растяжками и параболическим приёмником пучка лазера (Forma CAD + Cycles 2K PBR).",
   "Uncrewed Starshot photon probe with perforated carbon hex-truss, iridescent Kapton membrane, hexapod tension stays, and flared laser receiver dish (Forma CAD + Cycles 2K PBR)."},

  {"lander", "Посадочный модуль «Альтаир»", "Planetary Lander", 0,
   "res/models/lander.obj", "res/models/lander", nullptr, 4.5f,
   "Автономный модуль высадки на безатмосферные тела с четырьмя телескопическими опорами и посадочной ступенью мягкого касания.",
   "Autonomous airless body lander with four telescopic shock-absorbing struts and soft-touchdown descent stage."},

  {"rover", "Геологический марсоход", "Survey Rover", 0,
   "res/models/rover.obj", "res/models/rover", nullptr, 4.2f,
   "Шестиколесный планетарный вездеход с подвеской rocker-bogie, мачтой панорамных спектрометров и роботизированным манипулятором-буром.",
   "Six-wheeled planetary rover with rocker-bogie suspension, panoramic spectrometry mast, and robotic drill arm."},

  {"probe", "Глубококосмический зонд", "Deep Space Probe", 0,
   "res/models/probe.obj", "res/models/probe", nullptr, 3.8f,
   "Автоматическая межпланетная станция с параболической антенной дальней связи, радиоизотопным РИТЭГ и штангой магнитометра.",
   "Deep space robotic probe with high-gain parabolic dish antenna, radioisotope RTG, and magnetometer boom."},

  {"recon_drone", "Разведывательный БПЛА-дрон", "Autonomous Recon Drone", 0,
   "res/models/recon_drone.obj", "res/models/recon_drone", nullptr, 4.0f,
   "Автономный атмосферно-космический дрон с четырьмя импеллерами вертикального взлёта, гиростабилизированным лидаром и SAR-радаром картографирования.",
   "Autonomous planetary reconnaissance VTOL drone with four ducted EDF thrusters, 3-axis LIDAR turret, and phased-array terrain radar."},

  {"warp_ship", "Варп-звездолёт Алькубьерре", "Alcubierre Warp Cruiser", 0,
   "res/models/warp_ship.obj", "res/models/warp_ship", nullptr, 6.0f,
   "Полномасштабный звездолет со сдвоенными гондолами искривления пространства и центральным мостиком.",
   "Full-scale warp starship with twin Alcubierre nacelles, Bussard collectors and deflector array."},

  {"warp_ship_separated", "Варп-корабль (разделяемый)", "Separated Warp Ship", 0,
   "res/models/warp_ship_separated.obj", nullptr, "res/models/warp_ship", 6.0f,
   "Конфигурация с разделенной командной секцией для суборбитальных посадок при сохранении орбитального варп-кольца.",
   "Separated command module configuration allowing atmospheric landing while maintaining orbital warp ring readiness."},

  {"bridge_interior", "3D-Мостик Корабля", "Ship Bridge Interior", 0,
   "res/models/bridge_interior.obj", "res/models/bridge_interior", nullptr, 4.5f,
   "Детализированный командный мостик корабля: кресло капитана, терминалы штурмана и инженера, тактический голографический стол и панорамный бронефонарь.",
   "Fully rendered 3D ship bridge interior featuring captain dais, operator stations, tactical holo-table, and reinforced observation canopy."},

  {"ark_ship", "Межзвёздный Ковчег", "Interstellar Ark Starship", 0,
   "res/models/ark_ship.obj", "res/models/ark_ship", nullptr, 6.5f,
   "Тяжелый межзвёздный корабль поколений с двумя вращающимися центрифугами гравитации, параболической антенной дальней связи, модулями криосна и термоядерной двигательной установкой.",
   "Heavy deep-space generation ark ship featuring dual rotating centrifugal gravity rings, high-gain parabolic comms dish, cryostasis habitat modules, and fusion reaction drive."},

  // === 1: Колониальная инфраструктура (Colony 28 assets) ===
  {"colony_park", "Центральный биопарк", "Central Bio-Park", 1,
   "res/models/colony_park.obj", "res/models/colony_park", nullptr, 5.0f,
   "Купольный природный оазис с терраформированной флорой Земли, замкнутым циклом кислорода и рекреационной зоной для колонистов.",
   "Domed nature biosphere park with terraformed Earth flora, closed-loop oxygen cycle and wellness commons for settlers."},

  {"colony_market", "Торговый центр колонии", "Colony Market & Agora", 1,
   "res/models/colony_market.obj", "res/models/colony_market", nullptr, 5.0f,
   "Общественный торговый хаб и агора поселения. Зона распределения ресурсов, обмена синтезированными продуктами и культурной жизни.",
   "Civic commercial hub and settlement agora for resource distribution, synthesized trade goods, and civic life."},

  {"colony_water", "Водоочистной комплекс", "Water Purification Plant", 1,
   "res/models/colony_water.obj", "res/models/colony_water", nullptr, 5.0f,
   "Гидротехнический комплекс замкнутого цикла: опреснение подповерхностного льда, многоступенчатая фильтрация и рециркуляция.",
   "Closed-loop water refinery: subsurface glacier melting, multi-stage catalytic filtration and high-pressure recirculation."},

  {"colony_greenhouse", "Гидропонная оранжерея", "Hydroponic Greenhouse", 1,
   "res/models/colony_greenhouse.obj", "res/models/colony_greenhouse", nullptr, 5.0f,
   "Вертикальная гидропонная и аэропонная фабрика синтеза биомассы с настраиваемым спектром ультрафиолетового освещения.",
   "Vertical aeroponic biomass cultivation facility with spectrum-tuned LED growth arrays and autonomous nutrition dosing."},

  {"colony_hospital", "Главный госпиталь", "Regional Hospital", 1,
   "res/models/colony_hospital.obj", "res/models/colony_hospital", nullptr, 5.0f,
   "Многопрофильный медицинский стационар с хирургическими роботами, биокапсулами регенерации и карантинным боксом.",
   "Full-spectrum medical trauma center with robotic surgical pods, tissue regeneration baths, and biocontainment wards."},

  {"colony_clinic", "Медицинская клиника", "Medical Clinic", 1,
   "res/models/colony_clinic.obj", "res/models/colony_clinic", nullptr, 4.5f,
   "Районная поликлиника первичной медико-санитарной помощи, радиационного мониторинга и скрининга адаптации колонистов.",
   "Neighborhood medical clinic for outpatient care, radiation dosimeter monitoring, and gravity adaptation checks."},

  {"colony_school", "Академия и школа", "Science Academy & School", 1,
   "res/models/colony_school.obj", "res/models/colony_school", nullptr, 5.0f,
   "Образовательный центр и научно-техническая академия для подготовки нового поколения инженеров и исследователей.",
   "Educational STEM academy and immersive simulator school for training the next generation of engineers and explorers."},

  {"colony_fire", "Служба спасения и пожарные", "Emergency & Fire Station", 1,
   "res/models/colony_fire.obj", "res/models/colony_fire", nullptr, 4.5f,
   "Оперативная станция аварийно-спасательных служб: техника разгерметизации, вакуумные пенные тушители и антидетонационные боксы.",
   "Emergency response depot with vacuum-proof suppression foamers, breach rescue skiffs, and hazard containment suits."},

  {"colony_dome", "Жилой геокупол", "Biosphere Habitat Dome", 1,
   "res/models/colony_dome.obj", "res/models/colony_dome", nullptr, 5.0f,
   "Геодезический купол из прозрачного бронированного поликарбоната с искусственной атмосферой 1 атм и радиационной защитой.",
   "Geodesic poly-shield habitat dome providing 1 atm conditioned air and multilayer radiation attenuation."},

  {"colony_factory", "Промышленный завод", "Fabrication Plant", 1,
   "res/models/colony_factory.obj", "res/models/colony_factory", nullptr, 5.0f,
   "Автоматизированный комплекс 3D-печати конструкционных сплавов, композитов и сборки тяжелой техники колонии.",
   "Heavy robotic metallurgy foundry and additive composite fabrication facility for colony expansion components."},

  {"colony_datacenter", "Квантовый дата-центр", "Quantum Data Center", 1,
   "res/models/colony_datacenter.obj", "res/models/colony_datacenter", nullptr, 5.0f,
   "Криогенно охлаждаемый суперкомпьютер с оптическими матрицами и квантовым архивом знаний Zettelkasten.",
   "Cryogenically cooled quantum supercomputing array hosting colony telemetric nodes and Zettelkasten second brain archives."},

  {"colony_nuclear", "Ядерный реактор колонии", "Nuclear Reactor Facility", 1,
   "res/models/colony_nuclear.obj", "res/models/colony_nuclear", nullptr, 5.0f,
   "Компактный ториевый жидкосолевой реактор с тройным контуром безопасности и магнитогидродинамическим преобразователем энергии.",
   "Compact molten-salt thorium fission power core delivering gigawatt baseload energy with triple passive cooling containment."},

  {"colony_thermal", "Геотермальная станция", "Geothermal Station", 1,
   "res/models/colony_thermal.obj", "res/models/colony_thermal", nullptr, 5.0f,
   "Скважинный энергокомплекс, утилизирующий эндогенное тепло планетарного ядра через замкнутый фреоновый цикл.",
   "Deep-well geothermal thermoelectric generation station utilizing volcanic mantle convection currents."},

  {"colony_hydro", "Гидроэлектростанция", "Hydro Generation Plant", 1,
   "res/models/colony_hydro.obj", "res/models/colony_hydro", nullptr, 5.0f,
   "Турбинная станция на подповерхностных криопотоках и метановых реках внешних спутников.",
   "Subsurface cryogenic fluid turbine plant extracting kinetic energy from cryogenic liquid flows."},

  {"colony_townhall", "Ратуша администрации", "Colony Townhall", 1,
   "res/models/colony_townhall.obj", "res/models/colony_townhall", nullptr, 4.5f,
   "Центр координации жизнедеятельности поселения, распределения квот и связи с орбитальной станцией.",
   "Civic administration hall for demographic coordination, resource rationing, and orbital communication links."},

  {"colony_parliament", "Совет поселения", "Council Parliament", 1,
   "res/models/colony_parliament.obj", "res/models/colony_parliament", nullptr, 4.5f,
   "Зал ассамблеи колониального самоуправления для принятия законов и директив межзвездной хартии.",
   "Democratic assembly chamber and inter-faction arbitration council hall of the frontier settlement."},

  {"colony_police", "Служба безопасности", "Security & Police", 1,
   "res/models/colony_police.obj", "res/models/colony_police", nullptr, 4.5f,
   "Штаб охраны правопорядка, мониторинга периметра и управления защитными автоматическими турелями базы.",
   "Colonial constabulary station with sensor telemetry monitoring, drone hangars, and perimeter control gates."},

  {"colony_warehouse", "Логистический склад", "Logistics Warehouse", 1,
   "res/models/colony_warehouse.obj", "res/models/colony_warehouse", nullptr, 5.0f,
   "Высокостеллажный автоматизированный терминал долговременного хранения продовольствия, металлов и реагентов.",
   "Automated high-bay logistics depot with pressurized storage cells for ores, nutrients, and replacement drives."},

  {"colony_military", "Оборонный форпост", "Defense Outpost", 1,
   "res/models/colony_military.obj", "res/models/colony_military", nullptr, 5.0f,
   "Бронированный бункер с фазированной РЛС раннего предупреждения об астероидной угрозе и противоударными шахтами.",
   "Fortified defense redoubt with planetary phased-array radar, ballistic shields, and meteor intercept silos."},

  {"colony_houses", "Модульный жилой сектор", "Residential Habitat Sector", 1,
   "res/models/colony_houses.obj", "res/models/colony_houses", nullptr, 5.0f,
   "Индивидуальные модульные капсулы колонистов с приватными садами и индивидуальными шлюзовыми камерами.",
   "Modular residential habitat blocks offering personalized settler quarters, micro-gardens, and personal airlocks."},

  {"colony_apartments", "Многоэтажный жилой комплекс", "Apartment Complex", 1,
   "res/models/colony_apartments.obj", "res/models/colony_apartments", nullptr, 5.0f,
   "Многоярусный высотный жилой массив высокой плотности с интегрированными системами регенерации воды и воздуха.",
   "High-density multi-story residential towers with integrated acoustic baffles and localized air scrubbers."},

  {"colony_pipeline", "Магистральный криотрубопровод", "Main Cryo-Pipeline", 1,
   "res/models/colony_pipeline.obj", "res/models/colony_pipeline", nullptr, 5.0f,
   "Вакуумированный изолированный трубопровод перекачки жидкого водорода, гелия-3 и чистой воды между районами базы.",
   "Cryo-jacketed high-throughput pipeline moving liquid hydrogen, Helium-3, and potable water across districts."},

  {"colony_powerline", "Энергосеть и ЛЭП", "Power Transmission Grid", 1,
   "res/models/colony_powerline.obj", "res/models/colony_powerline", nullptr, 5.0f,
   "Сверхпроводящие пилоны магистральной передачи мегаваттных потоков энергии без омических потерь.",
   "High-temperature superconducting energy transmission towers distributing power without resistive drop."},

  {"colony_solar", "Солнечная ферма", "Photovoltaic Solar Farm", 1,
   "res/models/colony_solar.obj", "res/models/colony_solar", nullptr, 5.0f,
   "Массив двусторонних кремниево-перовскитных фотоэлектрических панелей с автоматическим трекингом светила.",
   "Dual-junction silicon-perovskite solar tracking array with automated self-cleaning electro-repulsive coating."},

  {"colony_diesel", "Резервный генератор", "Backup Power Generator", 1,
   "res/models/colony_diesel.obj", "res/models/colony_diesel", nullptr, 4.5f,
   "Автономный генератор аварийного питания на синтетическом топливе для критических систем жизнеобеспечения.",
   "Heavy-duty synthetic hydrocarbon auxiliary generator for emergency life-support fallback."},

  {"colony_inverter", "Квантовый инвертор энергии", "Power Inverter Substation", 1,
   "res/models/colony_inverter.obj", "res/models/colony_inverter", nullptr, 4.5f,
   "Твердотельная распределительная подстанция с квантовыми сглаживающими конденсаторами емкостью в мегаджоули.",
   "Solid-state power inversion substation with high-voltage solid-state capacitors and transient surge arresters."},

  {"colony_wind", "Атмосферный ветрогенератор", "Atmospheric Wind Turbine", 1,
   "res/models/colony_wind.obj", "res/models/colony_wind", nullptr, 5.0f,
   "Тяжелая ветротурбина с углепластиковыми лопастями для генерации энергии в плотной атмосфере планет и спутников.",
   "High-density atmospheric wind generator optimized for high-pressure alien weather fronts."},

  {"colony_pad", "Посадочная площадка", "Surface Landing Pad", 1,
   "res/models/colony_pad.obj", "res/models/colony_pad", nullptr, 4.5f,
   "Восьмиугольная стартово-посадочная платформа с четырьмя газоотводными траншеями, отбойниками тяги, криогенными мачтами заправки и световым кольцом наведения (Forma CAD + Cycles 2K PBR).",
   "Octagonal launch/landing pad with 4 flame exhaust trenches, blast deflectors, 4 cryogenic umbilical gantry towers, and approach beacon optics (Forma CAD + Cycles 2K PBR)."},

  // === 2: Станции и мегаструктуры (Stations 14 assets) ===
  {"station", "Орбитальная станция (комплекс)", "Orbital Station Complex", 2,
   "res/models/station.obj", "res/models/station", nullptr, 5.5f,
   "Базовый орбитальный форпост человечества на околоземной и планетарной орбитах. Центр докования и торговли.",
   "Standard orbital orbital outpost and interplanetary trade terminus with pressurized habitat rings."},

  {"station_core", "Осевой модуль станции", "Station Core Hub", 2,
   "res/models/station_core.obj", nullptr, "res/models/station", 5.0f,
   "Центральный осевой хаб с нулевой гравитацией, шлюзовыми портами стандарта IDA и квантовыми антеннами ретранслятора.",
   "Zero-G central axial hub with IDA standard docking mechanisms and quantum communication repeaters."},

  {"station_ring", "Гравитационное кольцо станции", "Station Habitat Ring", 2,
   "res/models/station_ring.obj", nullptr, "res/models/station", 5.0f,
   "Вращающийся центробежный модуль обитания, создающий комфортную искусственную гравитацию 0.8g для экипажа.",
   "Centrifugal rotating habitat ring providing simulated 0.8g gravity for long-duration crew health."},

  {"station_panels", "Солнечные батареи станции", "Station Solar Panels", 2,
   "res/models/station_panels.obj", nullptr, "res/models/station", 5.0f,
   "Ориентируемые фотоэлектрические панели станции с радиаторами сброса избыточного технологического тепла.",
   "Sun-tracking photovoltaic arrays coupled with high-emissivity thermal radiators."},

  {"station_aurora", "Станция дальнего рубежа «Аврора»", "Aurora Deep Station", 2,
   "res/models/station_aurora.obj", "res/models/station_aurora", nullptr, 5.5f,
   "Глубококосмический форпост с центральным ядром IDA/SARJ, вращающимся гравитационным кольцом, криосферами и солнечными фермами (Forma CAD + Cycles 2K PBR).",
   "Deep-space vanguard outpost with armored core, spinning centrifuge habitat ring, cryo spheres, and perforated SARJ solar wings (Forma CAD + Cycles 2K PBR)."},

  {"station_aurora_core", "Ядро «Авроры»", "Aurora Core Hub", 2,
   "res/models/station_aurora_core.obj", nullptr, "res/models/station_aurora", 5.0f,
   "Центральная несущая колонна «Авроры» со стыковочными узлами IDA, криотанками, поворотными приводами SARJ и радиаторами (Forma CAD + Cycles 2K PBR).",
   "Armored central core hub of Station Aurora with IDA docking ports, cryogenic spheres, SARJ rotary drums, and radiators (Forma CAD + Cycles 2K PBR)."},

  {"station_aurora_ring", "Кольцо «Авроры»", "Aurora Habitat Ring", 2,
   "res/models/station_aurora_ring.obj", nullptr, "res/models/station_aurora", 5.0f,
   "Вращающийся двухпалубный тор «Авроры» с 16 шпангоутами, перфорированными спицами-лифтами и панорамным остеклением (Forma CAD + Cycles 2K PBR).",
   "Spinning dual-deck centrifuge ring of Aurora with 16 hull frames, lightened radial spokes, and panoramic viewport strips (Forma CAD + Cycles 2K PBR)."},

  {"station_aurora_panels", "Солнечные крылья «Авроры»", "Aurora SARJ Solar Wings", 2,
   "res/models/station_aurora_panels.obj", nullptr, "res/models/station_aurora", 5.5f,
   "Двойные ферменные солнечные батареи с перфорированным лонжероном SARJ, 8 секциями фотоэлементов и торцевыми маяками (Forma CAD + Cycles 2K PBR).",
   "Dual trussed solar wings with lightened SARJ booms, 8 framed photovoltaic array bays, copper busbars, and tip beacons (Forma CAD + Cycles 2K PBR)."},

  {"telescope", "Космический телескоп", "Space Observatory Telescope", 2,
   "res/models/telescope.obj", "res/models/telescope", nullptr, 5.0f,
   "Орбитальная обсерватория класса JWST: 18 золотых бериллиевых шестиугольных сегментов зеркала, 5-слойный экран Kapton и трипод (Forma CAD + Cycles 2K PBR).",
   "JWST-class orbital observatory with 18 gold beryllium hexagonal segments, 5-layer kite Kapton sunshield, and tripod (Forma CAD + Cycles 2K PBR)."},

  {"telescope_mirror", "Первичное зеркало телескопа", "Telescope Primary Mirror", 2,
   "res/models/telescope_mirror.obj", nullptr, "res/models/telescope", 4.5f,
   "18-сегментное бериллиевое главное зеркало с фасками, блендой Кассегрена, отсеком ISIM и триподом вторичного зеркала (Forma CAD + Cycles 2K PBR).",
   "18-segment beveled beryllium primary mirror with Cassegrain baffle, ISIM cryogenics bay, and secondary tripod (Forma CAD + Cycles 2K PBR)."},

  {"telescope_body", "Корпус телескопа", "Telescope Structural Body", 2,
   "res/models/telescope_body.obj", nullptr, "res/models/telescope", 4.5f,
   "5-слойный ромбовидный солнцезащитный тент Kapton, карданная стойка DTA, антенна связи, звёздные датчики и солнечная консоль (Forma CAD + Cycles 2K PBR).",
   "5-layer diamond Kapton sunshield, telescopic DTA gimbal tower, HGA dish, star trackers, and aft solar wing (Forma CAD + Cycles 2K PBR)."},

  {"warp_core", "Ядро варп-генератора", "Alcubierre Warp Core", 2,
   "res/models/warp_core.obj", "res/models/warp_core", nullptr, 5.5f,
   "Квантовый антигравитационный реактор отрицательной энергии, создающий стабильный пузырь деформации пространства-времени.",
   "Quantum exotic matter reactor synthesizing negative energy density to sustain the Alcubierre warp bubble."},

  {"warp_bubble", "Метрика варп-пузыря", "Warp Bubble Metric Shell", 2,
   "res/models/warp_bubble.obj", "res/models/warp_bubble", nullptr, 5.0f,
   "Геометрическая модель внешней границы метрики Алькубьерре: сжатие пространства спереди и расширение сзади.",
   "Geometric boundary shell of the Alcubierre metric: spacetime contraction forward and expansion aft."},

  {"warp_tunnel", "Пространственный туннель", "Warp Distortion Tunnel", 2,
   "res/models/warp_tunnel.obj", "res/models/warp_tunnel", nullptr, 5.0f,
   "Визуализатор динамического туннеля гиперпространственного перехода при включении форсажа варп-привода.",
   "Dynamic spacetime slipstream tunnel generated during faster-than-light hyper-jump transitions."},

  {"warp_drive_vis", "Визуализатор варп-поля", "Warp Field Visualizer", 2,
   "res/models/warp_drive_vis.obj", "res/models/warp_drive_vis", nullptr, 4.5f,
   "Аналитический симулятор силовых линий гравитационного градиента для калибровки привода перед прыжком.",
   "Analytical gravitational tensor field simulator used by flight computers to balance warp bubble symmetry."},

  {"jumpgate", "Орбитальные гиперврата перехода", "Orbital Hypergate / Warp Jumpgate", 2,
   "res/models/jumpgate.obj", "res/models/jumpgate", nullptr, 6.0f,
   "Орбитальные врата гиперпространственного перехода диаметром 9.2м с 8 квантовыми эмиттерами, стыковочными шлюзами и навигационными маяками. Открывают стабильный транзитный коридор сквозь релятивистский космос.",
   "Orbital hypergate megastructure (9.2m ring, 7.48m clear aperture) featuring 8 quantum plasma emitters, docking locks, and navigation beacons for zero-inertia interstellar transit."},

  {"station_megastructure", "Орбитальная Мегаструктура", "Orbital Megastructure", 2,
   "res/models/station_megastructure.obj", "res/models/station_megastructure", nullptr, 7.0f,
   "Исполинская модульная орбитальная станция с двумя встречно-вращающимися кольцами искусственной гравитации, причалами дредноутов и солнечными фермами.",
   "Colossal modular orbital starbase featuring dual counter-rotating gravity tori, docking cradles, and expansive photovoltaic arrays."},

  {"deep_sentinel", "Астрофизический сентинел", "Deep Space Sentinel Observatory", 2,
   "res/models/deep_sentinel.obj", "res/models/deep_sentinel", nullptr, 6.5f,
   "Глубококосмическая интерферометрическая обсерватория с тремя оптическими фермами, криостатом сверхпроводимости и рентгеновским телескопом Вольтера.",
   "Deep-space astrophysical observatory with triple laser interferometer booms, superconducting cryo-bus, and Wolter-I X-ray grazing optics."},

  {"sos_beacon", "Аварийный буй SOS", "Emergency SOS Beacon Buoy", 2,
   "res/models/sos_beacon.obj", "res/models/sos_beacon", nullptr, 4.2f,
   "Автономный буй бедствия с титановым ядром, прорезным защитным кожухом, болтовым фланцем, резьбовым РИТЭГ-блоком и импульсным радиомаяком (Forma CAD + Cycles 2K PBR).",
   "Autonomous distress beacon buoy with titanium pressure core, slotted hazard shroud, bolted flange rings, threaded RTG cartridge, and pulsed SOS emitters (Forma CAD + Cycles 2K PBR)."},

  {"relic_probe", "Реликтовый зонд", "Alien Quantum Relic Probe", 2,
   "res/models/relic_probe.obj", "res/models/relic_probe", nullptr, 4.8f,
   "Неизвестный артефакт Предтеч с обсидиановым монолитом, спиральной бронзовой клеткой, гироскопическими кольцами астролябии и подвешенным квантовым кристаллом (Forma CAD + Cycles 2K PBR).",
   "Unknown precursor artifact with slotted obsidian monolith carapace, helical bronze containment ribs, gyroscopic astrolabe rings, and suspended quantum prism core (Forma CAD + Cycles 2K PBR)."},

  // === 3: Небесные тела и астероиды (Celestial 3 assets) ===
  {"asteroid_1", "Астероид Тип-С (хондрит)", "Asteroid Type-C (Chondrite)", 3,
   "res/models/asteroid_1.obj", "res/models/asteroid", nullptr, 4.5f,
   "Углистый хондритовый астероид, богатый водой, летучими органическими соединениями и гидратированными глинами.",
   "Carbonaceous C-type asteroid rich in trapped water ice, volatiles, and prebiotic organic compounds."},

  {"asteroid_2", "Астероид Тип-S (силикат)", "Asteroid Type-S (Silicate)", 3,
   "res/models/asteroid_2.obj", "res/models/asteroid", nullptr, 4.5f,
   "Каменный силикатный астероид из оливина и пироксена с вкраплениями самородного никелистого железа.",
   "Stony S-type asteroid composed of pyroxene, olivine, and native nickel-iron nodules."},

  {"asteroid_3", "Астероид Тип-M (металл)", "Asteroid Type-M (Metallic)", 3,
   "res/models/asteroid_3.obj", "res/models/asteroid", nullptr, 4.5f,
   "Металлический астероид из чистого железа, никеля, кобальта и металлов платиновой группы — основа металлургии колонии.",
   "Metallic M-type asteroid fragment of a shattered protoplanetary core, rich in iron, nickel, cobalt, and platinum-group metals."}
};

static constexpr size_t kWorkshopCatalogCount = sizeof(kWorkshopCatalog) / sizeof(kWorkshopCatalog[0]);

struct WorkshopGridVertex {
  float x, y, z;
  float nx, ny, nz;
  float u, v;
};

void drawWorkshopTurntableGrid(Shader* shader, const glm::mat4& vp, const glm::vec3& target, float floorY, double time) {
  (void)time;
  static unsigned int s_gridVao = 0;
  static unsigned int s_gridVbo = 0;
  static int s_gridVertCount = 0;
  if (s_gridVao == 0) {
    std::vector<WorkshopGridVertex> verts;
    const float radii[] = {1.5f, 2.3f, 3.1f};
    const int segments = 64;
    for (float r : radii) {
      for (int i = 0; i < segments; ++i) {
        float a0 = static_cast<float>(i) / segments * 6.2831853f;
        float a1 = static_cast<float>(i + 1) / segments * 6.2831853f;
        verts.push_back({r * std::cos(a0), 0.0f, r * std::sin(a0), 0.0f, 1.0f, 0.0f, 0.0f, 0.0f});
        verts.push_back({r * std::cos(a1), 0.0f, r * std::sin(a1), 0.0f, 1.0f, 0.0f, 0.0f, 0.0f});
      }
    }
    for (int a = 0; a < 12; ++a) {
      float ang = static_cast<float>(a) / 12.0f * 6.2831853f;
      verts.push_back({1.1f * std::cos(ang), 0.0f, 1.1f * std::sin(ang), 0.0f, 1.0f, 0.0f, 0.0f, 0.0f});
      verts.push_back({3.3f * std::cos(ang), 0.0f, 3.3f * std::sin(ang), 0.0f, 1.0f, 0.0f, 0.0f, 0.0f});
    }
    s_gridVertCount = static_cast<int>(verts.size());
    glGenVertexArrays(1, &s_gridVao);
    glGenBuffers(1, &s_gridVbo);
    glBindVertexArray(s_gridVao);
    glBindBuffer(GL_ARRAY_BUFFER, s_gridVbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(WorkshopGridVertex)), verts.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(WorkshopGridVertex), reinterpret_cast<const void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(WorkshopGridVertex), reinterpret_cast<const void*>(12));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(WorkshopGridVertex), reinterpret_cast<const void*>(24));
    glBindVertexArray(0);
  }

  if (s_gridVao != 0 && shader) {
    glm::mat4 gridModel = glm::translate(glm::mat4(1.0f), glm::vec3(target.x, floorY, target.z));
    // ship.vert applies u_Model itself (gl_Position = u_MVP * u_Model * p):
    // pass view-projection only, same contract as the model draw below.
    shader->setUniformMat4f("u_MVP", vp);
    shader->setUniformMat4f("u_Model", gridModel);
    shader->setUniformMat4f("u_ShipInv", glm::inverse(gridModel));
    shader->setUniform1f("u_Explode", 0.0f);
    shader->setUniform1i("u_TexOn", 0);
    shader->setUniform1i("u_EmissiveOn", 1);
    shader->setUniform3f("u_BaseColor", glm::vec3(0.12f, 0.35f, 0.55f));
    shader->setUniform3f("u_Emissive", glm::vec3(0.22f, 0.74f, 0.97f) * 1.5f);
    glBindVertexArray(s_gridVao);
    glLineWidth(1.2f);
    glDrawArrays(GL_LINES, 0, s_gridVertCount);
    glBindVertexArray(0);
  }
}
}  // namespace

int AppGL::findWorkshopModelIndex(const char* id) {
  if (!id || !id[0]) return -1;
  for (size_t i = 0; i < kWorkshopCatalogCount; ++i) {
    if (std::strcmp(kWorkshopCatalog[i].id, id) == 0) return static_cast<int>(i);
  }
  return -1;
}

void AppGL::loadWorkshopModel(int modelIdx) {
  if (modelIdx < 0 || modelIdx >= static_cast<int>(kWorkshopCatalogCount)) return;
  if (modelIdx == m_workshopLoadFailedIdx && !m_workshopModelLoaded) return;
  const int prevIdx = m_workshopModelIdx;
  m_workshopModelIdx = modelIdx;
  const auto& entry = kWorkshopCatalog[modelIdx];
  if (!m_workshopModel.load(entry.objPath)) {
    // Битый/отсутствующий файл: не помечаем загруженной и не оставляем
    // чужой меш под новым именем; выбор откатывается в вызывающем коде
    // через m_workshopLoadFailedIdx.
    m_workshopModelIdx = prevIdx;
    m_workshopModelLoaded = false;
    m_workshopLoadFailedIdx = modelIdx;
    return;
  }
  m_workshopLoadFailedIdx = -1;
  if (entry.texBase && entry.texBase[0] != '\0') {
    m_workshopModel.loadTextures(entry.texBase);
  } else if (entry.sharedBase && entry.sharedBase[0] != '\0') {
    m_workshopModel.loadTextures(entry.sharedBase);
  }
  m_workshopModelLoaded = true;
  m_workshopDist = entry.defaultDist > 0.0f ? entry.defaultDist : 5.0f;
  m_workshopPan = glm::vec2(0.0f, 0.0f);
  m_workshopSubsystem = WorkshopSubsystem::Overall;
  m_workshopTargetDist = m_workshopDist;
  m_workshopTargetPan = m_workshopPan;
  m_workshopTargetPitch = 18.0f;
  m_workshopTargetYaw = 35.0f;
  m_workshopLerpActive = false;
}

void AppGL::renderWorkshop3D(int width, int height, double time) {
  if (width <= 0 || height <= 0) return;
  if (!m_workshopModelLoaded) {
    loadWorkshopModel(m_workshopModelIdx);
  }
  if (!m_workshopShaderTried) {
    m_workshopShaderTried = true;
    m_workshopShader = std::make_unique<Shader>("shaders/ship.vert", "shaders/ship.frag");
  }

  static double s_lastWorkshopTime = time;
  float dt = static_cast<float>(time - s_lastWorkshopTime);
  s_lastWorkshopTime = time;
  if (dt < 0.0f || dt > 0.2f) dt = 1.0f / 60.0f;
  if (m_workshopLerpActive) {
    float alpha = std::clamp(dt * 5.5f, 0.0f, 1.0f);
    m_workshopDist += (m_workshopTargetDist - m_workshopDist) * alpha;
    m_workshopPan.x += (m_workshopTargetPan.x - m_workshopPan.x) * alpha;
    m_workshopPan.y += (m_workshopTargetPan.y - m_workshopPan.y) * alpha;
    m_workshopPitch += (m_workshopTargetPitch - m_workshopPitch) * alpha;
    float yawDiff = m_workshopTargetYaw - m_workshopYaw;
    while (yawDiff > 180.0f) yawDiff -= 360.0f;
    while (yawDiff < -180.0f) yawDiff += 360.0f;
    m_workshopYaw += yawDiff * alpha;
    if (std::abs(m_workshopDist - m_workshopTargetDist) < 0.05f &&
        glm::length(m_workshopPan - m_workshopTargetPan) < 0.02f) {
      m_workshopLerpActive = false;
    }
  } else if (m_workshopAutoRotate) {
    m_workshopYaw += dt * m_workshopRotateSpeed;
    if (m_workshopYaw >= 360.0f) m_workshopYaw -= 360.0f;
  }

  if (m_workshopExplodeAnim) {
    float cycle = 0.5f + 0.5f * std::sin(static_cast<float>(time) * 1.5f);
    m_workshopExplode = cycle * 1.5f;
  }

  // Модель рендерится в rect центральной колонки (из прошлого кадра drawWorkshopPage),
  // иначе она центрируется на весь экран и прячется под боковые панели.
  const bool useCanvas = m_workshopCanvasW > 50.0f && m_workshopCanvasH > 50.0f;
  int viewX = 0, viewY = 0, viewW = width, viewH = height;
  if (useCanvas) {
    viewW = std::max(1, static_cast<int>(m_workshopCanvasW));
    viewH = std::max(1, static_cast<int>(m_workshopCanvasH));
    viewX = std::clamp(static_cast<int>(m_workshopCanvasX), 0, std::max(0, width - viewW));
    viewY = std::clamp(height - static_cast<int>(m_workshopCanvasY) - viewH, 0,
                       std::max(0, height - viewH));
  }
  glViewport(viewX, viewY, viewW, viewH);
  if (useCanvas) {
    glEnable(GL_SCISSOR_TEST);
    glScissor(viewX, viewY, viewW, viewH);
  }
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glClearColor(0.024f, 0.028f, 0.038f, 1.0f);
  glClear(GL_DEPTH_BUFFER_BIT);

  float aspect = static_cast<float>(viewW) / static_cast<float>(viewH);
  glm::mat4 proj = glm::perspective(glm::radians(42.0f), aspect, 0.05f, 200.0f);

  float yawRad = glm::radians(m_workshopYaw);
  float pitchRad = glm::radians(std::clamp(m_workshopPitch, -85.0f, 85.0f));

  glm::vec3 camOffset(
      m_workshopDist * std::cos(pitchRad) * std::sin(yawRad),
      m_workshopDist * std::sin(pitchRad),
      m_workshopDist * std::cos(pitchRad) * std::cos(yawRad));

  glm::vec3 target = glm::vec3(m_workshopPan.x, m_workshopPan.y, 0.0f);
  glm::vec3 camPos = target + camOffset;
  glm::mat4 view = glm::lookAt(camPos, target, glm::vec3(0.0f, 1.0f, 0.0f));
  glm::mat4 vp = proj * view;

  float floorY = target.y - 1.5f;

  if (m_workshopShader) {
    m_workshopShader->bind();
    m_workshopShader->setUniform3f("u_CamPos", camPos);

    float lightAzRad = glm::radians(m_workshopLightAngle);
    glm::vec3 keyDir = glm::normalize(glm::vec3(std::sin(lightAzRad) * 0.8f, 0.7f, std::cos(lightAzRad) * 0.8f));
    glm::vec3 keyCol = glm::vec3(1.0f, 0.98f, 0.95f) * (m_workshopLightIntensity * 16.0f);
    m_workshopShader->setUniform3f("u_KeyDir", keyDir);
    m_workshopShader->setUniform3f("u_KeyColor", keyCol);

    static GLuint s_studioCubemap = 0;
    if (s_studioCubemap == 0) {
      glGenTextures(1, &s_studioCubemap);
      glBindTexture(GL_TEXTURE_CUBE_MAP, s_studioCubemap);
      const float faceColors[6][3] = {
        {0.36f, 0.46f, 0.55f},
        {0.31f, 0.38f, 0.48f},
        {0.66f, 0.78f, 0.94f},
        {0.17f, 0.20f, 0.26f},
        {0.50f, 0.60f, 0.72f},
        {0.29f, 0.35f, 0.43f}
      };
      for (int face = 0; face < 6; ++face) {
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_RGB16F,
                     1, 1, 0, GL_RGB, GL_FLOAT, faceColors[face]);
      }
      glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, s_studioCubemap);

    m_workshopShader->setUniform1i("u_Env", 0);
    m_workshopShader->setUniform1i("u_Albedo", 1);
    m_workshopShader->setUniform1i("u_NormalTex", 2);
    m_workshopShader->setUniform1i("u_RoughTex", 3);
    m_workshopShader->setUniform1i("u_MetalTex", 4);
    m_workshopShader->setUniform1i("u_EmissiveTex", 5);
    m_workshopShader->setUniform1i("u_SkinAlbedo", 6);
    m_workshopShader->setUniform1i("u_SkinRough", 7);
    m_workshopShader->setUniform1f("u_EnvMaxLod", 9.0f);
    m_workshopShader->setUniform1f("u_ReflK", 0.9f);
    m_workshopShader->setUniform3f("u_InvScale", 1.0f, 1.0f, 1.0f);
    m_workshopShader->setUniform1i("u_FlatNormal", 0);
    m_workshopShader->setUniform1f("u_RingSpin", 0.0f);
    m_workshopShader->setUniform1f("u_EntryPlasma", 0.0f);
    glm::vec3 hullTint(1.0f);
    glm::vec3 accentTint(1.0f);
    if (m_workshopLivery == 1) {
      // NASA Classic White / Black
      hullTint = glm::vec3(1.15f, 1.15f, 1.18f);
      accentTint = glm::vec3(0.20f, 0.22f, 0.25f);
    } else if (m_workshopLivery == 2) {
      // Stealth Titanium
      hullTint = glm::vec3(0.42f, 0.45f, 0.49f);
      accentTint = glm::vec3(0.28f, 0.32f, 0.36f);
    } else if (m_workshopLivery == 3) {
      // Deep Blue Explorer
      hullTint = glm::vec3(0.35f, 0.60f, 0.95f);
      accentTint = glm::vec3(0.12f, 0.28f, 0.55f);
    } else if (m_workshopLivery == 4) {
      // Solar Gold
      hullTint = glm::vec3(1.10f, 0.82f, 0.38f);
      accentTint = glm::vec3(0.95f, 0.42f, 0.12f);
    }

    m_workshopShader->setUniform3f("u_HullTint", hullTint);
    m_workshopShader->setUniform3f("u_AccentTint", accentTint);
    m_workshopShader->setUniform3f("u_EmissiveTint", glm::vec3(m_workshopEmissiveScale));
    m_workshopShader->setUniform1f("u_StationPbr", 0.0f);
    m_workshopShader->setUniform1f("u_HullWear", -1.0f);
    m_workshopShader->setUniform1i("u_RenderMode", m_workshopRenderMode);

    // Draw grid platform
    drawWorkshopTurntableGrid(m_workshopShader.get(), vp, target, floorY, time);

    if (m_workshopModel.ready()) {
      glm::vec3 dims = m_workshopModel.dimensions();
      float maxDim = std::max({dims.x, dims.y, dims.z, 0.01f});
      float targetScale = 2.8f / maxDim;
      if (useCanvas && viewH > 0) {
        // Fit по реальной проекции AABB в clip-space (с перспективным делением):
        // габариты в view-space не учитывали перспективу, поэтому плоские
        // широкие модели (warp_core) клипались по краям канваса.
        const glm::vec3 halfExt = dims * (0.5f * targetScale);
        float maxAbsX = 0.0f, maxAbsY = 0.0f;
        bool behind = false;
        for (int c = 0; c < 8; ++c) {
          const glm::vec3 corner((c & 1) ? halfExt.x : -halfExt.x,
                                 (c & 2) ? halfExt.y : -halfExt.y,
                                 (c & 4) ? halfExt.z : -halfExt.z);
          const glm::vec4 clip = vp * glm::vec4(corner, 1.0f);
          if (clip.w <= 1e-4f) {
            behind = true;
            continue;
          }
          maxAbsX = std::max(maxAbsX, std::abs(clip.x / clip.w));
          maxAbsY = std::max(maxAbsY, std::abs(clip.y / clip.w));
        }
        const float extent = std::max(maxAbsX, maxAbsY);
        if (!behind && extent > 1e-4f) {
          targetScale *= std::clamp(0.86f / extent, 0.35f, 1.0f);
        }
      }

      glm::mat4 modelMat = glm::translate(glm::mat4(1.0f), target);
      modelMat = glm::scale(modelMat, glm::vec3(targetScale));
      modelMat = glm::translate(modelMat, -m_workshopModel.center());

      // ship.vert computes gl_Position = u_MVP * (u_Model * p), so u_MVP must
      // stay the view-projection only. Passing vp * modelMat applied the model
      // transform twice (scale squared): warp_core clipped, jumpgate shrank.
      m_workshopShader->setUniformMat4f("u_MVP", vp);
      m_workshopShader->setUniformMat4f("u_Model", modelMat);
      m_workshopShader->setUniformMat4f("u_ShipInv", glm::inverse(modelMat));
      m_workshopShader->setUniform1f("u_Explode", m_workshopExplode);

      if (m_workshopRenderMode == 1) {
        // Clay / Studio
        m_workshopShader->setUniform1i("u_TexOn", 0);
        m_workshopShader->setUniform1i("u_EmissiveOn", 0);
        m_workshopShader->setUniform3f("u_BaseColor", glm::vec3(0.72f, 0.74f, 0.78f));
        m_workshopShader->setUniform1f("u_Metal", 0.05f);
        m_workshopShader->setUniform1f("u_Rough", 0.55f);
        m_workshopShader->setUniform3f("u_Emissive", glm::vec3(0.0f));
      } else {
        // PBR Realistic
        const bool texOn = m_workshopModel.textured();
        m_workshopShader->setUniform1i("u_TexOn", texOn ? 1 : 0);
        m_workshopShader->setUniform3f("u_BaseColor", glm::vec3(0.85f, 0.88f, 0.92f));
        m_workshopShader->setUniform1f("u_Metal", 0.75f);
        m_workshopShader->setUniform1f("u_Rough", 0.40f);
        if (texOn) {
          m_workshopModel.bindTextures(1);
        }
        const bool emOn = m_workshopModel.emissive();
        m_workshopShader->setUniform1i("u_EmissiveOn", emOn ? 1 : 0);
        m_workshopShader->setUniform3f("u_Emissive", glm::vec3(0.0f));
      }

      if (m_workshopWireframe || m_workshopRenderMode == 3) {
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        glEnable(GL_LINE_SMOOTH);
        glLineWidth(1.2f);
        m_workshopModel.draw();
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
      } else {
        m_workshopModel.draw();
        if (m_workshopWireframe) {
          glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
          glEnable(GL_POLYGON_OFFSET_LINE);
          glPolygonOffset(-1.0f, -1.0f);
          m_workshopShader->setUniform1i("u_TexOn", 0);
          m_workshopShader->setUniform3f("u_BaseColor", glm::vec3(0.2f, 0.8f, 1.0f));
          m_workshopShader->setUniform1i("u_EmissiveOn", 1);
          m_workshopShader->setUniform3f("u_Emissive", glm::vec3(0.2f, 0.8f, 1.0f) * 2.0f);
          m_workshopModel.draw();
          glDisable(GL_POLYGON_OFFSET_LINE);
          glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        }
      }
    }

    m_workshopShader->unbind();
  }

  glDisable(GL_DEPTH_TEST);
  if (useCanvas) {
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, width, height);
  }
}

void AppGL::drawWorkshopPage(float colAreaH) {
  if (!m_workshopModelLoaded) {
    loadWorkshopModel(m_workshopModelIdx);
  }

  const float fullW = ImGui::GetContentRegionAvail().x;
  const float listW = std::clamp(fullW * 0.28f, 260.0f, 310.0f);
  const float inspW = std::clamp(fullW * 0.32f, 280.0f, 330.0f);
  const float canvasW = fullW - listW - inspW - 16.0f;

  ImGuiIO& io = ImGui::GetIO();
  if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
    menuGoBack();
    return;
  }

  // === 1. Левая колонка: Каталог моделей ===
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.015f, 0.025f, 0.038f, 0.92f));
  if (ImGui::BeginChild("##WorkshopCatalog", ImVec2(listW, colAreaH), true)) {
    menuSection(m_headingFont, uiRu("АНГАР МОДЕЛЕЙ", "MODEL HANGAR"));
    ImGui::TextColored(menuui::kTextDim, "%s",
                       uiRu("Флот, колонии, станции и астероиды",
                            "Fleet, colonies, stations and asteroids"));
    ImGui::Dummy(ImVec2(0.0f, 4.0f));

    // Категории
    const char* catLabels[5] = {
      uiRu("Все", "All"),
      uiRu("Флот", "Fleet"),
      uiRu("Колония", "Colony"),
      uiRu("Станции", "Stations"),
      uiRu("Космос", "Space")
    };
    // Тихие вкладки категорий: ширина по тексту, переход на вторую строку при нехватке места.
    const float chipRowX = ImGui::GetCursorScreenPos().x;
    const float chipRowRight = chipRowX + ImGui::GetContentRegionAvail().x;
    float chipNextX = chipRowX;
    bool chipFirstInRow = true;
    auto drawCategoryChip = [&](const char* label, int catIdx) {
      const ImVec2 ts = ImGui::CalcTextSize(label);
      const float w = ts.x + 16.0f;
      if (!chipFirstInRow && chipNextX + w > chipRowRight) {
        chipFirstInRow = true;  // естественный перенос на следующую строку
      } else if (!chipFirstInRow) {
        ImGui::SameLine(0.0f, 4.0f);
      }
      ImGui::PushID(catIdx);
      const ImVec2 p = ImGui::GetCursorScreenPos();
      const bool pressed = ImGui::InvisibleButton(label, ImVec2(w, 24.0f));
      const bool hovered = ImGui::IsItemHovered();
      const bool focused = ImGui::IsItemFocused();
      const bool active = (m_workshopCategory == catIdx);
      ImDrawList* cdl = ImGui::GetWindowDrawList();
      if (active || hovered || focused) {
        cdl->AddRectFilled(p, ImVec2(p.x + w, p.y + 24.0f), menuui::kRowHoverBg, 4.0f);
      }
      const ImU32 col = active ? menuui::kAccentText
                               : ((hovered || focused) ? ImGui::GetColorU32(menuui::kText)
                                                       : ImGui::GetColorU32(menuui::kTextDim));
      cdl->AddText(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + (24.0f - ts.y) * 0.5f), col, label);
      if (active) {
        cdl->AddRectFilled(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + 22.0f),
                           ImVec2(p.x + (w + ts.x) * 0.5f, p.y + 24.0f),
                           menuui::kAccentU32, 1.0f);
      } else if (hovered || focused) {
        cdl->AddRectFilled(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + 23.0f),
                           ImVec2(p.x + (w + ts.x) * 0.5f, p.y + 24.0f),
                           menuui::alphaOf(menuui::kAccentU32, focused ? 160 : 90), 1.0f);
      }
      if (focused && !active) {
        cdl->AddRect(ImVec2(p.x - 1.0f, p.y - 1.0f), ImVec2(p.x + w + 1.0f, p.y + 25.0f),
                     menuui::alphaOf(menuui::kAccentU32, 160), 5.0f, 0, 1.0f);
      }
      ImGui::PopID();
      chipNextX = p.x + w + 4.0f;
      chipFirstInRow = false;
      if (pressed) {
        m_workshopCategory = catIdx;
        m_audio.playBlip();
      }
    };
    for (int c = 0; c < 5; ++c) {
      drawCategoryChip(catLabels[c], c);
    }

    ImGui::Spacing();
    ImGui::SetNextItemWidth(listW - 54.0f);
    ImGui::InputTextWithHint("##WorkshopSearch", uiRu("Поиск модели...", "Search model..."),
                             m_workshopSearch, sizeof(m_workshopSearch));
    ImGui::SameLine();
    if (ImGui::Button("X", ImVec2(24.0f, 0.0f))) {
      m_workshopSearch[0] = '\0';
    }


    // Список моделей
    if (ImGui::BeginChild("##ModelListScroll", ImVec2(-1.0f, -1.0f), false)) {
      int visibleCount = 0;
      for (size_t i = 0; i < kWorkshopCatalogCount; ++i) {
        const auto& entry = kWorkshopCatalog[i];
        if (m_workshopCategory != 0 && entry.category != (m_workshopCategory - 1)) {
          continue;
        }
        if (m_workshopSearch[0] != '\0') {
          if (!fuzzyMatch(entry.nameRu, m_workshopSearch) &&
              !fuzzyMatch(entry.nameEn, m_workshopSearch) &&
              !fuzzyMatch(entry.id, m_workshopSearch)) {
            continue;
          }
        }

        bool isSelected = (m_workshopModelIdx == static_cast<int>(i));
        ImGui::PushID(static_cast<int>(i));

        if (isSelected) {
          ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.08f, 0.22f, 0.32f, 0.85f));
          ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.11f, 0.28f, 0.40f, 0.92f));
          ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.94f, 0.97f, 0.99f, 1.0f));
        }

        std::string rowLabel = std::string(uiRu(entry.nameRu, entry.nameEn));
        if (ImGui::Selectable(rowLabel.c_str(), isSelected, 0, ImVec2(0.0f, 22.0f))) {
          if (m_workshopModelIdx != static_cast<int>(i)) {
            loadWorkshopModel(static_cast<int>(i));
            m_audio.playBlip();
          }
        }
        // Длинные названия в узкой колонке обрезаются Selectable — полное имя в тултипе.
        if (ImGui::IsItemHovered()) {
          ImGui::SetTooltip("%s", rowLabel.c_str());
        }

        if (isSelected) {
          ImGui::PopStyleColor(3);
        }

        ImGui::PopID();
        ++visibleCount;
      }

      if (visibleCount == 0) {
        ImGui::TextColored(menuui::kTextDim, "%s", uiRu("Модели не найдены", "No models found"));
      }
    }
    ImGui::EndChild();
  }
  ImGui::EndChild();
  ImGui::PopStyleColor(1);

  // === 2. Центральная область: Интерактивный визор (Turntable Canvas) ===
  ImGui::SameLine(0.0f, 8.0f);
  if (ImGui::BeginChild("##WorkshopCenter", ImVec2(canvasW, colAreaH), false,
                        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    const auto& entry = kWorkshopCatalog[m_workshopModelIdx];

    // Rect визора для renderWorkshop3D на следующем кадре: модель центрируется
    // в колонке, а не на весь экран за панелями.
    const ImVec2 canvasPosNow = ImGui::GetCursorScreenPos();
    const ImVec2 canvasAvailNow = ImGui::GetContentRegionAvail();
    m_workshopCanvasX = canvasPosNow.x;
    m_workshopCanvasY = canvasPosNow.y;
    m_workshopCanvasW = canvasAvailNow.x;
    m_workshopCanvasH = canvasAvailNow.y;

    // Onscreen HUD DrawList
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 cp = ImGui::GetWindowPos();

    // Заголовок текущей модели по центру визора
    std::string titleStr = uiRu(entry.nameRu, entry.nameEn);
    ImVec2 tSz = ImGui::CalcTextSize(titleStr.c_str());
    float titleX = cp.x + (canvasW - tSz.x) * 0.5f;
    float titleY = cp.y + 12.0f;
    dl->AddRectFilled(ImVec2(titleX - 14.0f, titleY - 4.0f),
                      ImVec2(titleX + tSz.x + 14.0f, titleY + tSz.y + 4.0f),
                      IM_COL32(4, 10, 18, 190), 6.0f);
    dl->AddRect(ImVec2(titleX - 14.0f, titleY - 4.0f),
                ImVec2(titleX + tSz.x + 14.0f, titleY + tSz.y + 4.0f),
                menuui::accentAlpha(120), 6.0f);
    dl->AddText(ImVec2(titleX, titleY), IM_COL32(230, 245, 255, 255), titleStr.c_str());

    // Горизонтальный тулбар фокуса подсистем корабля
    ImGui::SetCursorPos(ImVec2(10.0f, 42.0f));
    auto drawSubsystemBtn = [&](const char* label, WorkshopSubsystem sub, float btnW) {
      (void)btnW;  // ширина вкладки считается по тексту, чтобы подписи не клипились
      const ImVec2 ts = ImGui::CalcTextSize(label);
      const float w = std::max(52.0f, ts.x + 12.0f);
      const ImVec2 p = ImGui::GetCursorScreenPos();
      ImGui::PushID(label);
      const bool pressed = ImGui::InvisibleButton(label, ImVec2(w, 24.0f));
      const bool hovered = ImGui::IsItemHovered();
      const bool focused = ImGui::IsItemFocused();
      const bool active = (m_workshopSubsystem == sub);
      ImDrawList* sdl = ImGui::GetWindowDrawList();
      if (active || hovered || focused) {
        sdl->AddRectFilled(p, ImVec2(p.x + w, p.y + 24.0f), menuui::kRowHoverBg, 4.0f);
      }
      const ImU32 col = active ? menuui::kAccentText
                               : ((hovered || focused) ? ImGui::GetColorU32(menuui::kText)
                                                       : ImGui::GetColorU32(menuui::kTextDim));
      sdl->AddText(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + (24.0f - ts.y) * 0.5f), col, label);
      if (active) {
        sdl->AddRectFilled(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + 22.0f),
                           ImVec2(p.x + (w + ts.x) * 0.5f, p.y + 24.0f),
                           menuui::kAccentU32, 1.0f);
      } else if (hovered || focused) {
        sdl->AddRectFilled(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + 23.0f),
                           ImVec2(p.x + (w + ts.x) * 0.5f, p.y + 24.0f),
                           menuui::alphaOf(menuui::kAccentU32, focused ? 160 : 90), 1.0f);
      }
      if (focused && !active) {
        sdl->AddRect(ImVec2(p.x - 1.0f, p.y - 1.0f), ImVec2(p.x + w + 1.0f, p.y + 25.0f),
                     menuui::alphaOf(menuui::kAccentU32, 160), 5.0f, 0, 1.0f);
      }
      ImGui::PopID();
      if (pressed) {
        m_workshopSubsystem = sub;
        float bDist = entry.defaultDist > 0.0f ? entry.defaultDist : 5.0f;
        if (sub == WorkshopSubsystem::Overall) {
          m_workshopTargetDist = bDist;
          m_workshopTargetPan = glm::vec2(0.0f, 0.0f);
          m_workshopTargetPitch = 18.0f;
          m_workshopTargetYaw = 35.0f;
        } else if (sub == WorkshopSubsystem::Cockpit) {
          m_workshopTargetDist = bDist * 0.45f;
          m_workshopTargetPan = glm::vec2(0.0f, 0.22f);
          m_workshopTargetPitch = 14.0f;
          m_workshopTargetYaw = 175.0f;
        } else if (sub == WorkshopSubsystem::Reactor) {
          m_workshopTargetDist = bDist * 0.52f;
          m_workshopTargetPan = glm::vec2(0.0f, 0.0f);
          m_workshopTargetPitch = 28.0f;
          m_workshopTargetYaw = 45.0f;
        } else if (sub == WorkshopSubsystem::Propulsion) {
          m_workshopTargetDist = bDist * 0.46f;
          m_workshopTargetPan = glm::vec2(0.0f, -0.15f);
          m_workshopTargetPitch = 16.0f;
          m_workshopTargetYaw = -20.0f;
        } else if (sub == WorkshopSubsystem::WingsRadiators) {
          m_workshopTargetDist = bDist * 0.62f;
          m_workshopTargetPan = glm::vec2(0.35f, 0.0f);
          m_workshopTargetPitch = 32.0f;
          m_workshopTargetYaw = 90.0f;
        } else if (sub == WorkshopSubsystem::DockingPort) {
          m_workshopTargetDist = bDist * 0.36f;
          m_workshopTargetPan = glm::vec2(0.0f, 0.32f);
          m_workshopTargetPitch = 8.0f;
          m_workshopTargetYaw = 180.0f;
        }
        m_workshopLerpActive = true;
        m_workshopAutoRotate = false;
        m_audio.playBlip();
      }
    };

    // Автоширина по подписи; на узком холсте ряд переносится на вторую
    // строку, а канвас сдвигается вниз (раньше «Двигатели» обрезались краем).
    struct SubsystemBtnSpec {
      const char* label;
      WorkshopSubsystem sub;
    };
    const SubsystemBtnSpec subBtns[6] = {
        {uiRu("Все", "All"), WorkshopSubsystem::Overall},
        {uiRu("Кабина", "Cockpit"), WorkshopSubsystem::Cockpit},
        {uiRu("Реактор", "Reactor"), WorkshopSubsystem::Reactor},
        {uiRu("Двигатели", "Engines"), WorkshopSubsystem::Propulsion},
        {uiRu("Крылья", "Wings"), WorkshopSubsystem::WingsRadiators},
        {uiRu("Шлюз", "Airlock"), WorkshopSubsystem::DockingPort}};
    float subX = 10.0f;
    float subY = 42.0f;
    int subRows = 1;
    for (const auto& btn : subBtns) {
      const float bw = std::clamp(ImGui::CalcTextSize(btn.label).x + 16.0f, 52.0f, 105.0f);
      if (subX + bw > canvasW - 6.0f && subX > 10.0f) {
        subX = 10.0f;
        subY += 26.0f;
        ++subRows;
      }
      ImGui::SetCursorPos(ImVec2(subX, subY));
      drawSubsystemBtn(btn.label, btn.sub, bw);
      subX += bw + 4.0f;
    }
    const float canvasTopY = (subRows > 1) ? 96.0f : 70.0f;
    ImGui::SetCursorPos(ImVec2(0.0f, canvasTopY));
    ImGui::InvisibleButton(
        "##WorkshopCanvas", ImVec2(canvasW, std::max(40.0f, colAreaH - 40.0f - canvasTopY)));
    if (ImGui::IsItemActive()) {
      if (ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        m_workshopYaw += io.MouseDelta.x * 0.5f;
        m_workshopPitch += io.MouseDelta.y * 0.5f;
        m_workshopPitch = std::clamp(m_workshopPitch, -85.0f, 85.0f);
        m_workshopLerpActive = false;
      }
      if (ImGui::IsMouseDragging(ImGuiMouseButton_Right) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
        float panSpeed = 0.0035f * m_workshopDist;
        m_workshopPan.x += io.MouseDelta.x * panSpeed;
        m_workshopPan.y -= io.MouseDelta.y * panSpeed;
        m_workshopLerpActive = false;
      }
    }
    if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f) {
      m_workshopDist = std::clamp(m_workshopDist - io.MouseWheel * 0.45f, 1.0f, 25.0f);
      m_workshopLerpActive = false;
    }

    // Нижняя панель быстрых действий визора
    ImGui::SetCursorPos(ImVec2(10.0f, colAreaH - 34.0f));
    if (ImGui::Button(uiRu("Камера", "Camera"), ImVec2(95.0f, 24.0f))) {
      m_workshopYaw = 35.0f;
      m_workshopPitch = 18.0f;
      m_workshopPan = glm::vec2(0.0f, 0.0f);
      m_workshopDist = entry.defaultDist > 0.0f ? entry.defaultDist : 5.0f;
      m_workshopTargetDist = m_workshopDist;
      m_workshopTargetPan = m_workshopPan;
      m_workshopTargetPitch = m_workshopPitch;
      m_workshopTargetYaw = m_workshopYaw;
      m_workshopLerpActive = false;
      m_workshopExplode = 0.0f;
      m_workshopExplodeAnim = false;
      m_audio.playBlip();
    }
    ImGui::SameLine(0.0f, 6.0f);
    const char* autoRotText = m_workshopAutoRotate ? uiRu("■ Стоп", "■ Stop") : uiRu("▶ Вращение", "▶ Rotate");
    if (ImGui::Button(autoRotText, ImVec2(95.0f, 24.0f))) {
      m_workshopAutoRotate = !m_workshopAutoRotate;
      if (m_workshopAutoRotate) m_workshopLerpActive = false;
      m_audio.playBlip();
    }
    // Подсказка жестов — только если влезает рядом с кнопками (на узком
    // холсте текст уезжал за край канваса).
    if (canvasW >= 560.0f) {
      ImGui::SameLine(0.0f, 8.0f);
      ImGui::TextColored(menuui::kTextDim, "%s",
                         uiRu("Вращение · Панорама · Зум",
                              "Orbit · Pan · Zoom"));
    }
  }
  ImGui::EndChild();

  // === 3. Правая колонка: Телеметрия, Спецификации и Управление рендером ===
  ImGui::SameLine(0.0f, 8.0f);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.015f, 0.025f, 0.038f, 0.92f));
  if (ImGui::BeginChild("##WorkshopInspector", ImVec2(inspW, colAreaH), true)) {
    const auto& entry = kWorkshopCatalog[m_workshopModelIdx];

    if (m_headingFont) ImGui::PushFont(m_headingFont);
    ImGui::PushTextWrapPos(inspW - 24.0f);
    ImGui::TextColored(menuui::kText, "%s", uiRu(entry.nameRu, entry.nameEn));
    ImGui::PopTextWrapPos();
    if (m_headingFont) ImGui::PopFont();
    {
      static const char* catRu[4] = {"Флот", "Колонии", "Станции", "Небесные тела"};
      static const char* catEn[4] = {"Fleet", "Colonies", "Stations", "Celestial"};
      const int catIdx = std::clamp(entry.category, 0, 3);
      ImGui::TextColored(menuui::kTextMute, "%s: %s · %s",
                         uiRu("Категория", "Category"), uiRu(catRu[catIdx], catEn[catIdx]),
                         entry.id);
    }
    ImGui::Dummy(ImVec2(0.0f, 4.0f));
    ImGui::Dummy(ImVec2(0.0f, 6.0f));

    // 1. Геометрия — сразу под заголовком спецификации (без пустого родителя).
    menuSection(m_headingFont, uiRu("СПЕЦИФИКАЦИЯ", "SPECIFICATION"));
    ImGui::Text("%s: %u ▲", uiRu("Полигоны", "Triangles"), m_workshopModel.triangleCount());
    ImGui::Text("%s: %u ●", uiRu("Вершины", "Vertices"), m_workshopModel.vertexCount());
    glm::vec3 dims = m_workshopModel.dimensions();
    ImGui::Text("%s: %.2f x %.2f x %.2f м", uiRu("Габариты", "Bounds"), dims.x, dims.y, dims.z);


    // 2. Инженерная телеметрия подсистемы: только у кораблей флота; у колоний,
    // станций и астероидов одни и те же цифры тяги/Казимира были бы ложью.
    const bool fleetShip =
        (entry.category == 0 && std::strcmp(entry.id, "bridge_interior") != 0);
    menuSection(m_headingFont,
                fleetShip ? uiRu("Типовая телеметрия класса", "Typical class telemetry")
                          : uiRu("Телеметрия", "Telemetry"));
    ImGui::PushTextWrapPos(inspW - 24.0f);
    if (!fleetShip) {
      ImGui::TextWrapped("%s", uiRu("Для этой модели доступен только общий контур.",
                                    "Only the overall contour is available for this model."));
    } else if (m_workshopSubsystem == WorkshopSubsystem::Overall) {
      ImGui::TextColored(ImVec4(0.2f, 0.85f, 0.45f, 1.0f), "● %s", uiRu("Общий контур судна активен", "Vessel main contour active"));
      ImGui::Text("%s: %s", uiRu("Назначение", "Class"), uiRu("Экспедиционный FTL-комплекс", "Expedition FTL Vessel"));
      ImGui::Text("%s: %s", uiRu("Корпус", "Hull"), uiRu("Титаново-углеродный композит", "Titanium-Carbon Composite"));
    } else if (m_workshopSubsystem == WorkshopSubsystem::Cockpit) {
      ImGui::TextColored(ImVec4(0.2f, 0.85f, 0.45f, 1.0f), "● %s", uiRu("Носовой командный отсек", "Forward Command Module"));
      ImGui::Text("%s: %s", uiRu("Авионика", "Avionics"), uiRu("Квантовая навигация v5.4", "Quantum Nav System v5.4"));
      ImGui::Text("%s: %s", uiRu("Визор HUD", "HUD Visor"), uiRu("Многослойный ACES HDR", "Multi-layer ACES HDR"));
      ImGui::Text("%s: %s", uiRu("СЖО ECLSS", "Life Support"), uiRu("100% O2, 101.3 kPa", "100% O2, 101.3 kPa"));
      ImGui::Text("%s: %s", uiRu("Гасители G", "Inertial Dampers"), uiRu("99.98% компенсации", "99.98% Compensation"));
    } else if (m_workshopSubsystem == WorkshopSubsystem::Reactor) {
      ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), "● %s", uiRu("Квантовое варп-ядро", "Quantum Warp Core"));
      ImGui::Text("%s: %s", uiRu("Тип привода", "Drive Type"), uiRu("Метрический пузырь Алькубьерре", "Alcubierre Metric Bubble"));
      ImGui::Text("%s: %s", uiRu("Поле Казимира", "Casimir Density"), "-1.24e18 Дж/м³");
      ImGui::Text("%s: %s", uiRu("Частота волны", "Warp Frequency"), "432.8 THz");
      ImGui::Text("%s: %s", uiRu("Стабильность", "Stability"), "99.94% [NOMINAL]");
    } else if (m_workshopSubsystem == WorkshopSubsystem::Propulsion) {
      ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.2f, 1.0f), "● %s", uiRu("Маршевая двигательная установка", "Main Propulsion Assembly"));
      ImGui::Text("%s: %s", uiRu("Двигатели", "Thrusters"), uiRu("Плазменные импульсные сопла", "Plasma Pulse Nozzles"));
      ImGui::Text("%s: %s", uiRu("Тяга в вакууме", "Vacuum Thrust"), "1 450 kN (FTL: 4 200 kN)");
      ImGui::Text("%s: %s", uiRu("Удельный импульс", "Specific Impulse"), "12 500 с (Isp)");
      ImGui::Text("%s: %s", uiRu("Давление камеры", "Chamber Press."), "28.5 MPa");
    } else if (m_workshopSubsystem == WorkshopSubsystem::WingsRadiators) {
      ImGui::TextColored(ImVec4(0.9f, 0.85f, 0.3f, 1.0f), "● %s", uiRu("Энергосистема и охлаждение", "Power & Thermal Radiators"));
      ImGui::Text("%s: %s", uiRu("Солнечные крылья", "PV Arrays"), uiRu("GaAs фотоэлементы (КПД 38.5%)", "Triple-junction GaAs"));
      ImGui::Text("%s: %s", uiRu("Генерация э/э", "Power Output"), "185 kW (1 AU)");
      ImGui::Text("%s: %s", uiRu("Радиаторы", "Radiators"), uiRu("Графеновые тепловые трубки", "Graphene Loop Heat Pipes"));
      ImGui::Text("%s: %s", uiRu("Теплоотвод", "Heat Dissipation"), "420 kW");
    } else if (m_workshopSubsystem == WorkshopSubsystem::DockingPort) {
      ImGui::TextColored(ImVec4(0.4f, 0.85f, 0.95f, 1.0f), "● %s", uiRu("Стыковочный шлюзовой агрегат", "Airlock & Docking Mechanism"));
      ImGui::Text("%s: %s", uiRu("Стандарт", "Mechanism"), "APAS-95 / NDS Active");
      ImGui::Text("%s: %s", uiRu("Замки", "Latches"), uiRu("12 титановых захватов", "12 Active Titanium Hooks"));
      ImGui::Text("%s: %s", uiRu("Герметичность", "Hermetic Seal"), uiRu("0.00 Па/мин [НОМИНАЛ]", "0.00 Pa/min [NOMINAL]"));
      ImGui::Text("%s: %s", uiRu("Дальномер", "Ranging"), uiRu("Лидар 0.12 м/с", "LIDAR Guided 0.12 m/s"));
    }
    ImGui::PopTextWrapPos();

    // 3. Текстуры PBR
    menuSection(m_headingFont, uiRu("PBR КАРТЫ (24-BIT BMP)", "PBR TEXTURE MAPS"));
    auto drawTexPill = [&](const char* name, unsigned int tex) {
      bool ok = (tex != 0);
      ImVec4 col = ok ? ImVec4(0.2f, 0.85f, 0.45f, 1.0f) : ImVec4(0.6f, 0.65f, 0.7f, 0.6f);
      ImGui::TextColored(col, "%s %s:", ok ? "[OK]" : "[--]", name);
      ImGui::SameLine();
      ImGui::TextColored(menuui::kTextDim, "%s", ok ? "OK" : uiRu("Отсутствует", "None"));
    };
    drawTexPill("Albedo", m_workshopModel.albedoTex());
    drawTexPill("Normal", m_workshopModel.normalTex());
    drawTexPill("Rough", m_workshopModel.roughTex());
    drawTexPill("Metal", m_workshopModel.metalTex());
    drawTexPill("Emiss", m_workshopModel.emissiveTex());


    // 4. Режимы шейдера
    menuSection(m_headingFont, uiRu("РЕЖИМ ШЕЙДЕРА", "SHADING MODE"));
    ImGui::RadioButton(uiRu("Реалистичные цвета", "Realistic colors"), &m_workshopRenderMode, 0);
    ImGui::RadioButton(uiRu("Серый макет без цветов", "Grey clay, no colors"), &m_workshopRenderMode, 1);
    ImGui::RadioButton(uiRu("Только рельеф (технический вид)", "Normals only (technical view)"),
                       &m_workshopRenderMode, 2);
    ImGui::RadioButton(uiRu("Только каркас", "Wireframe only"), &m_workshopRenderMode, 3);
    ImGui::Checkbox(uiRu("Каркас поверх (Wire Overlay)", "Wireframe Overlay"), &m_workshopWireframe);


    // 5. Ливрея флота и свечение
    menuSection(m_headingFont, uiRu("ЛИВРЕЯ ФЛОТА И СВЕЧЕНИЕ", "FLEET LIVERY & GLOW"));
    const char* liveryNames[5] = {
      uiRu("Заводская (Factory Spec)", "Factory Spec"),
      uiRu("NASA Classic (Белый / Графит)", "NASA Classic White/Black"),
      uiRu("Stealth Titanium (Титановый сплав)", "Stealth Titanium"),
      uiRu("Deep Blue Explorer (Кобальт)", "Deep Blue Explorer"),
      uiRu("Solar Gold (Золотистый оранж)", "Solar Gold Hazard")
    };
    ImGui::SetNextItemWidth(inspW - 24.0f);
    ImGui::Combo("##WorkshopLivery", &m_workshopLivery, liveryNames, 5);
    ImGui::SliderFloat(uiRu("Свечение", "Plasma Glow"), &m_workshopEmissiveScale, 0.2f, 3.0f, "%.1fx");


    // 6. Освещение и вращение
    menuSection(m_headingFont, uiRu("СТУДИЙНЫЙ СВЕТ И ПЬЕДЕСТАЛ", "STUDIO LIGHT & TURNTABLE"));
    ImGui::SliderFloat(uiRu("Азимут света", "Light Azimuth"), &m_workshopLightAngle, 0.0f, 360.0f, "%.0f°");
    ImGui::SliderFloat(uiRu("Яркость света", "Light Intensity"), &m_workshopLightIntensity, 0.5f, 3.0f, "%.1fx");
    ImGui::SliderFloat(uiRu("Скорость вращения", "Rotation Speed"), &m_workshopRotateSpeed, 0.0f, 60.0f, "%.0f°/s");


    // 7. Фон и разнесённый вид
    menuSection(m_headingFont, uiRu("ФОН И РАЗНЕСЁННЫЙ ВИД", "BACKDROP & EXPLODED VIEW"));
    ImGui::Text("%s:", uiRu("Окружение", "Backdrop"));
    if (ImGui::RadioButton(uiRu("Тёмная студия", "Dark Studio"), m_workshopBackdropMode == 0)) {
      m_workshopBackdropMode = 0;
      m_audio.playBlip();
    }
    if (ImGui::RadioButton(uiRu("Затемнение 85%", "Dimmed 85%"), m_workshopBackdropMode == 1)) {
      m_workshopBackdropMode = 1;
      m_audio.playBlip();
    }
    if (ImGui::RadioButton(uiRu("Космос", "Open Space"), m_workshopBackdropMode == 2)) {
      m_workshopBackdropMode = 2;
      m_audio.playBlip();
    }

    ImGui::SetNextItemWidth(std::max(80.0f, inspW - 120.0f));
    ImGui::SliderFloat(uiRu("Разнесение", "Explode Dist"), &m_workshopExplode, 0.0f, 2.0f, "%.2fx");
    ImGui::SameLine();
    const char* animText = m_workshopExplodeAnim ? uiRu("■ Стоп", "■ Stop") : uiRu("▶ Анимация", "▶ Anim");
    if (ImGui::Button(animText, ImVec2(80.0f, 0.0f))) {
      m_workshopExplodeAnim = !m_workshopExplodeAnim;
      m_audio.playBlip();
    }


    // 8. Описание и лор
    menuSection(m_headingFont, uiRu("ОПИСАНИЕ И НАЗНАЧЕНИЕ", "MISSION ROLE & LORE"));
    ImGui::TextWrapped("%s", uiRu(entry.descRu, entry.descEn));


  }
  ImGui::EndChild();
  ImGui::PopStyleColor(1);
}

void AppGL::drawPatchNotesModal() {
  if (!m_showPatchNotesModal) return;
  if (m_inMenu) {
    m_menuPage = 3;
    m_pageTransitionTimer = 0.0f;
    m_showPatchNotesModal = false;
    return;
  }
  ImGuiIO& io = ImGui::GetIO();
  ImGui::SetNextWindowSize(ImVec2(std::min(760.0f, io.DisplaySize.x * 0.92f),
                                   std::min(540.0f, io.DisplaySize.y * 0.92f)),
                           ImGuiCond_Appearing);
  ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
                          ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  const std::string modalTitle =
      std::string(uiRu("Примечания к выпуску v", "Release Notes v")) +
      kVersion + " [Production Release]###PatchNotes";
  if (ImGui::Begin(modalTitle.c_str(),
                   &m_showPatchNotesModal,
                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.97f, 1.0f),
                       "ASTRO-VOYAGER — %s v%s",
                       uiRu("ВЕРСИЯ", "VERSION"), kVersion);
    ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f),
                       "%s", uiRu("Чёрные дыры Керра, колонии, ремастеры кораблей и события глубокого космоса",
                                  "Kerr black holes, colonies, ship remasters and deep space events"));
    ImGui::Separator();
    ImGui::Spacing();

    if (ImGui::BeginTabBar("##PatchNotesTabs")) {
      if (ImGui::BeginTabItem(uiRu("Что нового (v5.1.17)", "What's New (v5.1.17)"))) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.35f, 0.90f, 1.0f, 1.0f),
                           "%s", uiRu("1. Вращающиеся чёрные дыры Керра и события глубокого космоса",
                                      "1. Kerr Rotating Black Holes & Deep Space Events"));
        ImGui::BulletText("%s", uiRu("Параметр спина, эргосфера, тень Бардина и увлечение систем отсчёта Лензе–Тирринга.",
                                     "Spin parameter, ergosphere, Bardeen shadow and Lense–Thirring frame dragging."));
        ImGui::BulletText("%s", uiRu("Случайные встречи: сигналы SOS, блуждающие астероиды и зонды-реликты с радар-сканером.",
                                     "Emergent encounters: SOS signals, rogue asteroids and relic probes with a radar scanner."));

        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.35f, 0.90f, 1.0f, 1.0f),
                           "%s", uiRu("2. Кинематографичное главное меню",
                                      "2. Cinematic Main Menu"));
        ImGui::BulletText("%s", uiRu("Пять сцен отлёта от каждого фона меню и живой аккреционный диск при наведении на пункты.",
                                     "Five exit departure sequences, one per menu background, and a live accretion disk on hover."));
        ImGui::BulletText("%s", uiRu("Быстрые настройки громкости, чувствительности мыши и качества графики — на первом экране настроек.",
                                     "Quick volume, mouse sensitivity and graphics-quality controls on the first settings screen."));

        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.35f, 0.90f, 1.0f, 1.0f),
                           "%s", uiRu("3. Колонии: районы, посадка и энергосеть",
                                      "3. Colonies: Districts, Landing & Power Grid"));
        ImGui::BulletText("%s", uiRu("Девять функциональных районов поселения с дорогами к хабам и столичным центром.",
                                     "Nine functional settlement districts with hub roads and a capital civic anchor."));
        ImGui::BulletText("%s", uiRu("Здания стоят на локальной нормали поверхности; электросеть видна только вблизи.",
                                     "Buildings sit on the local surface normal; the power grid appears only up close."));

        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.35f, 0.90f, 1.0f, 1.0f),
                           "%s", uiRu("4. Ремастеры кораблей",
                                      "4. Ship Remasters"));
        ImGui::BulletText("%s", uiRu("Interstellar Ark: закрытый герметичный барабан, бронированный командный модуль, полые сопла.",
                                     "Interstellar Ark: closed pressure drum, armored command module, hollow engine bells."));
        ImGui::BulletText("%s", uiRu("Ring Ship: усиленные кольца варпа, бронированные обтекатели и ребристая корма.",
                                     "Ring Ship: reinforced warp rings, armored fairings and a ribbed stern cluster."));

        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.35f, 0.90f, 1.0f, 1.0f),
                           "%s", uiRu("5. Оптимизация ассетов",
                                      "5. Asset Optimization"));
        ImGui::BulletText("%s", uiRu("Пакет моделей сжат с 3,47 ГБ до ~228 МБ без потери качества; загрузчик моделей усилен валидацией.",
                                     "Model pack shrunk from 3.47 GB to ~228 MB without quality loss; model loader validation hardened."));
        ImGui::EndTabItem();
      }

      if (ImGui::BeginTabItem(uiRu("Хронология (v4.5 - v4.7)", "History (v4.5 - v4.7)"))) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.35f, 0.90f, 1.0f, 1.0f), "v4.7.0 — %s",
                           uiRu("Экстремальные релятивистские явления", "Extreme Relativistic Phenomena"));
        ImGui::BulletText("%s", uiRu("Приливное разрушение звезды черной дырой (AT2019qiz TDE) с дебрис-диском и аккреционной вспышкой.",
                                     "Tidal Disruption Event (AT2019qiz TDE) with stellar debris stream and relativistic accretion flare."));
        ImGui::BulletText("%s", uiRu("Звездные ясли «Столпы Творения» (M16) с ионизационными фронтами и глобулами EGGs.",
                                     "Stellar nursery «Pillars of Creation» (M16) with photo-evaporation fronts and evaporating gaseous globules."));
        ImGui::BulletText("%s", uiRu("Пульсарный ветер Крабовидной туманности с тороидальным магнитным полем и релятивистскими виспами.",
                                     "Crab Nebula Pulsar Wind Nebula with toroidal magnetic field and synchrotron wisps."));

        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.35f, 0.90f, 1.0f, 1.0f), "v4.6.0 — %s",
                           uiRu("Астрофизика сверхновых и радиопереговоры", "Astrophysics & Bridge Chatter"));
        ImGui::BulletText("%s", uiRu("Внегалактическая сверхновая SN 1987A в БМО с тройным люминесцентным кольцом и радиоактивным распадом.",
                                     "Extragalactic Supernova SN 1987A with triple circumstellar ring system and radioactive decay."));
        ImGui::BulletText("%s", uiRu("Килоновая GW170817: слияние двойной нейтронной звезды с радиоактивным синтезом тяжелых элементов r-процесса.",
                                     "Kilonova GW170817: binary neutron star merger with r-process nucleosynthesis lanthanide glow."));
        ImGui::BulletText("%s", uiRu("Сюжетные радиопереговоры экипажа на мостике при сближении с ключевыми космическими объектами.",
                                     "Narrative bridge communications and radio chatter on approaching major celestial destinations."));

        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.35f, 0.90f, 1.0f, 1.0f), "v4.5.0 — %s",
                           uiRu("Романтическая линия и диалоги", "Story Romance & Dialogues"));
        ImGui::BulletText("%s", uiRu("Романтические диалоги и воспоминания Егорки в сюжетном журнале и слайдах.",
                                     "Romantic dialogues and Egorka's personal memories in the story journal and slides."));
        ImGui::EndTabItem();
      }

      if (ImGui::BeginTabItem(uiRu("План версий (Roadmap)", "Milestone Roadmap"))) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.35f, 1.0f), "%s",
                           uiRu("Жизненный цикл релизов Astro Voyager:", "Astro Voyager Release Lifecycle:"));
        ImGui::BulletText("v1.0 - v4.1: Pre-Alpha (%s)",
                          uiRu("Физика, чёрные дыры, Солнечная система, сюжетная кампания",
                               "Physics, black holes, Solar system, story campaign prototype"));
        ImGui::BulletText("v4.2 - v4.4: Alpha & Beta (%s)",
                          uiRu("3D-кокпит, PBR планет, атмосфера, режим кинорежиссёра, грав-волновой интерферометр",
                               "3D Cockpit, planetary PBR, atmosphere, cinematography, GW interferometer"));
        ImGui::BulletText("v4.5 - v4.7: Astrophysics Suite (%s)",
                          uiRu("Романтика, сверхновые, килоновые, TDE, Столпы Творения, пульсарный ветер",
                               "Romance, Supernova SN1987A, Kilonova GW170817, TDE, Pillars of Creation, Crab PWN"));
        ImGui::BulletText("v4.8.0: Science & Zettelkasten Release (%s)",
                          uiRu("Научные высадки, XRF-спектрометрия, граф Zettelkasten, 7 финалов",
                               "Planetary landings, XRF spectrometry, Zettelkasten graph, 7 endings"));
        ImGui::BulletText("v5.1 - v5.3: Release polish (%s)",
                          uiRu("Керр, районы колоний, ремастеры кораблей; подготовка первого релиза на игровые площадки",
                               "Kerr, colony districts, ship remasters; first store release in preparation"));
        ImGui::EndTabItem();
      }
      ImGui::EndTabBar();
    }

    ImGui::Spacing();
    ImGui::Separator();
    if (ImGui::Button(uiRu("Закрыть", "Close"), ImVec2(120.0f, 0.0f))) {
      m_showPatchNotesModal = false;
    }
  }
  ImGui::End();
}

}  // namespace astro
