// Expedition (v3.5.0): story chain + persistence, pure C++17.
#include "Expedition.h"

#include <iostream>
#include <string>

using astro::ExpeditionState;
using astro::expeditionChapters;
using astro::expeditionFilePathFor;
using astro::serializeExpedition;
using astro::deserializeExpedition;

int main() {
  // Test 1: fresh state - chapter 0 open, wrong targets ignored.
  {
    ExpeditionState st;
    if (st.finished()) {
      std::cerr << "Test 1 failed: fresh state claims finished\n";
      return 1;
    }
    st.markVisited("sgra");
    st.markVisited("m13");
    if (st.chapterIndex != 0) {
      std::cerr << "Test 1 failed: wrong-target visits advanced chapter ("
                << st.chapterIndex << ")\n";
      return 1;
    }
  }

  // Test 2: the full chain sol > fleet > sgra > m87 > qso-3c273 > m13 finishes.
  {
    ExpeditionState st;
    st.markVisited("sol");
    st.markVisited("dock-dragon");
    st.markVisited("sgra");
    st.markVisited("m87");
    st.markVisited("qso-3c273");
    if (st.finished()) {
      std::cerr << "Test 2 failed: finished before m13\n";
      return 1;
    }
    st.markVisited("m13");
    if (!st.finished()) {
      std::cerr << "Test 2 failed: chain did not finish at m13\n";
      return 1;
    }
    if (st.current() == nullptr) {
      std::cerr << "Test 2 failed: finale card must remain visible\n";
      return 1;
    }
    st.markVisited("sgra");  // visits after finale are harmless
    if (!st.finished()) {
      std::cerr << "Test 2 failed: post-finale visits un-finished the arc\n";
      return 1;
    }
  }

  // Test 3: out-of-order visits do not skip chapters.
  {
    ExpeditionState st;
    st.markVisited("m87");
    if (st.chapterIndex != 0) {
      std::cerr << "Test 3 failed: m87 first should not advance\n";
      return 1;
    }
    st.markVisited("sol");
    if (st.chapterIndex != 1) {
      std::cerr << "Test 3 failed: sol visit must open the fleet chapter\n";
      return 1;
    }
    st.markVisited("sol");  // re-visit: no-op
    if (st.chapterIndex != 1) {
      std::cerr << "Test 3 failed: re-visit advanced chapter\n";
      return 1;
    }
    // Either historic ship completes the fleet interlude.
    st.markVisited("dock-soyuz");
    if (st.chapterIndex != 2) {
      std::cerr << "Test 3 failed: Soyuz dock must complete the fleet chapter\n";
      return 1;
    }
  }

  // Test 4: serialization round trip and range clamping.
  {
    ExpeditionState st;
    st.chapterIndex = 3;
    st.introSeen = true;
    st.finaleChoice = astro::kFinaleHorizon;
    ExpeditionState out;
    if (!deserializeExpedition(serializeExpedition(st), out) ||
        out.chapterIndex != 3 || !out.introSeen ||
        out.finaleChoice != astro::kFinaleHorizon) {
      std::cerr << "Test 4 failed: round trip lost state\n";
      return 1;
    }
    const std::string upper =
        serializeExpedition(st) +
        "chapterIndex=999999\nintroSeen=7\nfinaleChoice=99\n";
    ExpeditionState clamped;
    if (!deserializeExpedition(upper, clamped)) {
      std::cerr << "Test 4 failed: request clamped values rejected\n";
      return 1;
    }
    if (clamped.chapterIndex != 0) {
      std::cerr << "Test 4 failed: out-of-range index must clamp to 0, got "
                << clamped.chapterIndex << '\n';
      return 1;
    }
    if (clamped.finaleChoice != astro::kFinaleUnset) {
      std::cerr << "Test 4 failed: out-of-range finale choice must clamp to 0, got "
                << clamped.finaleChoice << '\n';
      return 1;
    }
  }

  // Test 5: garbage / empty file rejected, state untouched.
  {
    ExpeditionState st;
    ExpeditionState out;
    out.chapterIndex = 2;
    if (deserializeExpedition("garbage\r\n---\r\n", out)) {
      std::cerr << "Test 5 failed: garbage accepted\n";
      return 1;
    }
    if (out.chapterIndex != 2 || out.introSeen) {
      std::cerr << "Test 5 failed: rejected parse mutated the state\n";
      return 1;
    }
    (void)st;
  }

  // Test 6: catalog shape - 7 chapters, unique targets and slides.
  {
    const auto& chapters = expeditionChapters();
    if (chapters.size() != 7) {
      std::cerr << "Test 6 failed: expected 7 chapters, got " << chapters.size()
                << '\n';
      return 1;
    }
    std::string seen;
    size_t goals = 0;
    for (const auto& c : chapters) {
      if (!c.station.empty()) {
        if (seen.find("[" + c.station + "]") != std::string::npos) {
          std::cerr << "Test 6 failed: duplicate target " << c.station << '\n';
          return 1;
        }
        seen += "[" + c.station + "]";
        ++goals;
      }
      if (c.slideIdx < 0) {
        std::cerr << "Test 6 failed: chapter " << c.id << " lacks a slide\n";
        return 1;
      }
    }
    if (goals != 6) {
      std::cerr << "Test 6 failed: expected 6 station chapters, got " << goals
                << '\n';
      return 1;
    }
    // The fleet interlude accepts either historic ship.
    if (chapters[1].id != "fleet" ||
        chapters[1].station.find("dock-dragon") == std::string::npos ||
        chapters[1].station.find("dock-soyuz") == std::string::npos) {
      std::cerr << "Test 6 failed: fleet chapter targets are incomplete\n";
      return 1;
    }
  }

  // Test 7: status labels and file path.
  {
    ExpeditionState st;
    if (st.statusRu() != "Экспедиция: 1/7" || st.statusEn() != "Expedition: 1/7") {
      std::cerr << "Test 7 failed: unexpected status label\n";
      return 1;
    }
    st.markVisited("sol");
    if (st.statusRu() != "Экспедиция: 2/7") {
      std::cerr << "Test 7 failed: status did not advance: " << st.statusRu()
                << '\n';
      return 1;
    }
    st.markVisited("dock-dragon");
    st.markVisited("sgra");
    st.markVisited("m87");
    st.markVisited("qso-3c273");
    st.markVisited("m13");
    if (st.statusRu() != "Экспедиция: 7/7") {
      std::cerr << "Test 7 failed: finale label wrong: " << st.statusRu()
                << '\n';
      return 1;
    }
    if (expeditionFilePathFor("D/user").find("/expedition.json") ==
        std::string::npos) {
      std::cerr << "Test 7 failed: bad expedition file name\n";
      return 1;
    }
  }

  // Test 8: Adventure finale branch labels differ per ending.
  {
    const std::string colony = astro::finaleTitleRu(astro::kFinaleColony);
    const std::string horizon = astro::finaleTitleRu(astro::kFinaleHorizon);
    if (colony.empty() || horizon.empty() || colony == horizon) {
      std::cerr << "Test 8 failed: finale titles must differ\n";
      return 1;
    }
    if (astro::finaleGoalRu(astro::kFinaleColony) ==
        astro::finaleGoalRu(astro::kFinaleHorizon)) {
      std::cerr << "Test 8 failed: finale goals must differ\n";
      return 1;
    }
    if (astro::finaleTitleEn(astro::kFinaleColony) ==
        astro::finaleTitleEn(astro::kFinaleHorizon)) {
      std::cerr << "Test 8 failed: EN finale titles must differ\n";
      return 1;
    }
    // Legacy expedition.json (pre-4.1) has no finaleChoice: defaults to unset
    // and still reports the finished arc. v4.1 also shifts old chapter
    // numbering by one because the fleet interlude was inserted after Home.
    ExpeditionState legacy;
    if (!deserializeExpedition("chapterIndex=5\nintroSeen=1\n", legacy) ||
        legacy.chapterIndex != 6 ||
        legacy.finaleChoice != astro::kFinaleUnset || !legacy.finished()) {
      std::cerr << "Test 8 failed: legacy finished save must load unset\n";
      return 1;
    }
    ExpeditionState legacyMid;
    if (!deserializeExpedition("chapterIndex=4\nintroSeen=1\n", legacyMid) ||
        legacyMid.chapterIndex != 5 || legacyMid.finished()) {
      std::cerr << "Test 8 failed: legacy mid-story index was not shifted\n";
      return 1;
    }
    // The chosen ending survives a save/load cycle.
    legacy.finaleChoice = astro::kFinaleColony;
    ExpeditionState reloaded;
    if (!deserializeExpedition(serializeExpedition(legacy), reloaded) ||
        reloaded.finaleChoice != astro::kFinaleColony || !reloaded.finished()) {
      std::cerr << "Test 8 failed: chosen ending did not persist\n";
      return 1;
    }
  }

  // Test 9: 6 distinct endings, speaker attributions, and chapter selection.
  {
    const int endings[] = {
        astro::kFinaleColony,
        astro::kFinaleHorizon,
        astro::kFinaleSolarRebirth,
        astro::kFinaleLoopTranscendence,
        astro::kFinaleArkCitadel,
        astro::kFinaleHyperBreakthrough,
        astro::kFinaleFifthAlliance,
    };
    for (int e : endings) {
      if (astro::finaleTitleRu(e).empty() || astro::finaleTitleEn(e).empty()) {
        std::cerr << "Test 9 failed: empty title for ending " << e << "\n";
        return 1;
      }
      if (astro::finaleGoalRu(e).empty() || astro::finaleGoalEn(e).empty()) {
        std::cerr << "Test 9 failed: empty goal for ending " << e << "\n";
        return 1;
      }
      if (astro::finaleSpeakerRu(e).empty() || astro::finaleSpeakerEn(e).empty()) {
        std::cerr << "Test 9 failed: empty speaker for ending " << e << "\n";
        return 1;
      }
      ExpeditionState st;
      st.finaleChoice = e;
      st.chapterIndex = 6;
      ExpeditionState out;
      if (!deserializeExpedition(serializeExpedition(st), out) ||
          out.finaleChoice != e) {
        std::cerr << "Test 9 failed: roundtrip lost ending " << e << "\n";
        return 1;
      }
    }

    // Chapter jumping and max unlocked tracking:
    ExpeditionState nav;
    nav.markVisited("sol");          // chapter 0 -> 1
    nav.markVisited("dock-dragon");  // chapter 1 -> 2
    nav.markVisited("sgra");         // chapter 2 -> 3
    if (nav.getMaxUnlocked() < 3) {
      std::cerr << "Test 9 failed: maxUnlocked must be at least 3, got "
                << nav.getMaxUnlocked() << "\n";
      return 1;
    }
    nav.setChapter(1);  // Replay chapter 1
    if (nav.chapterIndex != 1) {
      std::cerr << "Test 9 failed: setChapter(1) failed to switch\n";
      return 1;
    }
    // Trying to jump beyond unlocked should not advance
    nav.setChapter(6);
    if (nav.chapterIndex == 6) {
      std::cerr << "Test 9 failed: setChapter allowed jumping beyond maxUnlocked\n";
      return 1;
    }
    nav.setChapter(3);  // jump back to frontier
    if (nav.chapterIndex != 3) {
      std::cerr << "Test 9 failed: setChapter(3) failed to return to frontier\n";
      return 1;
    }
  }

  // Test 10 (#323): soft chapter deadline - tick, par, reset on advance, persist.
  {
    ExpeditionState st;
    if (st.chapterParSec() <= 0.0 || st.chapterOverPar()) {
      std::cerr << "Test 10 failed: fresh chapter must have a par and not be over\n";
      return 1;
    }
    st.tickChapter(120.0);
    st.tickChapter(-5.0);  // negative dt ignored
    if (st.chapterElapsedSec != 120.0) {
      std::cerr << "Test 10 failed: tick did not accumulate: " << st.chapterElapsedSec
                << "\n";
      return 1;
    }
    st.tickChapter(1000.0);
    if (!st.chapterOverPar()) {
      std::cerr << "Test 10 failed: elapsed beyond par must flag over-par\n";
      return 1;
    }
    st.markVisited("sol");  // advance to fleet: timer resets for the new chapter
    if (st.chapterIndex != 1 || st.chapterElapsedSec != 0.0 || st.chapterOverPar()) {
      std::cerr << "Test 10 failed: advance must reset the chapter timer\n";
      return 1;
    }
    st.tickChapter(42.5);
    ExpeditionState reloaded;
    if (!deserializeExpedition(serializeExpedition(st), reloaded) ||
        reloaded.chapterElapsedSec != 42.5) {
      std::cerr << "Test 10 failed: chapter elapsed did not persist\n";
      return 1;
    }
    // Legacy file without the key defaults to zero elapsed.
    ExpeditionState legacy;
    if (!deserializeExpedition("version=2\nchapterIndex=1\nintroSeen=1\n", legacy) ||
        legacy.chapterElapsedSec != 0.0) {
      std::cerr << "Test 10 failed: legacy save must default elapsed to 0\n";
      return 1;
    }
    // Finale chapter has no par and never ticks over.
    ExpeditionState fin;
    fin.markVisited("sol");
    fin.markVisited("dock-dragon");
    fin.markVisited("sgra");
    fin.markVisited("m87");
    fin.markVisited("qso-3c273");
    fin.markVisited("m13");
    fin.tickChapter(99999.0);
    if (!fin.finished() || fin.chapterParSec() != 0.0 || fin.chapterOverPar() ||
        fin.chapterElapsedSec != 0.0) {
      std::cerr << "Test 10 failed: finale must not tick or flag over-par\n";
      return 1;
    }
  }

  std::cout << "test_expedition: ALL PASS\n";
  return 0;
}
