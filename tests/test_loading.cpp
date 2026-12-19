#include <cassert>
#include <cmath>
#include <iostream>

#include "LoadingScreen.h"

namespace {
bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }
}  // namespace

int main() {
  std::cout << "[test_loading] Starting LoadingScreen test suite..." << std::endl;

  astro::LoadingScreen ls;

  // 1. Initial State
  assert(!ls.isActive());
  assert(ls.phase() == astro::LoadingPhase::None);
  assert(near(ls.progress(), 0.0f));
  assert(!ls.justFinished());
  assert(!ls.wasSkipped());
  assert(!ls.skipRequested());
  assert(!ls.workComplete());
  assert(!ls.quote().empty());
  assert(!ls.quoteAuthor().empty());
  // Задачи вне фазы не добавляются.
  assert(ls.addTask("X") == -1);
  std::cout << "[test_loading] Initial state passed: Quote='" << ls.quote()
            << "' Author='" << ls.quoteAuthor() << "'" << std::endl;

  // 2. Cold Boot: прогресс только от реальных задач, не от таймера (#310)
  ls.startColdBoot();
  assert(ls.isActive());
  assert(ls.phase() == astro::LoadingPhase::ColdBoot);
  assert(near(ls.progress(), 0.0f));
  assert(!ls.justFinished());
  assert(ls.taskCount() == 3);
  assert(!ls.workComplete());

  // Долгий update без завершённой работы НЕ двигает прогресс и НЕ финиширует.
  ls.update(5.0f);
  assert(ls.isActive());
  assert(near(ls.progress(), 0.0f));

  // Частичная задача 0 (вес 1 из 5): 0.5 -> 10% общего прогресса.
  ls.setTaskProgress(0, 0.5f);
  assert(near(ls.progress(), 0.1f));
  ls.completeTask(0);
  assert(near(ls.progress(), 0.2f));
  assert(ls.taskDone(0));
  assert(!ls.taskDone(1));

  // skip() до готовности работы не завершает фазу, а ставит запрос.
  assert(!ls.skip());
  assert(ls.isActive());
  assert(ls.skipRequested());
  assert(!ls.wasSkipped());

  // Работа готова -> следующий update закрывает фазу как пропущенную.
  ls.completeTask(1);
  ls.completeTask(2);
  assert(ls.workComplete());
  assert(near(ls.progress(), 1.0f));
  ls.update(0.01f);
  assert(!ls.isActive());
  assert(ls.phase() == astro::LoadingPhase::None);
  assert(near(ls.progress(), 1.0f));
  assert(ls.justFinished());
  assert(ls.wasSkipped());

  // clearFinishedFlag сбрасывает только justFinished.
  ls.clearFinishedFlag();
  assert(!ls.justFinished());
  assert(ls.wasSkipped());
  std::cout << "[test_loading] Cold boot task-driven lifecycle passed." << std::endl;

  // 3. New Game Warp: skip после готовности работы финиширует сразу
  ls.startNewGameWarp("EXPLORE KERR L1 HORIZON");
  assert(ls.isActive());
  assert(ls.phase() == astro::LoadingPhase::NewGameWarp);
  assert(near(ls.progress(), 0.0f));
  assert(!ls.wasSkipped());  // сброшен новым стартом
  assert(!ls.skipRequested());
  assert(ls.taskCount() == 2);

  ls.update(10.0f);  // таймер сам по себе ничего не завершает
  assert(ls.isActive());
  assert(near(ls.progress(), 0.0f));

  ls.completeTask(0);  // вес 1 из 5
  assert(near(ls.progress(), 0.2f));
  assert(!ls.skip());  // работа ещё не готова целиком -> запрос, не финиш
  assert(ls.isActive());
  assert(ls.skipRequested());

  ls.completeWork();  // прогрев гейта выполнил оставшуюся работу
  assert(ls.workComplete());
  assert(near(ls.progress(), 1.0f));
  ls.update(0.0f);  // запрос пропуска закрывает фазу без холда
  assert(!ls.isActive());
  assert(ls.justFinished());
  assert(ls.wasSkipped());
  ls.clearFinishedFlag();
  std::cout << "[test_loading] New game warp and skip-request passed." << std::endl;

  // 4. Continue Warp: естественный финиш после холда 100%, без пропуска
  ls.startContinueWarp("STATION FREEDOM-7");
  assert(ls.isActive());
  assert(ls.phase() == astro::LoadingPhase::ContinueWarp);
  assert(!ls.justFinished());
  assert(!ls.wasSkipped());

  ls.completeWork();
  ls.update(astro::LoadingScreen::kFinishHoldSec * 0.5f);
  assert(ls.isActive());  // холд ещё не истёк
  ls.update(astro::LoadingScreen::kFinishHoldSec);
  assert(!ls.isActive());
  assert(ls.phase() == astro::LoadingPhase::None);
  assert(ls.justFinished());
  assert(!ls.wasSkipped());
  std::cout << "[test_loading] Continue warp lifecycle passed." << std::endl;

  // 5. Невалидные индексы задач безвредны; draw без ImGui не падает;
  //    skip на неактивной фазе — false.
  ls.setTaskProgress(99, 1.0f);
  ls.completeTask(-1);
  assert(!ls.taskDone(99));
  assert(!ls.skip());
  ls.startColdBoot();
  ls.draw(1920.0f, 1080.0f);
  assert(ls.isActive());
  assert(!ls.skip());  // работа не готова
  assert(ls.isActive());
  ls.completeWork();
  assert(ls.skip());  // готова -> мгновенный финиш с wasSkipped
  assert(!ls.isActive());
  assert(ls.wasSkipped());

  std::cout << "[test_loading] All LoadingScreen tests passed successfully!" << std::endl;
  return 0;
}
