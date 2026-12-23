#include "ComputingSystem.h"

#include <algorithm>

namespace astro {

const std::array<ComputingTier, kComputingTierCount>& computingTiers() {
  static const std::array<ComputingTier, kComputingTierCount> tiers = {{
      {"lamp_mainframe", "Ламповый мейнфрейм «Гром-1»", "Lamp Mainframe «Grom-1»",
       "Зал стойки с тысячами радиоламп, пульт оператора и перфокарточный ввод: первая ЭВМ колонии считает баллистику и телеметрию за часы.",
       "A hall of valve racks, an operator console and punch-card input: the colony's first computer grinds ballistics and telemetry for hours.",
       50, 1, 1, 0.005, 180.0f, 150.0f, 5, 1, 0.02f},

      {"transistor_cvm", "Транзисторная ЦВМ «Весна»", "Transistor Computer «Vesna»",
       "Стойки на транзисторах вместо ламп: ЭВМ помещается в одном зале, считает в сотни раз быстрее и впервые ведёт живой баланс колонии.",
       "Transistor racks instead of valves: the machine fits one hall, runs hundreds of times faster and keeps the colony's live ledger.",
       150, 3, 3, 0.05, 28.0f, 45.0f, 10, 3, 0.04f},

      {"integrated_evm", "Интегральная ЭВМ «Вектор-ИС»", "Integrated Computer «Vektor-IS»",
       "Интегральные схемы сжимают машину до лабораторного стенда: моделирование недр планеты и магнитного динамо становится рутиной.",
       "Integrated circuits shrink the machine to a lab bench: planetary-interior and magnetic-dynamo modelling becomes routine.",
       350, 6, 7, 0.8, 5.0f, 12.0f, 18, 7, 0.07f},

      {"compact_orbital", "Компактная орбитальная ЭВМ «Орбита»", "Compact Orbital Computer «Orbita»",
       "СБИС поколения: бортовой компьютер размером с чемодан обрабатывает сканы прямо на орбите и держит навигационные эфемериды варпа.",
       "SoC generation: a suitcase-sized onboard computer processes scans in orbit and holds warp navigation ephemerides.",
       700, 10, 12, 12.0, 0.8f, 2.5f, 28, 14, 0.10f},

      {"neuro_cluster", "Распределённый нейрокластер «Неофрейм»", "Distributed Neurocluster «Neoframe»",
       "Роевой кластер нейроускорителей в одной стойке: колония моделирует климат, логистику и реликтовые сигнатуры в реальном времени.",
       "A swarm cluster of neuroaccelerators in a single rack: the colony models climate, logistics and relic signatures in real time.",
       1400, 14, 16, 180.0, 0.25f, 6.0f, 40, 25, 0.14f},

      {"quantum_computer", "Квантовый компьютер «Кубит»", "Quantum Computer «Kubit»",
       "Криогенно охлаждаемый квантовый процессор: тысячи кубитов перебирают недоступные классике пространства и уточняют саму метрику варпа.",
       "A cryogenically cooled quantum processor: thousands of qubits search spaces closed to classical machines and refine the warp metric itself.",
       2600, 18, 21, 10000.0, 0.08f, 25.0f, 55, 40, 0.18f},
  }};
  return tiers;
}

int computingTierClamped(int tier) {
  return std::clamp(tier, 0, kComputingTierCount);
}

const ComputingTier* computingTierInfo(int tier) {
  const int t = computingTierClamped(tier);
  if (t < 1) return nullptr;
  return &computingTiers()[static_cast<size_t>(t - 1)];
}

const ComputingTier* computingNextTier(int tier) {
  const int t = computingTierClamped(tier);
  if (t >= kComputingTierCount) return nullptr;
  return &computingTiers()[static_cast<size_t>(t)];
}

int computingUpgradeCost(int tier) {
  const ComputingTier* next = computingNextTier(tier);
  return next ? next->costRP : 0;
}

int computingScanBonusPercent(int tier) {
  const ComputingTier* info = computingTierInfo(tier);
  return info ? info->scanBonusPercent : 0;
}

int computingPassiveRpPerMin(int tier) {
  const ComputingTier* info = computingTierInfo(tier);
  return info ? info->passiveRpPerMin : 0;
}

float computingWarpRechargeBoost(int tier) {
  const ComputingTier* info = computingTierInfo(tier);
  return info ? info->warpRechargeBoost : 0.0f;
}

ComputingUpgradeResult advanceComputing(int& tier, int scannedCount,
                                        int maxColonyStage, int& researchPoints) {
  tier = computingTierClamped(tier);
  const ComputingTier* next = computingNextTier(tier);
  if (!next) return ComputingUpgradeResult::Complete;
  if (scannedCount < next->requiredScans) return ComputingUpgradeResult::NeedScans;
  if (maxColonyStage < next->requiredColonyStage)
    return ComputingUpgradeResult::NeedColonyStage;
  if (researchPoints < next->costRP) return ComputingUpgradeResult::NeedPoints;
  researchPoints -= next->costRP;
  ++tier;
  return ComputingUpgradeResult::Success;
}

}  // namespace astro
