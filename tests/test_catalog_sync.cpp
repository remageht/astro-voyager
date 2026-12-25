// test_catalog_sync.cpp (#336, TDD): builtinCatalog() must match
// res/catalog.json exactly — same station id set, same type per station,
// unique ids, sane spawns — and the JSON version must match the VERSION
// file. This converts docs/CATALOG.md's phantom-roster drift (audit B3)
// into a build-time failure instead of a false static-check claim.
#include "Catalog.h"

#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>

using namespace astro;

#ifndef ASTRO_SOURCE_DIR
#define ASTRO_SOURCE_DIR "."
#endif
// NOTE: the source path contains spaces + Cyrillic, so it cannot travel via
// a compiler -D macro; CMake sets this test's WORKING_DIRECTORY instead.

namespace {
bool check(bool ok, const char* what) {
  if (!ok) std::cerr << "FAILED: " << what << '\n';
  return ok;
}
std::string readAll(const std::string& path) {
  std::ifstream in(path);
  if (!in) return {};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}
}  // namespace

int main() {
  std::cout << "[test_catalog_sync] Catalog <-> JSON sync tests (#336)...\n";
  bool ok = true;
  const std::string src = ASTRO_SOURCE_DIR;
  const std::string jsonText = readAll(src + "/res/catalog.json");
  ok &= check(!jsonText.empty(), "res/catalog.json readable");

  // Ordered id/type scan: entries are {"id": ..., "type": ..., ...}.
  std::map<std::string, std::string> jsonTypeById;
  {
    size_t pos = 0;
    std::string pendingId;
    while (true) {
      const size_t idPos = jsonText.find("\"id\"", pos);
      const size_t tyPos = jsonText.find("\"type\"", pos);
      if (idPos == std::string::npos && tyPos == std::string::npos) break;
      if (tyPos == std::string::npos || (idPos != std::string::npos && idPos < tyPos)) {
        const size_t c = jsonText.find(':', idPos);
        const size_t q1 = jsonText.find('"', c);
        const size_t q2 = jsonText.find('"', q1 + 1);
        if (q1 == std::string::npos || q2 == std::string::npos) break;
        pendingId = jsonText.substr(q1 + 1, q2 - q1 - 1);
        pos = q2 + 1;
      } else {
        const size_t c = jsonText.find(':', tyPos);
        const size_t q1 = jsonText.find('"', c);
        const size_t q2 = jsonText.find('"', q1 + 1);
        if (q1 == std::string::npos || q2 == std::string::npos) break;
        if (!pendingId.empty()) {
          jsonTypeById[pendingId] = jsonText.substr(q1 + 1, q2 - q1 - 1);
          pendingId.clear();
        }
        pos = q2 + 1;
      }
    }
  }

  const auto& cat = builtinCatalog();

  // Test 1: id sets are exactly equal (both directions).
  {
    std::set<std::string> codeIds, jsonIds;
    for (const auto& s : cat) codeIds.insert(s.id);
    for (const auto& kv : jsonTypeById) jsonIds.insert(kv.first);
    ok &= check(codeIds == jsonIds, "catalog id set == res/catalog.json id set");
    if (codeIds != jsonIds) {
      for (const auto& id : codeIds)
        if (!jsonIds.count(id)) std::cerr << "  only in code: " << id << '\n';
      for (const auto& id : jsonIds)
        if (!codeIds.count(id)) std::cerr << "  only in json: " << id << '\n';
    }
    std::cout << "PASS: Test 1 id set equality (" << codeIds.size()
              << " stations)\n";
  }

  // Test 2: per-station type strings match typeToString().
  {
    bool typesOk = true;
    for (const auto& s : cat) {
      auto it = jsonTypeById.find(s.id);
      if (it == jsonTypeById.end() || it->second != typeToString(s.type)) {
        typesOk = false;
        std::cerr << "  type mismatch: " << s.id << " code="
                  << typeToString(s.type) << " json="
                  << (it == jsonTypeById.end() ? std::string("<missing>")
                                               : it->second)
                  << '\n';
      }
    }
    ok &= check(typesOk, "per-station types match");
    std::cout << "PASS: Test 2 type strings match\n";
  }

  // Test 3: catalog hygiene — unique ids, positive spawns, findStation round-trip.
  {
    std::set<std::string> seen;
    bool sane = true;
    for (const auto& s : cat) {
      sane &= seen.insert(s.id).second;
      sane &= s.spawnDistanceRs > 0.0 && std::isfinite(s.spawnDistanceRs);
      sane &= !s.name.empty();
      const Station* f = findStation(s.id);
      sane &= f != nullptr && f->type == s.type;
    }
    ok &= check(sane, "unique ids, sane spawns, findStation round-trip");
    std::cout << "PASS: Test 3 catalog hygiene\n";
  }

  // Test 4: JSON "version" matches the VERSION file.
  {
    std::string ver;
    {
      const size_t p = jsonText.find("\"version\"");
      if (p != std::string::npos) {
        const size_t c = jsonText.find(':', p);
        const size_t q1 = jsonText.find('"', c);
        const size_t q2 = jsonText.find('"', q1 + 1);
        if (q1 != std::string::npos && q2 != std::string::npos)
          ver = jsonText.substr(q1 + 1, q2 - q1 - 1);
      }
    }
    std::string fileVer = readAll(src + "/VERSION");
    while (!fileVer.empty() &&
           (fileVer.back() == '\n' || fileVer.back() == '\r' ||
            fileVer.back() == ' ' || fileVer.back() == '\t'))
      fileVer.pop_back();
    ok &= check(!ver.empty() && ver == fileVer, "catalog.json version == VERSION file");
    std::cout << "PASS: Test 4 version sync (" << ver << ")\n";
  }

  if (!ok) {
    std::cerr << "[test_catalog_sync] SOME TESTS FAILED\n";
    return 1;
  }
  std::cout << "[test_catalog_sync] ALL 4 TESTS PASSED!\n";
  return 0;
}
