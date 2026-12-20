#pragma once

#include <string>
#include <vector>

namespace astro {

// Expedition (v4.1.0): the story arc of the journey - a person on Earth
// dreams of space, the Sun is dying, the crew departs to find a new planet
// (intro slides in StorySlides). Chapters chain the existing stations:
// Earth (sol) -> orbital fleet (Dragon/Soyuz) -> Sgr A* -> M87* ->
// quasar 3C 273 -> cluster M13 -> finale. State persists to its own small
// file (expedition.json next to the game profiles) so the SaveGame schema
// stays pinned at v1.
struct ExpeditionChapter {
  std::string id;        // chapter key (for tests/logs)
  std::string station;   // target id; '|' separates alternative targets
  std::string titleRu;
  std::string titleEn;
  std::string goalRu;
  std::string goalEn;
  int slideIdx = -1;     // index into storyChapterSlides() shown on completion
};

const std::vector<ExpeditionChapter>& expeditionChapters();

// v4.1+ Adventure finale branch: 0 = decision pending, 1 = colony,
// 2 = far horizon, 3 = solar rebirth, 4 = loop transcendence, 5 = ark citadel,
// 6 = hyper-breakthrough (Egorka-6), 7 = fifth universe alliance (Arseny).
// Stored in expedition.json next to chapterIndex.
constexpr int kFinaleUnset = 0;
constexpr int kFinaleColony = 1;            // Mia Sato: New Home at M13
constexpr int kFinaleHorizon = 2;           // Mia Sato: Far Horizon
constexpr int kFinaleSolarRebirth = 3;      // Dr. Elena Rostova: Reignite the Sun
constexpr int kFinaleLoopTranscendence = 4;  // EgorKa: Sgr A* Singular Time Loop
constexpr int kFinaleArkCitadel = 5;        // Cmdr. Mark Hale: Orbital Ark Citadel
constexpr int kFinaleHyperBreakthrough = 6; // EgorKa-6: Shattered Temporal Loop & Multiverse Overclock
constexpr int kFinaleFifthAlliance = 7;     // Arseny «Executioner of False Hopes»: Fifth Universe Alliance
constexpr int kFinaleDignity = 8;           // EgorKa: Ascent of Dignity

std::string finaleTitleRu(int choice);
std::string finaleTitleEn(int choice);
std::string finaleGoalRu(int choice);
std::string finaleGoalEn(int choice);
std::string finaleSpeakerRu(int choice);
std::string finaleSpeakerEn(int choice);

class ExpeditionState {
 public:
  // Index of the current chapter ([0..chapters().size()]); reaching
  // chapters().size() means the story is finished.
  int chapterIndex = 0;
  // Highest unlocked chapter index to allow replaying earlier chapters.
  int maxUnlockedChapter = 0;
  bool introSeen = false;
  // 0 until the player picks an ending at the M13 finale.
  int finaleChoice = kFinaleUnset;
  int egorkaStance = 1;  // Dignity route stance: 0 supported, 1 ignored, 2 laughed
  // #323: мягкий дедлайн-метагейм — накопленное время текущей главы (сек).
  // Только информирует (трекер), штрафов нет; сброс при смене главы.
  double chapterElapsedSec = 0.0;

  void tickChapter(double dtSec);
  double chapterParSec() const;   // мягкий срок текущей главы, 0 = без срока
  bool chapterOverPar() const;

  void markVisited(const std::string& stationId);  // advances chapters
  void setChapter(int index);                      // jump to unlocked chapter
  int getMaxUnlocked() const;
  bool finished() const;
  const ExpeditionChapter* current() const;
  std::string statusRu() const;  // "Глава 2/5" label of the current stage
  std::string statusEn() const;
};

// Flat text serialization: version=3, chapterIndex=<int>, introSeen=<0|1>,
// finaleChoice=<0|1|2>, chapterElapsedSec=<float> - tolerant parser mirroring
// SaveGame style. Files without a version key are legacy (6-chapter) saves
// and are shifted by one; missing chapterElapsedSec defaults to 0.
std::string serializeExpedition(const ExpeditionState& st);
bool deserializeExpedition(const std::string& text, ExpeditionState& out);

std::string expeditionFilePathFor(const std::string& dir);

}  // namespace astro
