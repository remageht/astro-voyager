#include "ComputingSystem.h"

#include <cmath>
#include <iostream>
#include <string>

using namespace astro;

namespace {
bool check(bool cond, const char* what) {
  if (!cond) std::cerr << "FAILED: " << what << '\n';
  return cond;
}
}  // namespace

int main() {
  std::cout << "[test_computing] Computing branch unit tests (#327)...\n";
  bool ok = true;

  // Test 1: шесть поколений, последнее — квантовый компьютер.
  {
    const auto& tiers = computingTiers();
    ok &= check(tiers.size() == static_cast<size_t>(kComputingTierCount),
                "expected 6 computing tiers");
    ok &= check(std::string(tiers.back().id) == "quantum_computer",
                "last tier must be the quantum computer");
    ok &= check(std::string(tiers.front().id) == "lamp_mainframe",
                "first tier must be the lamp mainframe");
    std::cout << "PASS: Test 1 tier count and endpoints\n";
  }

  // Test 2: прогрессия монотонна — мощность и бонусы растут, площадь падает,
  // цены и гейты не убывают.
  {
    const auto& tiers = computingTiers();
    for (size_t i = 1; i < tiers.size(); ++i) {
      const auto& a = tiers[i - 1];
      const auto& b = tiers[i];
      ok &= check(b.computeTflops > a.computeTflops, "compute power must grow");
      ok &= check(b.footprintM2 < a.footprintM2, "footprint must shrink");
      ok &= check(b.costRP > a.costRP, "cost must grow");
      ok &= check(b.requiredScans >= a.requiredScans, "scan gate must not drop");
      ok &= check(b.requiredColonyStage >= a.requiredColonyStage,
                  "colony stage gate must not drop");
      ok &= check(b.scanBonusPercent >= a.scanBonusPercent, "scan bonus must not drop");
      ok &= check(b.passiveRpPerMin >= a.passiveRpPerMin, "passive RP must not drop");
      ok &= check(b.warpRechargeBoost >= a.warpRechargeBoost, "warp boost must not drop");
    }
    std::cout << "PASS: Test 2 monotonic progression\n";
  }

  // Test 3: агрегаторы на нуле и на максимуме.
  {
    ok &= check(computingScanBonusPercent(0) == 0, "tier 0 scan bonus");
    ok &= check(computingPassiveRpPerMin(0) == 0, "tier 0 passive RP");
    ok &= check(computingWarpRechargeBoost(0) == 0.0f, "tier 0 warp boost");
    ok &= check(computingScanBonusPercent(kComputingTierCount) == 55,
                "quantum scan bonus");
    ok &= check(computingPassiveRpPerMin(kComputingTierCount) == 40,
                "quantum passive RP");
    ok &= check(std::fabs(computingWarpRechargeBoost(kComputingTierCount) - 0.18f) < 1e-6f,
                "quantum warp boost");
    ok &= check(computingTierInfo(0) == nullptr, "tier 0 has no info");
    ok &= check(computingTierInfo(kComputingTierCount) != nullptr, "max tier info");
    ok &= check(computingNextTier(kComputingTierCount) == nullptr, "no tier past max");
    ok &= check(computingUpgradeCost(kComputingTierCount) == 0, "max tier cost 0");
    std::cout << "PASS: Test 3 aggregators\n";
  }

  // Test 4: гейты покупки — сканы, стадия колонии, RP; списание точное.
  {
    int tier = 0;
    int rp = 1000;
    ok &= check(advanceComputing(tier, 0, 24, rp) == ComputingUpgradeResult::NeedScans,
                "gate: scans");
    ok &= check(tier == 0 && rp == 1000, "failed purchase must not mutate state");
    ok &= check(advanceComputing(tier, 99, 0, rp) ==
                    ComputingUpgradeResult::NeedColonyStage,
                "gate: colony stage");
    int poorRp = 10;
    ok &= check(advanceComputing(tier, 99, 24, poorRp) == ComputingUpgradeResult::NeedPoints,
                "gate: points");
    const int cost = computingUpgradeCost(0);
    ok &= check(advanceComputing(tier, 99, 24, rp) == ComputingUpgradeResult::Success,
                "purchase succeeds when all gates pass");
    ok &= check(tier == 1 && rp == 1000 - cost, "RP deducted exactly once");
    std::cout << "PASS: Test 4 purchase gates\n";
  }

  // Test 5: полный путь до квантового компьютера и Complete после него.
  {
    int tier = 0;
    int rp = 1000000;
    for (int i = 0; i < kComputingTierCount; ++i) {
      ok &= check(advanceComputing(tier, 999, 24, rp) == ComputingUpgradeResult::Success,
                  "sequential purchase");
    }
    ok &= check(tier == kComputingTierCount, "reached quantum tier");
    const int before = rp;
    ok &= check(advanceComputing(tier, 999, 24, rp) == ComputingUpgradeResult::Complete,
                "complete at max tier");
    ok &= check(rp == before, "complete must not charge RP");
    std::cout << "PASS: Test 5 full progression to quantum\n";
  }

  // Test 6: кламп битых значений (сейвы, ручные правки).
  {
    ok &= check(computingTierClamped(-5) == 0, "negative tier clamps to 0");
    ok &= check(computingTierClamped(999) == kComputingTierCount, "huge tier clamps to max");
    ok &= check(computingScanBonusPercent(-1) == 0, "negative tier bonus 0");
    ok &= check(computingScanBonusPercent(999) ==
                    computingTiers().back().scanBonusPercent,
                "huge tier bonus = max");
    int tier = 999;
    int rp = 1000;
    ok &= check(advanceComputing(tier, 999, 24, rp) == ComputingUpgradeResult::Complete,
                "huge tier is complete");
    std::cout << "PASS: Test 6 clamps\n";
  }

  if (!ok) {
    std::cerr << "[test_computing] SOME TESTS FAILED\n";
    return 1;
  }
  std::cout << "[test_computing] ALL 6 TESTS PASSED!\n";
  return 0;
}
