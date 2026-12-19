#pragma once

#include <string>
#include <vector>

namespace astro {

enum class LoadingPhase : int {
  None = 0,
  ColdBoot = 1,
  NewGameWarp = 2,
  ContinueWarp = 3
};

// Честная загрузка (#310): прогресс не идёт по таймеру, а складывается из
// реальных задач (LoadingTask), которые код приложения завершает по мере
// выполнения работы. Фаза завершается только когда все задачи готовы
// (workComplete()); после этого — короткий холд 100% (kFinishHoldSec),
// который пропуск (skip) срезает мгновенно. skip() до готовности работы
// фазу НЕ завершает (реальная работа не отменяется), а ставит флаг запроса:
// как только работа готова, фаза закрывается с wasSkipped()=true.
class LoadingScreen {
 public:
  struct LoadingTask {
    std::string label;
    float weight = 1.0f;
    float progress = 0.0f;  // 0..1 внутри задачи
    bool done = false;
  };

  // Короткий показ 100% перед закрытием (не «прогресс», а только задержка
  // исчезновения уже готовой загрузки, чтобы экран не мигал одним кадром).
  static constexpr float kFinishHoldSec = 0.28f;

  LoadingScreen();

  void startColdBoot();
  void startNewGameWarp(const std::string& directive = "");
  void startContinueWarp(const std::string& destination = "");

  // --- Задачи (реальная работа приложения) ---
  int addTask(const std::string& label, float weight = 1.0f);
  void setTaskProgress(int index, float fraction);
  void completeTask(int index);
  void completeWork();  // завершает все задачи (например, после прогрева сцены)
  int taskCount() const { return static_cast<int>(m_tasks.size()); }
  bool taskDone(int index) const;
  bool workComplete() const;  // есть задачи и все они готовы

  void update(float dt);
  void draw(float screenW, float screenH);

  bool isActive() const { return m_phase != LoadingPhase::None; }
  LoadingPhase phase() const { return m_phase; }
  float progress() const { return m_progress; }

  // Пропуск показа загрузки. Если работа готова — закрывает фазу сразу;
  // иначе только запоминает запрос (фаза закроется по готовности работы).
  // Возвращает true, только если фаза завершилась этим вызовом.
  bool skip();
  bool wasSkipped() const { return m_wasSkipped; }
  bool skipRequested() const { return m_skipRequested; }

  bool justFinished() const { return m_justFinished; }
  // Сбрасывает только justFinished; wasSkipped живёт до следующего start*.
  void clearFinishedFlag() { m_justFinished = false; }

  const std::string& quote() const { return m_quote; }
  const std::string& quoteAuthor() const { return m_quoteAuthor; }

 private:
  LoadingPhase m_phase = LoadingPhase::None;
  float m_progress = 0.0f;
  float m_doneTimer = 0.0f;
  bool m_justFinished = false;
  bool m_wasSkipped = false;
  bool m_skipRequested = false;

  std::string m_title;
  std::string m_subtitle;
  std::string m_quote;
  std::string m_quoteAuthor;
  std::vector<LoadingTask> m_tasks;

  float m_reticleAngle = 0.0f;
  float m_pulseTimer = 0.0f;

  void pickRandomQuote();
  void beginPhase(LoadingPhase phase);
  void recomputeProgress();
  void finishPhase(bool skipped);
};

}  // namespace astro
