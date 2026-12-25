cmake_minimum_required(VERSION 3.16)
project(astro-voyager VERSION 5.1.17 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ASTROVOYAGER_ENABLE_GL "Build full OpenGL renderer (needs GLFW/GLEW/GLM/ImGui)" OFF)

add_executable(astro-voyager
  src/main.cpp
  src/Catalog.cpp
  src/Camera.cpp
  src/Geodesic.cpp
  src/Binet.cpp
  src/Kerr.cpp
  src/Interaction.cpp
  src/Constellation.cpp
  src/SolarSystem.cpp
  src/Journey.cpp
  src/Achievements.cpp
  src/Tour.cpp
  src/WarpMetric.cpp
  src/WarpGeodesic.cpp
  src/SaveGame.cpp  # === SaveGame === (v3.4.0): JSON-профиль, чистый C++17
  src/StoryJournal.cpp  # === StoryJournal === (v3.5.0): бортовой журнал, чистый C++17
  src/Expedition.cpp  # === Expedition === (v3.5.0): сюжетная арка, чистый C++17
  src/ColonySystem.cpp
  src/ComputingSystem.cpp  # === ComputingSystem === (#327): вычислительная ветка ЭВМ
  src/ScienceSystem.cpp  # === ScienceSystem === (v4.6.0): спектрометрия, кодекс и радиопереговоры
  src/LandingSystem.cpp  # === LandingSystem === (v4.7.0): посадка на планеты, шасси и отчёты
  src/Zettelkasten.cpp  # === Zettelkasten === (v4.8.0): Второй Мозг Егорки, граф мыслей и истинные концовки
  src/EpilogueSystem.cpp  # === EpilogueSystem === (v5.3.0): синематик и свиток хроники
  src/BenchmarkSystem.cpp  # === BenchmarkSystem === (Stage 4): перф-бенчмарк
  src/AtmosphereSystem.cpp  # === AtmosphereSystem === (Stage 5): вход в атмосферу
  src/MissionSystem.cpp  # === MissionSystem === (Stage 7 / Roadmap #5): процедурный генератор миссий
  src/SpaceEventsSystem.cpp  # === SpaceEventsSystem === (v5.2.0): события глубокого космоса
  src/GamepadSystem.cpp  # === GamepadSystem === (Stage 5 / Release 1.0): интеграция геймпадов и Steam Deck
  src/PeopleSystem.cpp   # === PeopleSystem === (v5.1.12): симуляция людей, колонистов и экипажа
  src/FrameSequencePlayer.cpp
)

target_include_directories(astro-voyager PRIVATE "${CMAKE_SOURCE_DIR}/src")

find_package(Threads REQUIRED)
target_link_libraries(astro-voyager PRIVATE Threads::Threads)

if(WIN32)
  target_link_libraries(astro-voyager PRIVATE ws2_32)
endif()

if(MSVC)
  # /utf-8: русские строковые литералы (кинотур/карточки/HUD) — и в исходниках,
  # и в рантайме строго UTF-8, иначе ImGui покажет "?" вместо кириллицы.
  target_compile_options(astro-voyager PRIVATE /W4 /permissive- /utf-8)
else()
  target_compile_options(astro-voyager PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_interaction.cpp")
  add_executable(test_interaction
    tests/test_interaction.cpp
    src/Interaction.cpp
    src/Catalog.cpp
    src/WarpJump.cpp
  )
  target_include_directories(test_interaction PRIVATE "${CMAKE_SOURCE_DIR}/src")

  if(MSVC)
    target_compile_options(test_interaction PRIVATE /W4 /permissive-)
  else()
    target_compile_options(test_interaction PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_journey.cpp")
  add_executable(test_journey
    tests/test_journey.cpp
    src/Journey.cpp
  )
  target_include_directories(test_journey PRIVATE "${CMAKE_SOURCE_DIR}/src")

  if(MSVC)
    target_compile_options(test_journey PRIVATE /W4 /permissive-)
  else()
    target_compile_options(test_journey PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_achievements.cpp")
  add_executable(test_achievements
    tests/test_achievements.cpp
    src/Achievements.cpp
  )
  target_include_directories(test_achievements PRIVATE "${CMAKE_SOURCE_DIR}/src")

  if(MSVC)
    target_compile_options(test_achievements PRIVATE /W4 /permissive-)
  else()
    target_compile_options(test_achievements PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_save.cpp")
  add_executable(test_save
    tests/test_save.cpp
    src/SaveGame.cpp
    src/ColonySystem.cpp
    src/ComputingSystem.cpp
    src/PeopleSystem.cpp
  )
  target_include_directories(test_save PRIVATE "${CMAKE_SOURCE_DIR}/src")

  if(MSVC)
    target_compile_options(test_save PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_save PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_story.cpp")
  add_executable(test_story
    tests/test_story.cpp
    src/StoryJournal.cpp
  )
  target_include_directories(test_story PRIVATE "${CMAKE_SOURCE_DIR}/src")

  if(MSVC)
    target_compile_options(test_story PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_story PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_expedition.cpp")
  add_executable(test_expedition
    tests/test_expedition.cpp
    src/Expedition.cpp
  )
  target_include_directories(test_expedition PRIVATE "${CMAKE_SOURCE_DIR}/src")

  if(MSVC)
    target_compile_options(test_expedition PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_expedition PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_rkf45.cpp")
  add_executable(test_rkf45
    tests/test_rkf45.cpp
    src/Geodesic.cpp
  )
  target_include_directories(test_rkf45 PRIVATE "${CMAKE_SOURCE_DIR}/src")

  if(MSVC)
    target_compile_options(test_rkf45 PRIVATE /W4 /permissive-)
  else()
    target_compile_options(test_rkf45 PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_warp_geodesic.cpp")
  add_executable(test_warp_geodesic
    tests/test_warp_geodesic.cpp
    src/WarpMetric.cpp
    src/WarpGeodesic.cpp
    src/Geodesic.cpp
  )
  target_include_directories(test_warp_geodesic PRIVATE "${CMAKE_SOURCE_DIR}/src")

  if(MSVC)
    target_compile_options(test_warp_geodesic PRIVATE /W4 /permissive-)
  else()
    target_compile_options(test_warp_geodesic PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

set(GLM_AVAILABLE FALSE)
if(EXISTS "${CMAKE_SOURCE_DIR}/src/vendor/glm")
  set(GLM_AVAILABLE TRUE)
else()
  find_package(glm QUIET)
  if(glm_FOUND OR TARGET glm::glm)
    set(GLM_AVAILABLE TRUE)
  endif()
endif()

if(GLM_AVAILABLE AND EXISTS "${CMAKE_SOURCE_DIR}/tests/test_cockpit.cpp")
  add_executable(test_cockpit
    tests/test_cockpit.cpp
    src/CockpitController.cpp
  )
  target_include_directories(test_cockpit PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(EXISTS "${CMAKE_SOURCE_DIR}/src/vendor/glm")
    target_include_directories(test_cockpit PRIVATE "${CMAKE_SOURCE_DIR}/src/vendor/glm")
  elseif(TARGET glm::glm)
    target_link_libraries(test_cockpit PRIVATE glm::glm)
  endif()

  if(MSVC)
    target_compile_options(test_cockpit PRIVATE /W4 /permissive-)
  else()
    target_compile_options(test_cockpit PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

# Issue #159: устойчивость Kerr (сингулярность a = M) и аудио-регрессии.
if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_kerr.cpp")
  add_executable(test_kerr
    tests/test_kerr.cpp
    src/Kerr.cpp
  )
  target_include_directories(test_kerr PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_kerr PRIVATE /W4 /permissive-)
  else()
    target_compile_options(test_kerr PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_audio_voice.cpp")
  add_executable(test_audio_voice
    tests/test_audio_voice.cpp
    src/audio/AudioEngine.cpp
  )
  target_include_directories(test_audio_voice PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(UNIX)
    target_link_libraries(test_audio_voice PRIVATE pthread dl m)
  endif()
  if(MSVC)
    target_compile_options(test_audio_voice PRIVATE /W4 /permissive-)
  else()
    target_compile_options(test_audio_voice PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(GLM_AVAILABLE AND EXISTS "${CMAKE_SOURCE_DIR}/tests/test_planet_lod.cpp")
  add_executable(test_planet_lod
    tests/test_planet_lod.cpp
    src/audio/AudioEngine.cpp
  )
  target_include_directories(test_planet_lod PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(EXISTS "${CMAKE_SOURCE_DIR}/src/vendor/glm")
    target_include_directories(test_planet_lod PRIVATE "${CMAKE_SOURCE_DIR}/src/vendor/glm")
  elseif(TARGET glm::glm)
    target_link_libraries(test_planet_lod PRIVATE glm::glm)
  endif()
  if(UNIX)
    target_link_libraries(test_planet_lod PRIVATE pthread dl m)
  endif()

  if(MSVC)
    target_compile_options(test_planet_lod PRIVATE /W4 /permissive-)
  else()
    target_compile_options(test_planet_lod PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_cinematography.cpp")
  add_executable(test_cinematography
    tests/test_cinematography.cpp
  )
  target_include_directories(test_cinematography PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_cinematography PRIVATE /W4 /permissive-)
  else()
    target_compile_options(test_cinematography PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_science.cpp")
  add_executable(test_science
    tests/test_science.cpp
    src/ScienceSystem.cpp
  )
  target_include_directories(test_science PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_science PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_science PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_landing.cpp")
  add_executable(test_landing
    tests/test_landing.cpp
    src/LandingSystem.cpp
  )
  target_include_directories(test_landing PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_landing PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_landing PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_zettelkasten.cpp")
  add_executable(test_zettelkasten
    tests/test_zettelkasten.cpp
    src/Zettelkasten.cpp
  )
  target_include_directories(test_zettelkasten PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_zettelkasten PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_zettelkasten PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_epilogue.cpp")
  add_executable(test_epilogue
    tests/test_epilogue.cpp
    src/EpilogueSystem.cpp
    src/Expedition.cpp
    src/Zettelkasten.cpp
  )
  target_include_directories(test_epilogue PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_epilogue PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_epilogue PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_benchmark.cpp")
  add_executable(test_benchmark
    tests/test_benchmark.cpp
    src/BenchmarkSystem.cpp
  )
  target_include_directories(test_benchmark PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_benchmark PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_benchmark PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(ASTROVOYAGER_ENABLE_GL)
  message(STATUS "GL renderer enabled (expects Dependencies/ + src/vendor/ locally)")
  target_compile_definitions(astro-voyager PRIVATE ASTROVOYAGER_ENABLE_GL=1)

  # GLFW
  if(EXISTS "${CMAKE_SOURCE_DIR}/Dependencies/GLFW/CMakeLists.txt")
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    if(UNIX AND NOT APPLE)
      # Linux distribution builds (AppImage) ship X11 only: the Wayland backend
      # would add libwayland/libdecor/libxkbcommon runtime dependencies that are
      # not present on X11-only hosts (XWayland covers Wayland desktops).
      set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
      set(GLFW_BUILD_X11 ON CACHE BOOL "" FORCE)
    endif()
    add_subdirectory(Dependencies/GLFW)
    target_link_libraries(astro-voyager PRIVATE glfw)
  else()
    find_package(glfw3 REQUIRED)
    target_link_libraries(astro-voyager PRIVATE glfw)
  endif()

  # GLM
  if(EXISTS "${CMAKE_SOURCE_DIR}/src/vendor/glm")
    target_include_directories(astro-voyager PRIVATE "${CMAKE_SOURCE_DIR}/src/vendor/glm")
  else()
    find_package(glm REQUIRED)
    target_link_libraries(astro-voyager PRIVATE glm::glm)
  endif()

  # GLEW & OpenGL
  if(WIN32)
    target_include_directories(astro-voyager PRIVATE "${CMAKE_SOURCE_DIR}/Dependencies/GLEW/include")
    target_link_libraries(astro-voyager PRIVATE
      "${CMAKE_SOURCE_DIR}/Dependencies/GLEW/lib/Release/x64/glew32s.lib"
      opengl32
      dwmapi
    )
    target_compile_definitions(astro-voyager PRIVATE GLEW_STATIC)
    if(MSVC)
      target_link_options(astro-voyager PRIVATE /NODEFAULTLIB:LIBCMT)
    endif()
  elseif(APPLE)
    # === macOS GL (v3.4.0) ===: системный OpenGL 3.3 core без GLEW —
    # функции линкуются из OpenGL.framework (src/GLCompat.h даёт no-op
    # glewInit, поэтому Window.cpp общий для всех платформ).
    # GLFW_INCLUDE_NONE: glfw3.h не подтягивает legacy gl.h рядом с gl3.h.
    # CoreAudio/AudioToolbox/CoreFoundation — для miniaudio, Cocoa/IOKit/
    # CoreVideo — для GLFW.
    find_package(OpenGL REQUIRED)
    target_compile_definitions(astro-voyager PRIVATE GLFW_INCLUDE_NONE)
    target_link_libraries(astro-voyager PRIVATE
      OpenGL::GL
      "-framework Cocoa"
      "-framework IOKit"
      "-framework CoreVideo"
      "-framework CoreFoundation"
      "-framework CoreAudio"
      "-framework AudioToolbox"
    )
  else()
    find_package(GLEW REQUIRED)
    find_package(OpenGL REQUIRED)
    target_link_libraries(astro-voyager PRIVATE GLEW::GLEW OpenGL::GL)
  endif()

  # ImGui and stb_image
  target_include_directories(astro-voyager PRIVATE
    "${CMAKE_SOURCE_DIR}/src/vendor"
    "${CMAKE_SOURCE_DIR}/src/vendor/imgui"
    "${CMAKE_SOURCE_DIR}/src/vendor/imgui/backends"
    "${CMAKE_SOURCE_DIR}/src/vendor/stb_image"
  )

  target_sources(astro-voyager PRIVATE
    src/Window.cpp
    src/Shader.cpp
    src/LaunchDiagnostics.cpp
    src/Mesh.cpp
    src/ObjModel.cpp
    src/Cubemap.cpp
    src/PostFX.cpp
    src/SceneManager.cpp
    src/SceneInit.cpp
    src/SceneRenderIntro.cpp
    src/SceneRenderSkySolar.cpp
    src/AppGL.cpp
    src/AppCapture.cpp
    src/AppFlightHud.cpp
    src/AppMenu.cpp
    src/AppShipyard.cpp
    src/AppZettelkasten.cpp
    src/LoadingScreen.cpp
    src/FirstHour.cpp  # === First Hour ===: онбординг-цепочка первых достижений, чистый C++17
    src/StorySlides.cpp  # === Expedition === (v3.5.0): слайды + вектор-арт
    src/WarpJump.cpp  # === WarpJump === (агент J: чистая логика катсцены)
    src/CockpitController.cpp  # === CockpitController === (v4.2.0): динамика кабины и HUD
    src/CockpitRenderer.cpp  # === CockpitRenderer === (v4.2.0): рендеринг 3D-кокпита и HUD
    src/IntroCinematicDirector.cpp  # === IntroCinematicDirector === (v5.2.0): 3D-интро
    src/vendor/imgui/imgui.cpp
    src/vendor/imgui/imgui_draw.cpp
    src/vendor/imgui/imgui_tables.cpp
    src/vendor/imgui/imgui_widgets.cpp
    src/vendor/imgui/backends/imgui_impl_glfw.cpp
    src/vendor/imgui/backends/imgui_impl_opengl3.cpp
  )

  # === Audio === (агент AU: процедурный звук только для GL-таргета).
  # Core-таргет (без GL) звук не тянет и собирается без аудио-кода.
  # miniaudio.h лежит в src/audio (НЕ в src/vendor — он в gitignore).
  # MINIAUDIO_IMPLEMENTATION ровно в одном .cpp (src/audio/AudioEngine.cpp).
  target_sources(astro-voyager PRIVATE src/audio/AudioEngine.cpp)
  target_include_directories(astro-voyager PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(UNIX)
    target_link_libraries(astro-voyager PRIVATE pthread dl m)
  endif()
  # === Audio === end

  # === Portable release (v3.6.0) ===: все shaders/*.vert|frag вшиваются в
  # бинарник на этапе configure (packaging/embed_shaders.cmake) — одиночный
  # astro-voyager.exe запускается «с коробки» без папки shaders/ рядом.
  # Shader::readFile сначала пробует диск (dev-режим), затем встроенную
  # таблицу. Генерация на каждом configure: правки шейдеров подхватываются
  # после любой переконфигурации.
  set(ASTRO_EMBED_CPP "${CMAKE_BINARY_DIR}/generated/EmbeddedShaders.cpp")
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DSHADER_DIR=${CMAKE_SOURCE_DIR}/shaders"
      "-DOUT=${ASTRO_EMBED_CPP}"
      -P "${CMAKE_SOURCE_DIR}/packaging/embed_shaders.cmake"
    RESULT_VARIABLE astro_embed_rc)
  if(NOT astro_embed_rc EQUAL 0)
    message(FATAL_ERROR "embed_shaders.cmake failed (rc=${astro_embed_rc})")
  endif()
  target_sources(astro-voyager PRIVATE "${ASTRO_EMBED_CPP}")

  # === AV hygiene (v3.8.1) ===: иконка + VERSIONINFO в exe. Генерик-эвристики
  # AV (VirusTotal 2/71 на v3.8.0) чаще помечают неподписанный exe без
  # метаданных; версия подставляется из project(... VERSION ...).
  if(WIN32 AND EXISTS "${CMAKE_SOURCE_DIR}/packaging/app.win.rc.in")
    # rc.exe — ANSI (не UTF-8): абсолютные пути с кириллицей пользовательской
    # папки валят его с rc 2. В ресурс пишем ASCII-путь ОТНОСИТЕЛЬНО каталога
    # generated/ (каталог рабочей копии компилятора ресурсов).
    set(AV_ICON_PATH "${CMAKE_SOURCE_DIR}/packaging/app.ico")
    file(RELATIVE_PATH AV_ICON_PATH "${CMAKE_BINARY_DIR}/generated"
         "${AV_ICON_PATH}")
    # v3.8.2: манифест (asInvoker + supportedOS Win7..Win11 + long paths)
    # вшивается ресурсом RT_MANIFEST: без него Windows считает exe legacy-
    # бинарником, и SmartScreen/эвристики AV относятся к неподписанной сборке
    # ещё подозрительнее.
    set(AV_MANIFEST_PATH "${CMAKE_SOURCE_DIR}/packaging/app.manifest")
    file(RELATIVE_PATH AV_MANIFEST_PATH "${CMAKE_BINARY_DIR}/generated"
         "${AV_MANIFEST_PATH}")
    configure_file(
      "${CMAKE_SOURCE_DIR}/packaging/app.win.rc.in"
      "${CMAKE_BINARY_DIR}/generated/app.win.rc"
      @ONLY)
    target_sources(astro-voyager PRIVATE "${CMAKE_BINARY_DIR}/generated/app.win.rc")
    if(MSVC)
      target_link_options(astro-voyager PRIVATE "/MANIFEST:NO")
    endif()
  endif()
endif()

# === Win32GUI === begin (агент UI): GL-приложение без консольного окна.
# При запуске двойным кликом больше нет пустой консоли. Только GL-таргет;
# core-таргет остаётся консольным. Точка входа main() сохраняется
# (MSVC /ENTRY:mainCRTStartup, MinGW -mwindows): CLI-флаги (--version,
# --demo-*, --screenshot-all) парсятся как раньше, файлы пишутся, код
# возврата в норме — без консоли stdout просто не виден. Опция
# ASTROVOYAGER_WIN32_GUI=OFF возвращает консоль для отладки.
option(ASTROVOYAGER_WIN32_GUI "Build GL app as Windows GUI without console" ON)
if(ASTROVOYAGER_ENABLE_GL AND WIN32 AND ASTROVOYAGER_WIN32_GUI)
  if(MSVC)
    target_link_options(astro-voyager PRIVATE "/SUBSYSTEM:WINDOWS" "/ENTRY:mainCRTStartup")
  else()
    target_link_options(astro-voyager PRIVATE "-mwindows")
  endif()
endif()
# === Win32GUI === end

enable_testing()
if(TARGET test_interaction)
  add_test(NAME test_interaction COMMAND test_interaction)
endif()
if(TARGET test_journey)
  add_test(NAME test_journey COMMAND test_journey)
endif()
if(TARGET test_achievements)
  add_test(NAME test_achievements COMMAND test_achievements)
endif()
if(TARGET test_save)
  add_test(NAME test_save COMMAND test_save)
endif()
if(TARGET test_story)
  add_test(NAME test_story COMMAND test_story)
endif()
if(TARGET test_expedition)
  add_test(NAME test_expedition COMMAND test_expedition)
endif()

if(TARGET test_warp_geodesic)
  add_test(NAME test_warp_geodesic COMMAND test_warp_geodesic)
endif()

if(TARGET test_rkf45)
  add_test(NAME test_rkf45 COMMAND test_rkf45)
endif()

if(TARGET test_cockpit)
  add_test(NAME test_cockpit COMMAND test_cockpit)
endif()
if(TARGET test_kerr)
  add_test(NAME test_kerr COMMAND test_kerr)
endif()
if(TARGET test_audio_voice)
  add_test(NAME test_audio_voice COMMAND test_audio_voice)
endif()

if(TARGET test_planet_lod)
  add_test(NAME test_planet_lod COMMAND test_planet_lod)
endif()

if(TARGET test_cinematography)
  add_test(NAME test_cinematography COMMAND test_cinematography)
endif()

if(TARGET test_science)
  add_test(NAME test_science COMMAND test_science)
endif()

if(TARGET test_landing)
  add_test(NAME test_landing COMMAND test_landing)
endif()

if(TARGET test_zettelkasten)
  add_test(NAME test_zettelkasten COMMAND test_zettelkasten)
endif()

if(TARGET test_epilogue)
  add_test(NAME test_epilogue COMMAND test_epilogue)
endif()

if(TARGET test_benchmark)
  add_test(NAME test_benchmark COMMAND test_benchmark)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_atmosphere.cpp")
  add_executable(test_atmosphere
    tests/test_atmosphere.cpp
    src/AtmosphereSystem.cpp
  )
  target_include_directories(test_atmosphere PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_atmosphere PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_atmosphere PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(TARGET test_atmosphere)
  add_test(NAME test_atmosphere COMMAND test_atmosphere)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_mission.cpp")
  add_executable(test_mission
    tests/test_mission.cpp
    src/MissionSystem.cpp
    src/ScienceSystem.cpp
    src/Zettelkasten.cpp
  )
  target_include_directories(test_mission PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_mission PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_mission PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(TARGET test_mission)
  add_test(NAME test_mission COMMAND test_mission)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_space_events.cpp")
  add_executable(test_space_events
    tests/test_space_events.cpp
    src/SpaceEventsSystem.cpp
    src/ScienceSystem.cpp
    src/Zettelkasten.cpp
  )
  target_include_directories(test_space_events PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_space_events PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_space_events PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(TARGET test_space_events)
  add_test(NAME test_space_events COMMAND test_space_events)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_gamepad.cpp")
  add_executable(test_gamepad
    tests/test_gamepad.cpp
    src/GamepadSystem.cpp
  )
  target_include_directories(test_gamepad PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_gamepad PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_gamepad PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(TARGET test_gamepad)
  add_test(NAME test_gamepad COMMAND test_gamepad)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_loading.cpp")
  add_executable(test_loading
    tests/test_loading.cpp
    src/LoadingScreen.cpp
  )
  target_include_directories(test_loading PRIVATE "${CMAKE_SOURCE_DIR}/src")
  target_compile_definitions(test_loading PRIVATE ASTRO_NO_IMGUI)
  if(MSVC)
    target_compile_options(test_loading PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_loading PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(TARGET test_loading)
  add_test(NAME test_loading COMMAND test_loading)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_firsthour.cpp")
  add_executable(test_firsthour
    tests/test_firsthour.cpp
    src/FirstHour.cpp
  )
  target_include_directories(test_firsthour PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_firsthour PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_firsthour PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(TARGET test_firsthour)
  add_test(NAME test_firsthour COMMAND test_firsthour)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_colony.cpp")
  add_executable(test_colony
    tests/test_colony.cpp
    src/ColonySystem.cpp
  )
  target_include_directories(test_colony PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_colony PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_colony PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(TARGET test_colony)
  add_test(NAME test_colony COMMAND test_colony)
endif()

# Вычислительная ветка ЭВМ (#327): таблица поколений и гейты покупки.
if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_computing.cpp")
  add_executable(test_computing
    tests/test_computing.cpp
    src/ComputingSystem.cpp
  )
  target_include_directories(test_computing PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_computing PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_computing PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(TARGET test_computing)
  add_test(NAME test_computing COMMAND test_computing)
endif()

# TDD coverage wave (#336): pure-logic modules that had no ctest at all.
if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_binet.cpp")
  add_executable(test_binet
    tests/test_binet.cpp
    src/Binet.cpp
  )
  target_include_directories(test_binet PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_binet PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_binet PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()
if(TARGET test_binet)
  add_test(NAME test_binet COMMAND test_binet)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_solar.cpp")
  add_executable(test_solar
    tests/test_solar.cpp
    src/SolarSystem.cpp
  )
  target_include_directories(test_solar PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_solar PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_solar PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()
if(TARGET test_solar)
  add_test(NAME test_solar COMMAND test_solar)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_catalog_sync.cpp")
  add_executable(test_catalog_sync
    tests/test_catalog_sync.cpp
    src/Catalog.cpp
  )
  target_include_directories(test_catalog_sync PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_catalog_sync PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_catalog_sync PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()
if(TARGET test_catalog_sync)
  add_test(NAME test_catalog_sync COMMAND test_catalog_sync)
  set_tests_properties(test_catalog_sync PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
endif()

# Issue #ED: регрессионные тесты colony math + orbital assist (Types.h).
if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_colony_orbit.cpp")
  add_executable(test_colony_orbit
    tests/test_colony_orbit.cpp
    src/ColonySystem.cpp
  )
  target_include_directories(test_colony_orbit PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_colony_orbit PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_colony_orbit PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(TARGET test_colony_orbit)
  add_test(NAME test_colony_orbit COMMAND test_colony_orbit)
endif()

# Issue #227: тесты MissionManager (accept/board/serialize).
if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_mission_contracts.cpp")
  add_executable(test_mission_contracts
    tests/test_mission_contracts.cpp
    src/MissionSystem.cpp
    src/ScienceSystem.cpp
    src/Zettelkasten.cpp
  )
  target_include_directories(test_mission_contracts PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_mission_contracts PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_mission_contracts PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(TARGET test_mission_contracts)
  add_test(NAME test_mission_contracts COMMAND test_mission_contracts)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_people.cpp")
  add_executable(test_people
    tests/test_people.cpp
    src/PeopleSystem.cpp
    src/ColonySystem.cpp
    src/ComputingSystem.cpp
    src/SaveGame.cpp
  )
  target_include_directories(test_people PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_people PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_people PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(TARGET test_people)
  add_test(NAME test_people COMMAND test_people)
endif()

if(GLM_AVAILABLE AND EXISTS "${CMAKE_SOURCE_DIR}/tests/test_intro_cinematic.cpp")
  add_executable(test_intro_cinematic
    tests/test_intro_cinematic.cpp
    src/IntroCinematicDirector.cpp
  )
  target_include_directories(test_intro_cinematic PRIVATE "${CMAKE_SOURCE_DIR}/src")
  target_compile_definitions(test_intro_cinematic PRIVATE ASTRO_NO_IMGUI)
  if(EXISTS "${CMAKE_SOURCE_DIR}/src/vendor/glm")
    target_include_directories(test_intro_cinematic PRIVATE "${CMAKE_SOURCE_DIR}/src/vendor/glm")
  elseif(TARGET glm::glm)
    target_link_libraries(test_intro_cinematic PRIVATE glm::glm)
  endif()
  if(MSVC)
    target_compile_options(test_intro_cinematic PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_intro_cinematic PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(TARGET test_intro_cinematic)
  add_test(NAME test_intro_cinematic COMMAND test_intro_cinematic)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_frame_sequence.cpp")
  add_executable(test_frame_sequence
    tests/test_frame_sequence.cpp
    src/FrameSequencePlayer.cpp
  )
  target_include_directories(test_frame_sequence PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(MSVC)
    target_compile_options(test_frame_sequence PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(test_frame_sequence PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

if(TARGET test_frame_sequence)
  add_test(NAME test_frame_sequence COMMAND test_frame_sequence)
endif()

# Preserve assert() in tests even in Release configurations (Issue #187).
# MSVC passes /DNDEBUG by default in Release; /UNDEBUG undefines it.
# Clang/GCC use -UNDEBUG.
set(ASTRO_TEST_TARGETS
  test_interaction
  test_journey
  test_achievements
  test_binet
  test_catalog_sync
  test_save
  test_story
  test_expedition
  test_rkf45
  test_warp_geodesic
  test_cockpit
  test_kerr
  test_audio_voice
  test_planet_lod
  test_cinematography
  test_science
  test_solar
  test_landing
  test_zettelkasten
  test_epilogue
  test_benchmark
  test_atmosphere
  test_mission
  test_mission_contracts
  test_space_events
  test_gamepad
  test_loading
  test_firsthour
  test_colony
  test_colony_orbit
  test_computing
  test_people
  test_intro_cinematic
  test_frame_sequence
)
foreach(t ${ASTRO_TEST_TARGETS})
  if(TARGET ${t})
    target_compile_options(${t} PRIVATE
      $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>
      $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>
    )
  endif()
endforeach()

# Runtime resources next to the binary (double-click launch support):
# the app loads shaders/ and res/ via relative paths, so they must sit
# beside the exe, not only in the source tree. Guarded: minimal source
# checkouts (e.g. the CLI-only docker build without shaders/) skip it.
if(EXISTS "${CMAKE_SOURCE_DIR}/shaders")
  add_custom_command(TARGET astro-voyager POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${CMAKE_SOURCE_DIR}/shaders" "$<TARGET_FILE_DIR:astro-voyager>/shaders"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${CMAKE_SOURCE_DIR}/res" "$<TARGET_FILE_DIR:astro-voyager>/res"
  )
endif()

# The root-level astro-voyager.exe is the double-click entry point, so it must
# track the freshly built target rather than whatever was last copied by hand.
# If the user is currently running the game, ignore lock and continue.
if(WIN32)
  add_custom_command(TARGET astro-voyager POST_BUILD
    COMMAND powershell -NoProfile -Command "try { Copy-Item -LiteralPath '$<TARGET_FILE:astro-voyager>' -Destination '${CMAKE_SOURCE_DIR}/astro-voyager.exe' -Force -ErrorAction Stop } catch { Write-Host 'Note: root astro-voyager.exe in use, skipping' }"
  )
endif()
