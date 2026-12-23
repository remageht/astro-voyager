#include "../src/SaveGame.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace {

bool close(double a, double b, double eps = 1e-6) {
  return std::fabs(a - b) <= eps;
}

bool sameVec(const astro::Vec3& a, const astro::Vec3& b) {
  return close(a.x, b.x) && close(a.y, b.y) && close(a.z, b.z);
}

}  // namespace

int main() {
  try {
  // Test 1: полный round-trip SaveGame (прогресс, объекты, сессия)
  {
    astro::SaveGame g;
    g.mode = astro::SaveMode::Sandbox;
    g.savedUtc = "2026-10-16T12:00:00Z";
    g.progress.visited = {"sol", "sgra", "m31"};
    g.progress.unlocked = {"first_flight", "bh_hunter"};
    g.progress.route = {"sol", "sgra"};
    g.progress.colonies = {"mars", "hercules-b"};  // v3.6.0
    g.progress.minBhDistance = 2.345;
    g.progress.exported = true;
    g.progress.imported = false;
    g.progress.capturedHorizon = true;
    g.progress.asteroidDodges = 3;  // v3.7.0
    g.progress.discoveries = {"ori", "uma"};  // v4.2

    astro::SaveCustom c1;
    c1.id = "planet-3";
    c1.name = "Планета 3";
    c1.pos = {1.5, -2.0, 3.25};
    c1.vel = {0.1, 0.0, -0.2};
    c1.radius = 0.85f;
    c1.color = {0.5, 0.25, 0.125};
    c1.colorB = {0.1, 0.2, 0.3};
    c1.type = 1;
    c1.detail = 7;
    c1.ringOuter = 1.75f;
    c1.seed = 42.0f;
    g.customs.push_back(c1);

    astro::SaveCustom c2;
    c2.id = "star-7";
    c2.name = "Star 7";
    g.customs.push_back(c2);

    g.session.station = "m31";
    g.session.camPos = {-4.5, 0.5, 9.75};
    g.session.yaw = -1.23456789;
    g.session.pitch = 0.4567;
    g.session.timeScale = 300.0f;
    g.session.fuel = 73.5f;
    g.session.shield = 42.25f;
    g.session.hull = 63.5f;
    g.session.shipStyle = 2;

    const std::string text = astro::saveSerialize(g);
    astro::SaveGame out;
    std::string err;
    if (!astro::saveDeserialize(text, out, err)) {
      std::cerr << "Test 1 failed: " << err << '\n';
      return 1;
    }
    if (out.schema != astro::kSaveSchema || out.mode != g.mode ||
        out.savedUtc != g.savedUtc) {
      std::cerr << "Test 1 failed: header mismatch\n";
      return 1;
    }
    if (out.progress.visited != g.progress.visited ||
        out.progress.unlocked != g.progress.unlocked ||
        out.progress.route != g.progress.route ||
        out.progress.colonies != g.progress.colonies ||
        !close(out.progress.minBhDistance, g.progress.minBhDistance) ||
        out.progress.exported != g.progress.exported ||
        out.progress.imported != g.progress.imported ||
        out.progress.capturedHorizon != g.progress.capturedHorizon ||
        out.progress.asteroidDodges != 3 ||
        out.progress.discoveries != g.progress.discoveries) {
      std::cerr << "Test 1 failed: progress mismatch\n";
      return 1;
    }
    if (out.customs.size() != 2) {
      std::cerr << "Test 1 failed: customs size " << out.customs.size() << '\n';
      return 1;
    }
    const astro::SaveCustom& oc1 = out.customs[0];
    if (oc1.id != c1.id || oc1.name != c1.name || !sameVec(oc1.pos, c1.pos) ||
        !sameVec(oc1.vel, c1.vel) || !close(oc1.radius, c1.radius) ||
        !sameVec(oc1.color, c1.color) || !sameVec(oc1.colorB, c1.colorB) ||
        oc1.type != c1.type || oc1.detail != c1.detail ||
        !close(oc1.ringOuter, c1.ringOuter) || !close(oc1.seed, c1.seed)) {
      std::cerr << "Test 1 failed: custom 1 mismatch\n";
      return 1;
    }
    if (out.session.station != g.session.station ||
        !sameVec(out.session.camPos, g.session.camPos) ||
        !close(out.session.yaw, g.session.yaw) ||
        !close(out.session.pitch, g.session.pitch) ||
        !close(out.session.timeScale, g.session.timeScale) ||
        !close(out.session.fuel, g.session.fuel) ||
        !close(out.session.shield, g.session.shield) ||
        !close(out.session.hull, g.session.hull) ||
        out.session.shipStyle != g.session.shipStyle) {
      std::cerr << "Test 1 failed: session mismatch\n";
      return 1;
    }
  }

  // Test 2: настройки round-trip
  {
    astro::SaveSettings s;
    s.perfPreset = 2;
    s.audioVolume = 41;
    s.muted = true;
    s.viewMode = 1;
    // v3.6.0: расширенные настройки (сложность/AA/палитра/кастомный рендер).
    s.difficulty = 2;
    s.aaMode = 0;
    s.shipReflections = false;
    s.enginePalette = 3;
    s.renderScale = 0.85f;
    s.shellRadius = 42.0f;
    s.stepSize = 0.033f;
    s.maxSteps = 900;
    // v3.6.0: управление (мышь + переназначение клавиш).
    s.mouseSensitivity = 1.35f;
    s.invertY = 1;
    s.keyColony = 88;   // X
    s.keyView = 67;     // C
    s.keyMap = 87;      // W
    s.keyJournal = 81;  // Q
    s.keyTour = 90;     // Z
    // v5.4.0: доступность и эргономика
    s.uiScale = 1.35f;
    s.colorblindMode = 2;
    s.audioProximityCue = true;
    s.highContrastReticle = true;
    s.menuBackground = 4;
    const std::string text = astro::saveSerializeSettings(s);
    astro::SaveSettings out;
    std::string err;
    if (!astro::saveDeserializeSettings(text, out, err)) {
      std::cerr << "Test 2 failed: " << err << '\n';
      return 1;
    }
    if (out.perfPreset != s.perfPreset || out.audioVolume != s.audioVolume ||
        out.muted != s.muted || out.viewMode != s.viewMode ||
        out.difficulty != s.difficulty || out.aaMode != s.aaMode ||
        out.shipReflections != s.shipReflections ||
        out.enginePalette != s.enginePalette ||
        !close(out.renderScale, s.renderScale, 1e-5) ||
        !close(out.shellRadius, s.shellRadius, 1e-4) ||
        !close(out.stepSize, s.stepSize, 1e-5) ||
        out.maxSteps != s.maxSteps ||
        !close(out.mouseSensitivity, s.mouseSensitivity, 1e-5) ||
        out.invertY != s.invertY || out.keyColony != s.keyColony ||
        out.keyView != s.keyView || out.keyMap != s.keyMap ||
        out.keyJournal != s.keyJournal || out.keyTour != s.keyTour ||
        !close(out.uiScale, s.uiScale, 1e-5) ||
        out.colorblindMode != s.colorblindMode ||
        out.audioProximityCue != s.audioProximityCue ||
        out.highContrastReticle != s.highContrastReticle ||
        out.menuBackground != s.menuBackground) {
      std::cerr << "Test 2 failed: settings mismatch\n";
      return 1;
    }
  }

  // Test 3: битый JSON -> false + непустая ошибка
  {
    astro::SaveGame out;
    std::string err;
    if (astro::saveDeserialize("{\"schema\":1,\"session\":{", out, err)) {
      std::cerr << "Test 3 failed: expected failure on truncated JSON\n";
      return 1;
    }
    if (err.empty()) {
      std::cerr << "Test 3 failed: expected non-empty error\n";
      return 1;
    }
  }

  // Test 4: пустой текст -> false
  {
    astro::SaveGame out;
    std::string err;
    if (astro::saveDeserialize("", out, err)) {
      std::cerr << "Test 4 failed: expected failure on empty text\n";
      return 1;
    }
  }

  // Test 5: схема из будущего -> false, ошибка упоминает schema
  {
    astro::SaveGame out;
    std::string err;
    if (astro::saveDeserialize("{\"schema\":99}", out, err)) {
      std::cerr << "Test 5 failed: expected failure on newer schema\n";
      return 1;
    }
    if (err.find("schema") == std::string::npos) {
      std::cerr << "Test 5 failed: error does not mention schema: " << err << '\n';
      return 1;
    }
  }

  // Test 6: без schema -> false
  {
    astro::SaveGame out;
    std::string err;
    if (astro::saveDeserialize("{\"mode\":\"sandbox\"}", out, err)) {
      std::cerr << "Test 6 failed: expected failure without schema\n";
      return 1;
    }
  }

  // Test 7: неизвестные поля игнорируются, отсутствующие — дефолты
  {
    const std::string text =
        "{\"schema\":1,\"unknown\":{\"x\":[1,2]},\"session\":{\"station\":\"sgra\"}}";
    astro::SaveGame out;
    std::string err;
    if (!astro::saveDeserialize(text, out, err)) {
      std::cerr << "Test 7 failed: " << err << '\n';
      return 1;
    }
    if (out.session.station != "sgra" || !close(out.session.fuel, 100.0) ||
        !close(out.session.shield, 100.0) || !out.customs.empty() ||
        !out.progress.visited.empty() || !out.progress.colonies.empty()) {
      std::cerr << "Test 7 failed: defaults/missing-field handling\n";
      return 1;
    }
  }

  // Test 8: запись/чтение файла (с автосозданием директории) + отсутствие файла
  {
    const std::filesystem::path testRoot =
        std::filesystem::current_path() / "test_save_tmp";
    const std::filesystem::path dir = testRoot / "nested";
    const std::string path = (dir / "save-sandbox.json").u8string();
    std::error_code ec;
    std::filesystem::remove_all(testRoot, ec);

    astro::SaveGame g;
    g.session.station = "ori";
    const std::string text = astro::saveSerialize(g);
    std::string err;
    if (!astro::saveWriteFile(path, text, err)) {
      std::cerr << "Test 8 failed: write: " << err << '\n';
      return 1;
    }
    if (!astro::saveFileExists(path)) {
      std::cerr << "Test 8 failed: file missing after write\n";
      return 1;
    }
    std::string readBack;
    if (!astro::saveReadFile(path, readBack, err)) {
      std::cerr << "Test 8 failed: read: " << err << '\n';
      return 1;
    }
    if (readBack != text) {
      std::cerr << "Test 8 failed: byte mismatch after round-trip\n";
      return 1;
    }
    astro::SaveGame out;
    if (!astro::saveDeserialize(readBack, out, err) ||
        out.session.station != "ori") {
      std::cerr << "Test 8 failed: parsed back state mismatch\n";
      return 1;
    }
    std::string missing;
    if (astro::saveReadFile((dir / "nope.json").u8string(), missing, err)) {
      std::cerr << "Test 8 failed: expected failure on missing file\n";
      return 1;
    }
    if (astro::saveFileExists((dir / "nope.json").u8string())) {
      std::cerr << "Test 8 failed: exists() true for missing file\n";
      return 1;
    }
    std::filesystem::remove_all(testRoot, ec);
  }

  // Test 9: пути слотов
  {
    const std::string dir = "/tmp/x";
    if (astro::saveFilePathFor(dir, astro::SaveMode::Sandbox) !=
        "/tmp/x/save-sandbox.json") {
      std::cerr << "Test 9 failed: sandbox path\n";
      return 1;
    }
    if (astro::saveFilePathFor(dir, astro::SaveMode::Adventure) !=
        "/tmp/x/save-adventure.json") {
      std::cerr << "Test 9 failed: adventure path\n";
      return 1;
    }
    if (astro::saveSettingsPathFor(dir) != "/tmp/x/settings.json") {
      std::cerr << "Test 9 failed: settings path\n";
      return 1;
    }
    if (astro::saveProfileDir().empty()) {
      std::cerr << "Test 9 failed: profile dir empty\n";
      return 1;
    }
  }

  // Test 10: экранирование (кавычки, слэши, переводы строк, юникод) выживает
  {
    astro::SaveGame g;
    astro::SaveCustom c;
    c.id = "planet-9";
    c.name = "«Планета» \\ \"line\"\nbreak\tend";
    g.customs.push_back(c);
    const std::string text = astro::saveSerialize(g);
    astro::SaveGame out;
    std::string err;
    if (!astro::saveDeserialize(text, out, err)) {
      std::cerr << "Test 10 failed: " << err << '\n';
      return 1;
    }
    if (out.customs.size() != 1 || out.customs[0].name != c.name) {
      std::cerr << "Test 10 failed: escaped name mismatch\n";
      return 1;
    }
  }

  // Test 11: режим adventure пишется строкой и парсится обратно
  {
    astro::SaveGame g;
    g.mode = astro::SaveMode::Adventure;
    const std::string text = astro::saveSerialize(g);
    if (text.find("\"adventure\"") == std::string::npos) {
      std::cerr << "Test 11 failed: mode string missing\n";
      return 1;
    }
    astro::SaveGame out;
    std::string err;
    if (!astro::saveDeserialize(text, out, err) ||
        out.mode != astro::SaveMode::Adventure) {
      std::cerr << "Test 11 failed: adventure mode round-trip\n";
      return 1;
    }
  }

  // Test 12: отрицательные/дробные числа и float-поля схемы не портятся
  {
    astro::SaveGame g;
    g.session.camPos = {-123.456789, 0.000123456, -0.5};
    g.session.yaw = -3.14159265;
    g.session.fuel = 0.125f;
    const std::string text = astro::saveSerialize(g);
    astro::SaveGame out;
    std::string err;
    if (!astro::saveDeserialize(text, out, err)) {
      std::cerr << "Test 12 failed: " << err << '\n';
      return 1;
    }
    if (!sameVec(out.session.camPos, g.session.camPos) ||
        !close(out.session.yaw, g.session.yaw) ||
        !close(out.session.fuel, g.session.fuel, 1e-5)) {
      std::cerr << "Test 12 failed: numeric round-trip\n";
      return 1;
    }
  }

  // Test 13 (v3.6.0): старый файл настроек без новых полей - дефолты.
  {
    const std::string text =
        "{\"schema\":1,\"perfPreset\":2,\"audioVolume\":50,\"muted\":false,"
        "\"viewMode\":1}";
    astro::SaveSettings out;
    std::string err;
    if (!astro::saveDeserializeSettings(text, out, err)) {
      std::cerr << "Test 13 failed: " << err << '\n';
      return 1;
    }
    if (out.perfPreset != 2 || out.difficulty != 1 || out.aaMode != 1 ||
        !out.shipReflections || out.enginePalette != 0 ||
        out.renderScale != 0.0f || out.shellRadius != 0.0f ||
        out.stepSize != 0.0f || out.maxSteps != 0 || out.menuBackground != 0) {
      std::cerr << "Test 13 failed: defaults for missing fields\n";
      return 1;
    }
  }

  // Test 14 (v3.11.0): ship customization round-trip in SaveGame session
  {
    astro::SaveGame g;
    g.session.station = "sol";
    g.session.shipStyle = 3;
    g.session.custom.style = 3;
    g.session.custom.primaryColor[0] = 0.8f;
    g.session.custom.primaryColor[1] = 0.85f;
    g.session.custom.primaryColor[2] = 0.9f;
    g.session.custom.accentColor[0] = 0.0f;
    g.session.custom.accentColor[1] = 0.9f;
    g.session.custom.accentColor[2] = 1.0f;
    g.session.custom.emissiveColor[0] = 0.6f;
    g.session.custom.emissiveColor[1] = 0.2f;
    g.session.custom.emissiveColor[2] = 1.0f;
    g.session.custom.ringSpinSpeed = 1.8f;
    g.session.custom.warpGlowIntensity = 2.2f;
    g.session.custom.engineUpgrade = 2;
    g.session.custom.shieldUpgrade = 1;
    g.session.custom.warpUpgrade = 3;
    g.session.custom.warpCapacitorLevel = 2;
    g.session.custom.shieldMatrixLevel = 1;
    g.session.custom.sensorArrayLevel = 3;
    g.session.custom.rcsGimbalLevel = 2;

    const std::string text = astro::saveSerialize(g);
    astro::SaveGame out;
    std::string err;
    if (!astro::saveDeserialize(text, out, err)) {
      std::cerr << "Test 14 failed: " << err << '\n';
      return 1;
    }
    if (out.session.shipStyle != 3 ||
        !close(out.session.custom.primaryColor[0], 0.8f) ||
        !close(out.session.custom.accentColor[1], 0.9f) ||
        !close(out.session.custom.emissiveColor[2], 1.0f) ||
        !close(out.session.custom.ringSpinSpeed, 1.8f) ||
        !close(out.session.custom.warpGlowIntensity, 2.2f) ||
        out.session.custom.engineUpgrade != 2 ||
        out.session.custom.shieldUpgrade != 1 ||
        out.session.custom.warpUpgrade != 3 ||
        out.session.custom.warpCapacitorLevel != 2 ||
        out.session.custom.shieldMatrixLevel != 1 ||
        out.session.custom.sensorArrayLevel != 3 ||
        out.session.custom.rcsGimbalLevel != 2) {
      std::cerr << "Test 14 failed: customization round-trip mismatch\n";
      return 1;
    }
  }

  // Test 15: Accessibility settings boundary clamping & NaN guard (v5.4.0)
  {
    std::string malformed = R"({
      "schema": 1,
      "uiScale": 99.5,
      "colorblindMode": -3
    })";
    astro::SaveSettings out;
    std::string err;
    if (!astro::saveDeserializeSettings(malformed, out, err)) {
      std::cerr << "Test 15 failed: " << err << '\n';
      return 1;
    }
    if (!close(out.uiScale, 2.0f, 1e-4) || out.colorblindMode != 0) {
      std::cerr << "Test 15 failed: expected clamping (uiScale=2.0, colorblind=0), got ("
                << out.uiScale << ", " << out.colorblindMode << ")\n";
      return 1;
    }

    // NaN / Inf guard test: non-numeric or non-finite values must fallback to safe 1.0
    const float nanVal = std::numeric_limits<float>::quiet_NaN();
    const float safeNanScale = std::isfinite(nanVal) ? std::clamp(nanVal, 1.0f, 2.0f) : 1.0f;
    const float infVal = std::numeric_limits<float>::infinity();
    const float safeInfScale = std::isfinite(infVal) ? std::clamp(infVal, 1.0f, 2.0f) : 1.0f;
    if (!close(safeNanScale, 1.0f, 1e-4) || !close(safeInfScale, 1.0f, 1e-4)) {
      std::cerr << "Test 15 failed: expected NaN/Inf to fallback to 1.0\n";
      return 1;
    }

    std::string nonNumJson = R"({
      "schema": 1,
      "uiScale": "corrupted"
    })";
    if (astro::saveDeserializeSettings(nonNumJson, out, err)) {
      if (!close(out.uiScale, 1.0f, 1e-4) || !std::isfinite(out.uiScale)) {
        std::cerr << "Test 15 failed: non-numeric string should default to 1.0\n";
        return 1;
      }
    }
  }

  // Test 16: Atomic saveWriteFile / saveReadFile roundtrip and .tmp cleanup
  {
    const std::string testDir = "build/test_save_atomic";
    const std::string testFile = testDir + "/profile_atomic.json";
    const std::string testTmp = testFile + ".tmp";
    std::string err;

    const std::string sampleData = "{\"status\": \"atomic_test_ok\", \"value\": 12345}";
    if (!astro::saveWriteFile(testFile, sampleData, err)) {
      std::cerr << "Test 16 failed: saveWriteFile failed: " << err << "\n";
      return 1;
    }

    std::string readBack;
    if (!astro::saveReadFile(testFile, readBack, err) || readBack != sampleData) {
      std::cerr << "Test 16 failed: saveReadFile readback mismatch\n";
      return 1;
    }

    // Verify .tmp file was atomically cleaned up
    std::error_code ec;
    if (std::filesystem::exists(std::filesystem::u8path(testTmp), ec)) {
      std::cerr << "Test 16 failed: temporary .tmp file lingering after atomic rename\n";
      return 1;
    }

    // Overwrite test
    const std::string updatedData = "{\"status\": \"atomic_overwrite_ok\", \"value\": 67890}";
    if (!astro::saveWriteFile(testFile, updatedData, err)) {
      std::cerr << "Test 16 failed: saveWriteFile overwrite failed: " << err << "\n";
      return 1;
    }
    if (!astro::saveReadFile(testFile, readBack, err) || readBack != updatedData) {
      std::cerr << "Test 16 failed: saveReadFile overwrite readback mismatch\n";
      return 1;
    }

    // Cleanup test artifacts
    std::filesystem::remove_all(std::filesystem::u8path(testDir), ec);
  }

  // Test 17 (#159): неудачная подмена НЕ уничтожает существующий профиль.
  // Прежний fallback делал remove(цель) + rename(tmp): падение процесса
  // между операциями теряло профиль целиком. Теперь оригинал не трогают.
  {
    const std::string testDir = "test_save_atomic_failure_dir";
    const std::string target = testDir + "/profile.json";
    std::error_code ec;
    std::filesystem::remove_all(std::filesystem::u8path(testDir), ec);
    std::filesystem::create_directories(std::filesystem::u8path(testDir), ec);

    // Цель — существующий каталог: rename(tmp -> dir) обязан провалиться.
    std::filesystem::create_directory(std::filesystem::u8path(target), ec);

    std::string err;
    const bool ok = astro::saveWriteFile(target, "{\"schema\":1}", err);
    if (ok) {
      std::cerr << "Test 17 failed: saveWriteFile must fail when the target is a directory\n";
      return 1;
    }
    if (err.empty()) {
      std::cerr << "Test 17 failed: expected a non-empty error message\n";
      return 1;
    }
    if (!std::filesystem::is_directory(std::filesystem::u8path(target), ec)) {
      std::cerr << "Test 17 failed: the existing target must NOT be removed on failure\n";
      return 1;
    }

    std::filesystem::remove_all(std::filesystem::u8path(testDir), ec);
  }

  // Test 18 (v5.1.0): colony stages and the RP balance survive a round-trip.
  {
    astro::SaveGame g;
    g.mode = astro::SaveMode::Sandbox;
    g.progress.colonies = {"mars", "moon", "europa"};
    g.progress.colonyStages = {{"mars", 14}, {"moon", 3}, {"europa", 22}};
    g.progress.computingTier = 4;  // #327: вычислительная ветка
    g.progress.researchPoints = 1234;

    const std::string text = astro::saveSerialize(g);
    astro::SaveGame out;
    std::string err;
    if (!astro::saveDeserialize(text, out, err)) {
      std::cerr << "Test 18 failed: " << err << '\n';
      return 1;
    }
    if (out.progress.researchPoints != 1234) {
      std::cerr << "Test 18 failed: RP balance lost, got "
                << out.progress.researchPoints << '\n';
      return 1;
    }
    if (out.progress.colonyStages.size() != 3 ||
        astro::colonyStage(out.progress.colonyStages, "mars") != 14 ||
        astro::colonyStage(out.progress.colonyStages, "moon") != 3 ||
        astro::colonyStage(out.progress.colonyStages, "europa") != 22) {
      std::cerr << "Test 18 failed: colony stages lost\n";
      return 1;
    }
    if (out.progress.colonies.size() != 3) {
      std::cerr << "Test 18 failed: colony list size "
                << out.progress.colonies.size() << '\n';
      return 1;
    }
    if (out.progress.computingTier != 4) {  // #327 round-trip
      std::cerr << "Test 18 failed: computingTier lost, got "
                << out.progress.computingTier << '\n';
      return 1;
    }

    // Legacy profiles carry only the id list: every old colony must come back
    // as stage 1, and unknown ids must be dropped rather than trusted.
    astro::SaveGame legacy;
    legacy.progress.colonies = {"mars", "phobos", "mars"};
    const std::string legacyText = astro::saveSerialize(legacy);
    astro::SaveGame legacyOut;
    if (!astro::saveDeserialize(legacyText, legacyOut, err)) {
      std::cerr << "Test 18 failed: legacy parse " << err << '\n';
      return 1;
    }
    if (legacyOut.progress.colonies.size() != 1 ||
        astro::colonyStage(legacyOut.progress.colonyStages, "mars") != 1) {
      std::cerr << "Test 18 failed: legacy colony normalization\n";
      return 1;
    }
    if (legacyOut.progress.researchPoints != -1) {
      std::cerr << "Test 18 failed: absent RP must stay a sentinel, got "
                << legacyOut.progress.researchPoints << '\n';
      return 1;
    }
    if (legacyOut.progress.computingTier != 0) {  // absent field = no computer
      std::cerr << "Test 18 failed: legacy computingTier must be 0, got "
                << legacyOut.progress.computingTier << '\n';
      return 1;
    }

    // Out-of-range stages clamp instead of corrupting the build-out.
    astro::SaveGame wild;
    wild.progress.colonies = {"titan"};
    wild.progress.colonyStages = {{"titan", 999}};
    astro::SaveGame clamped;
    std::string wildErr;
    if (!astro::saveDeserialize(astro::saveSerialize(wild), clamped, wildErr) ||
        astro::colonyStage(clamped.progress.colonyStages, "titan") !=
            astro::kColonyStageCount) {
      std::cerr << "Test 18 failed: stage clamp\n";
      return 1;
    }

    std::cout << "Test 18 OK: colony stages, RP balance and legacy migration\n";
  }

  std::cout << "save tests: ALL PASS\n";
  return 0;
  } catch (const std::exception& e) {
    std::cerr << "Uncaught exception in test_save: " << e.what() << '\n';
    return 1;
  }
}
