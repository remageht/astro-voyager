#include <cassert>
#include <iostream>
#include <string>

#include "FirstHour.h"

using astro::FirstHourStep;
using astro::FirstHourTracker;

namespace {
int bit(FirstHourStep s) { return 1 << static_cast<int>(s); }
}  // namespace

int main() {
  std::cout << "[test_firsthour] Starting FirstHourTracker test suite..." << std::endl;

  FirstHourTracker fh;

  // 1. Fresh state: ничего не выполнено, текущий шаг — стыковка.
  assert(fh.mask() == 0);
  assert(fh.completedCount() == 0);
  assert(!fh.allDone());
  assert(fh.currentStep() == static_cast<int>(FirstHourStep::Dock));
  for (int i = 0; i < static_cast<int>(FirstHourStep::Count); ++i) {
    const auto step = static_cast<FirstHourStep>(i);
    assert(!fh.isDone(step));
    assert(std::string(FirstHourTracker::stepLabelRu(step)).size() > 0);
    assert(std::string(FirstHourTracker::stepLabelEn(step)).size() > 0);
    assert(std::string(FirstHourTracker::stepHintRu(step)).size() > 0);
    assert(std::string(FirstHourTracker::stepHintEn(step)).size() > 0);
  }
  assert(std::string(FirstHourTracker::stepLabelRu(FirstHourStep::Count)).empty());
  std::cout << "[test_firsthour] Fresh state passed." << std::endl;

  // 2. Шаги можно закрывать не по порядку; notify идемпотентен по событию.
  assert(fh.notify(FirstHourStep::Scan));
  assert(!fh.notify(FirstHourStep::Scan));  // уже было
  assert(fh.isDone(FirstHourStep::Scan));
  assert(fh.completedCount() == 1);
  assert(fh.currentStep() == static_cast<int>(FirstHourStep::Dock));
  assert(fh.mask() == bit(FirstHourStep::Scan));

  // Невалидный шаг безвреден.
  assert(!fh.notify(FirstHourStep::Count));
  assert(!fh.isDone(FirstHourStep::Count));
  std::cout << "[test_firsthour] Out-of-order notify passed." << std::endl;

  // 3. Все шаги -> allDone, текущего шага нет.
  assert(fh.notify(FirstHourStep::Dock));
  assert(fh.currentStep() == static_cast<int>(FirstHourStep::Upgrade));
  assert(fh.notify(FirstHourStep::Upgrade));
  assert(fh.notify(FirstHourStep::Warp));
  assert(!fh.allDone());
  assert(fh.notify(FirstHourStep::Colony));
  assert(fh.allDone());
  assert(fh.currentStep() == -1);
  assert(fh.completedCount() == 5);
  assert(fh.mask() == 31);
  std::cout << "[test_firsthour] Completion passed." << std::endl;

  // 4. setMask клампится в 0..31; reset обнуляет.
  fh.setMask(999);
  assert(fh.mask() == 31);
  fh.setMask(-7);
  assert(fh.mask() == 0);
  fh.setMask(bit(FirstHourStep::Dock) | bit(FirstHourStep::Warp));
  assert(fh.completedCount() == 2);
  fh.reset();
  assert(fh.mask() == 0);
  assert(fh.currentStep() == 0);
  std::cout << "[test_firsthour] Mask clamp/reset passed." << std::endl;

  // 5. Восстановление маски из легаси-прогресса (сейв без firstHourMask).
  assert(FirstHourTracker::inferLegacyMask(false, false, 1, false) == 0);
  assert(FirstHourTracker::inferLegacyMask(true, false, 1, false) ==
         bit(FirstHourStep::Scan));
  assert(FirstHourTracker::inferLegacyMask(false, true, 1, false) ==
         (bit(FirstHourStep::Dock) | bit(FirstHourStep::Upgrade)));
  assert(FirstHourTracker::inferLegacyMask(false, false, 4, false) ==
         bit(FirstHourStep::Warp));
  assert(FirstHourTracker::inferLegacyMask(false, false, 1, true) ==
         bit(FirstHourStep::Colony));
  assert(FirstHourTracker::inferLegacyMask(true, true, 3, true) == 31);
  std::cout << "[test_firsthour] Legacy inference passed." << std::endl;

  std::cout << "[test_firsthour] All FirstHourTracker tests passed successfully!" << std::endl;
  return 0;
}
