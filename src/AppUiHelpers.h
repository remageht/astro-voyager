#pragma once

#include "GLCompat.h"
#include <GLFW/glfw3.h>
#include <cctype>
#include <string>

namespace astro {
namespace detail {

// Shared power-down animation duration used by both main loop and menu shutdown drawing.
inline constexpr float kPowerDownSeconds = 1.30f;

// UTF-8 casefold для ASCII и кириллицы: побайтовый tolower ломает
// регистронезависимый поиск по-русски ("СОЮЗ" не находился по "союз").
inline std::string casefoldUtf8(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size();) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) {
      out.push_back(static_cast<char>(std::tolower(c)));
      ++i;
    } else if (c == 0xD0 && i + 1 < s.size()) {
      const unsigned char c2 = static_cast<unsigned char>(s[i + 1]);
      if (c2 >= 0x90 && c2 <= 0x9F) {          // А-Я (U+0410-042F) -> а-я
        out.push_back(static_cast<char>(0xD0));
        out.push_back(static_cast<char>(c2 + 0x20));
      } else if (c2 == 0x81) {                 // Ё (U+0401) -> ё (U+0451)
        out.push_back(static_cast<char>(0xD1));
        out.push_back(static_cast<char>(0x91));
      } else if (c2 >= 0x80 && c2 <= 0x8F) {   // Ѐ-Џ (U+0400-040F) -> ѐ-џ (U+0450-045F)
        out.push_back(static_cast<char>(0xD1));
        out.push_back(static_cast<char>(c2 + 0x10));
      } else {
        out.push_back(static_cast<char>(c));
        out.push_back(static_cast<char>(c2));
      }
      i += 2;
    } else {
      out.push_back(static_cast<char>(c));
      ++i;
    }
  }
  return out;
}

inline bool fuzzyMatch(const std::string& text, const std::string& query) {
  if (query.empty()) return true;
  const std::string foldedText = casefoldUtf8(text);
  const std::string foldedQuery = casefoldUtf8(query);
  size_t qIdx = 0;
  for (size_t tIdx = 0; tIdx < foldedText.size() && qIdx < foldedQuery.size(); ++tIdx) {
    if (foldedText[tIdx] == foldedQuery[qIdx]) {
      ++qIdx;
    }
  }
  return qIdx == foldedQuery.size();
}

// Human-readable key label for Controls page and keycap badges.
inline std::string keyNameForCode(int key) {
  const char* name = glfwGetKeyName(key, 0);
  if (name && name[0] != '\0') {
    std::string s(name);
    for (char& ch : s) {
      ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return s;
  }
  if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F25) {
    return "F" + std::to_string(key - GLFW_KEY_F1 + 1);
  }
  switch (key) {
    case GLFW_KEY_SPACE: return "Space";
    case GLFW_KEY_ENTER: return "Enter";
    case GLFW_KEY_TAB: return "Tab";
    case GLFW_KEY_LEFT_SHIFT: return "LShift";
    case GLFW_KEY_RIGHT_SHIFT: return "RShift";
    case GLFW_KEY_LEFT_CONTROL: return "LCtrl";
    case GLFW_KEY_RIGHT_CONTROL: return "RCtrl";
    case GLFW_KEY_LEFT_ALT: return "LAlt";
    case GLFW_KEY_RIGHT_ALT: return "RAlt";
    case GLFW_KEY_LEFT: return "Left";
    case GLFW_KEY_RIGHT: return "Right";
    case GLFW_KEY_UP: return "Up";
    case GLFW_KEY_DOWN: return "Down";
    case GLFW_KEY_DELETE: return "Del";
    case GLFW_KEY_ESCAPE: return "Esc";
    default: break;
  }
  return "Key " + std::to_string(key);
}

}  // namespace detail
}  // namespace astro
