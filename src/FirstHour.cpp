#include "FirstHour.h"

#include <algorithm>

namespace astro {

namespace {
constexpr int kAllBits = (1 << static_cast<int>(FirstHourStep::Count)) - 1;
int bitOf(FirstHourStep step) { return 1 << static_cast<int>(step); }
}  // namespace

void FirstHourTracker::setMask(int mask) {
  m_mask = std::clamp(mask, 0, kAllBits);
}

bool FirstHourTracker::notify(FirstHourStep step) {
  if (!validStep(step)) return false;
  const int bit = bitOf(step);
  if (m_mask & bit) return false;
  m_mask |= bit;
  return true;
}

bool FirstHourTracker::isDone(FirstHourStep step) const {
  return validStep(step) && (m_mask & bitOf(step));
}

int FirstHourTracker::completedCount() const {
  int n = 0;
  for (int i = 0; i < static_cast<int>(FirstHourStep::Count); ++i) {
    if (m_mask & (1 << i)) ++n;
  }
  return n;
}

int FirstHourTracker::currentStep() const {
  for (int i = 0; i < static_cast<int>(FirstHourStep::Count); ++i) {
    if (!(m_mask & (1 << i))) return i;
  }
  return -1;
}

const char* FirstHourTracker::stepLabelRu(FirstHourStep step) {
  switch (step) {
    case FirstHourStep::Dock: return "Стыковка";
    case FirstHourStep::Scan: return "Скан спектрометром";
    case FirstHourStep::Upgrade: return "Апгрейд за RP";
    case FirstHourStep::Warp: return "Первый варп-прыжок";
    case FirstHourStep::Colony: return "Первая колония";
    default: return "";
  }
}

const char* FirstHourTracker::stepLabelEn(FirstHourStep step) {
  switch (step) {
    case FirstHourStep::Dock: return "Docking";
    case FirstHourStep::Scan: return "Spectrometer scan";
    case FirstHourStep::Upgrade: return "RP upgrade";
    case FirstHourStep::Warp: return "First warp jump";
    case FirstHourStep::Colony: return "First colony";
    default: return "";
  }
}

const char* FirstHourTracker::stepHintRu(FirstHourStep step) {
  switch (step) {
    case FirstHourStep::Dock:
      return "Подлететь к станции вплотную и нажать [E] — откроется верфь.";
    case FirstHourStep::Scan:
      return "Спектрометр [C]: занести объект в Кодекс — от +100 RP на апгрейды (больше с развитыми колониями).";
    case FirstHourStep::Upgrade:
      return "В верфи купить улучшение за RP: самое дешёвое стоит 150 RP (баланс — вверху вкладки); RP дают сканы и контракты.";
    case FirstHourStep::Warp:
      return "Варп-режим [X]: выбрать цель и нажать [Enter].";
    case FirstHourStep::Colony:
      return "Основать колонию у мира-кандидата (подробно — справка [F1]).";
    default: return "";
  }
}

const char* FirstHourTracker::stepHintEn(FirstHourStep step) {
  switch (step) {
    case FirstHourStep::Dock:
      return "Fly right up to a station and press [E] — the shipyard opens.";
    case FirstHourStep::Scan:
      return "Spectrometer [C]: log the object into the Codex — from +100 RP for upgrades (more with developed colonies).";
    case FirstHourStep::Upgrade:
      return "Buy an upgrade for RP at the shipyard: cheapest costs 150 RP (balance at the top of the tab); RP come from scans and contracts.";
    case FirstHourStep::Warp:
      return "Warp mode [X]: pick a target and press [Enter].";
    case FirstHourStep::Colony:
      return "Found a colony at a candidate world (see help [F1]).";
    default: return "";
  }
}

int FirstHourTracker::inferLegacyMask(bool anyScan, bool anyUpgrade,
                                      int visitedCount, bool anyColony) {
  int mask = 0;
  if (anyUpgrade) {
    mask |= bitOf(FirstHourStep::Dock) | bitOf(FirstHourStep::Upgrade);
  }
  if (anyScan) mask |= bitOf(FirstHourStep::Scan);
  if (visitedCount > 1) mask |= bitOf(FirstHourStep::Warp);
  if (anyColony) mask |= bitOf(FirstHourStep::Colony);
  return mask;
}

}  // namespace astro
