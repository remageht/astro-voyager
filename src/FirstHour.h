#pragma once

// === First Hour === онбординг «Первый час»: цепочка из пяти первых
// достижений игрока — стыковка, скан, апгрейд за RP, варп-прыжок, колония.
// Состояние — битовая маска: каждый шаг отмечается notify() в момент, когда
// соответствующее РЕАЛЬНОЕ событие произошло в игре (стыковка завершена,
// объект занесён в Кодекс, улучшение куплено, прыжок прибыл, колония
// основана), а не по таймерам или визитам. Маска пишется в профиль
// (SaveProgress::firstHourMask), поэтому переживает перезапуски.
//
// Шаги НЕ обязаны идти по порядку: currentStep() — первый незавершённый
// в порядке цепочки (подсказка HUD), остальные могут закрываться вразнобой.

namespace astro {

enum class FirstHourStep : int {
  Dock = 0,    // первая завершённая стыковка (станция или исторический корабль)
  Scan = 1,    // первый объект, занесённый в Кодекс спектрометром (+100 RP)
  Upgrade = 2, // первое улучшение корабля, купленное за RP в верфи
  Warp = 3,    // первый завершённый варп-прыжок (прибытие катсцены прыжка)
  Colony = 4,  // первая основанная колония
  Count = 5
};

class FirstHourTracker {
 public:
  void reset() { m_mask = 0; }
  void setMask(int mask);
  int mask() const { return m_mask; }

  // Отметить шаг выполненным. Возвращает true, только если шаг был новым
  // (удобно сохранять профиль ровно один раз на событие).
  bool notify(FirstHourStep step);

  bool isDone(FirstHourStep step) const;
  int completedCount() const;
  bool allDone() const { return completedCount() == static_cast<int>(FirstHourStep::Count); }

  // Первый незавершённый шаг в порядке цепочки; -1, если всё выполнено.
  int currentStep() const;

  static bool validStep(FirstHourStep step) {
    return step >= FirstHourStep::Dock && step < FirstHourStep::Count;
  }
  static const char* stepLabelRu(FirstHourStep step);
  static const char* stepLabelEn(FirstHourStep step);
  static const char* stepHintRu(FirstHourStep step);
  static const char* stepHintEn(FirstHourStep step);

  // Восстановление маски для старых сейвов без firstHourMask (-1):
  // выводим шаги из уже сохранённого прогресса, чтобы ветераны не видели
  // чек-лист с нуля. Стыковка доказуема только апгрейдом (верфь доступна
  // после стыковки); скан — записями Кодекса; варп — второй станцией
  // в visited; колония — непустым списком колоний.
  static int inferLegacyMask(bool anyScan, bool anyUpgrade, int visitedCount,
                             bool anyColony);

 private:
  int m_mask = 0;  // биты 1<<step; валидный диапазон 0..31
};

}  // namespace astro
