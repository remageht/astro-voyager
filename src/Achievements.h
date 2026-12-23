#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace astro {

struct AchievementState {
  std::vector<std::string> visited;  // unique ids of visited stations
  size_t routeSize = 0;              // m_route.size()
  double minBhDistance = 1e9;        // min distance from camera to center at BlackHole station
  bool exported = false;             // successful route export
  bool imported = false;             // successful route import
  bool capturedHorizon = false;      // PH: camera crossed rs*1.05 (event-horizon capture)
  size_t colonyCount = 0;            // v3.7.0: m_colonies.size()
  bool asteroidDodged = false;       // v3.7.0: lifetime successful debris dodge
  size_t maxColonyStage = 0;         // v5.0.x: colonyMaxStage() по всем мирам
  size_t computingTier = 0;          // #328: уровень вычислительной ветки (6 = квантовый)
};

std::vector<std::string> achievementsCheck(const AchievementState& s);
const char* achievementTitle(const std::string& id);
const char* achievementDescription(const std::string& id);
const std::vector<std::string>& allAchievementIds();

}  // namespace astro
