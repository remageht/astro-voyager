#pragma once

#include <array>

namespace astro {

// === Computing branch (#327) ===
// Рядом с веткой развития колоний живёт вычислительная ветка: шесть
// поколений ЭВМ от лампового мейнфрейма до квантового компьютера. Каждое
// следующее поколение мощнее и заметно компактнее предыдущего, но требует
// больше науки (RP и сканов) и более развитой колонии (максимальная стадия
// любого мира). Бонусы уровня складываются с колонийными перками в точках
// начисления науки, пассивного RP и перезарядки варпа.
constexpr int kComputingTierCount = 6;

struct ComputingTier {
  const char* id;
  const char* nameRu;
  const char* nameEn;
  const char* descRu;
  const char* descEn;
  int costRP;                 // цена перехода с предыдущего уровня
  int requiredScans;          // гейт по числу открытий кодекса
  int requiredColonyStage;    // гейт по максимальной стадии любой колонии
  double computeTflops;       // эквивалентная производительность, TFLOPS
  float footprintM2;          // занимаемая площадь, м² (убывает с поколениями)
  float powerDrawKw;          // энергопотребление, кВт
  int scanBonusPercent;       // +%% RP за новые сканирования
  int passiveRpPerMin;        // пассивный доход, RP/мин
  float warpRechargeBoost;    // доля ускорения перезарядки варпа (0.02 = 2%)
};

const std::array<ComputingTier, kComputingTierCount>& computingTiers();
int computingTierClamped(int tier);  // 0..kComputingTierCount
const ComputingTier* computingTierInfo(int tier);  // уровни 1..6, иначе nullptr
const ComputingTier* computingNextTier(int tier);  // nullptr на максимальном уровне
int computingUpgradeCost(int tier);                // 0 на максимальном уровне
int computingScanBonusPercent(int tier);
int computingPassiveRpPerMin(int tier);
float computingWarpRechargeBoost(int tier);

enum class ComputingUpgradeResult {
  Success,
  Complete,
  NeedScans,
  NeedColonyStage,
  NeedPoints
};

// Покупка следующего уровня; при успехе списывает RP и поднимает tier на 1.
ComputingUpgradeResult advanceComputing(int& tier, int scannedCount,
                                        int maxColonyStage, int& researchPoints);

}  // namespace astro
