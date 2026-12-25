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

# astro_add_test(name [GLM] [SOURCE_WD] extra_sources...) вЂ” #335 wave 2.
# Replaces the former triple registration per test (EXISTS block + if(TARGET)
# add_test + manual ASTRO_TEST_TARGETS entry): one call registers the test,
# applies warning flags, add_test, and appends to ASTRO_TEST_TARGETS for the
# /UNDEBUG loop at the end of this file. A missing tests/<name>.cpp is now a
# FATAL_ERROR instead of a silently shrunken suite; GLM-gated tests stay
# opt-in via GLM_AVAILABLE at the call site. ASTRO_TEST_TARGETS is
# accumulated here вЂ” do not hand-edit a list anywhere.
set(ASTRO_TEST_TARGETS "")
function(astro_add_test name)
  set(_extra "")
  set(_glm OFF)
  set(_source_wd OFF)
  set(_no_imgui OFF)
  foreach(_a IN LISTS ARGN)
    if(_a STREQUAL "GLM")
      set(_glm ON)
    elseif(_a STREQUAL "SOURCE_WD")
      set(_source_wd ON)
    elseif(_a STREQUAL "NO_IMGUI")
      set(_no_imgui ON)
    else()
      list(APPEND _extra "${_a}")
    endif()
  endforeach()
  if(NOT EXISTS "${CMAKE_SOURCE_DIR}/tests/${name}.cpp")
    message(FATAL_ERROR "astro_add_test(${name}): tests/${name}.cpp is missing")
  endif()
  add_executable(${name} tests/${name}.cpp ${_extra})
  target_include_directories(${name} PRIVATE "${CMAKE_SOURCE_DIR}/src")
  if(_no_imgui)
    target_compile_definitions(${name} PRIVATE ASTRO_NO_IMGUI)
  endif()
  if(_glm)
    if(EXISTS "${CMAKE_SOURCE_DIR}/src/vendor/glm")
      target_include_directories(${name} PRIVATE "${CMAKE_SOURCE_DIR}/src/vendor/glm")
    elseif(TARGET glm::glm)
      target_link_libraries(${name} PRIVATE glm::glm)
    else()
      message(WARNING "${name}: GLM requested but neither vendor glm nor glm::glm found")
    endif()
  endif()
  if(UNIX)
    target_link_libraries(${name} PRIVATE pthread dl m)
  endif()
  if(MSVC)
    target_compile_options(${name} PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
  add_test(NAME ${name} COMMAND ${name})
  if(_source_wd)
    set_tests_properties(${name} PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
  endif()
  set(ASTRO_TEST_TARGETS ${ASTRO_TEST_TARGETS} ${name} PARENT_SCOPE)
endfunction()
astro_add_test(test_interaction src/Interaction.cpp src/Catalog.cpp src/WarpJump.cpp)

astro_add_test(test_journey src/Journey.cpp)

astro_add_test(test_achievements src/Achievements.cpp)

astro_add_test(test_save src/SaveGame.cpp src/ColonySystem.cpp src/ComputingSystem.cpp src/PeopleSystem.cpp)

astro_add_test(test_story src/StoryJournal.cpp)

astro_add_test(test_expedition src/Expedition.cpp)

astro_add_test(test_rkf45 src/Geodesic.cpp)

astro_add_test(test_warp_geodesic src/WarpMetric.cpp src/WarpGeodesic.cpp src/Geodesic.cpp)

set(GLM_AVAILABLE FALSE)
if(EXISTS "${CMAKE_SOURCE_DIR}/src/vendor/glm")
  set(GLM_AVAILABLE TRUE)
else()
  find_package(glm QUIET)
  if(glm_FOUND OR TARGET glm::glm)
    set(GLM_AVAILABLE TRUE)
  endif()
endif()

if(GLM_AVAILABLE)
  astro_add_test(test_cockpit GLM src/CockpitController.cpp)
else()
  message(STATUS "test_cockpit skipped: GLM unavailable")
endif()

# Issue #159: устойчивость Kerr (сингулярность a = M) и аудио-регрессии.
astro_add_test(test_kerr src/Kerr.cpp)

astro_add_test(test_audio_voice src/audio/AudioEngine.cpp)

if(GLM_AVAILABLE)
  astro_add_test(test_planet_lod GLM src/audio/AudioEngine.cpp)
else()
  message(STATUS "test_planet_lod skipped: GLM unavailable")
endif()

astro_add_test(test_cinematography)

astro_add_test(test_science src/ScienceSystem.cpp)

astro_add_test(test_landing src/LandingSystem.cpp)

astro_add_test(test_zettelkasten src/Zettelkasten.cpp)

astro_add_test(test_epilogue src/EpilogueSystem.cpp src/Expedition.cpp src/Zettelkasten.cpp)

astro_add_test(test_benchmark src/BenchmarkSystem.cpp)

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











astro_add_test(test_atmosphere src/AtmosphereSystem.cpp)


astro_add_test(test_mission src/MissionSystem.cpp src/ScienceSystem.cpp src/Zettelkasten.cpp)


astro_add_test(test_space_events src/SpaceEventsSystem.cpp src/ScienceSystem.cpp src/Zettelkasten.cpp)


astro_add_test(test_gamepad src/GamepadSystem.cpp)


astro_add_test(test_loading NO_IMGUI src/LoadingScreen.cpp)


astro_add_test(test_firsthour src/FirstHour.cpp)


astro_add_test(test_colony src/ColonySystem.cpp)


# Вычислительная ветка ЭВМ (#327): таблица поколений и гейты покупки.
astro_add_test(test_computing src/ComputingSystem.cpp)


# TDD coverage wave (#336): pure-logic modules that had no ctest at all.
astro_add_test(test_binet src/Binet.cpp)

astro_add_test(test_solar src/SolarSystem.cpp)

astro_add_test(test_catalog_sync SOURCE_WD src/Catalog.cpp)

# Issue #ED: регрессионные тесты colony math + orbital assist (Types.h).
astro_add_test(test_colony_orbit src/ColonySystem.cpp)


# Issue #227: тесты MissionManager (accept/board/serialize).
astro_add_test(test_mission_contracts src/MissionSystem.cpp src/ScienceSystem.cpp src/Zettelkasten.cpp)


astro_add_test(test_people src/PeopleSystem.cpp src/ColonySystem.cpp src/ComputingSystem.cpp src/SaveGame.cpp)


if(GLM_AVAILABLE)
  astro_add_test(test_intro_cinematic GLM NO_IMGUI src/IntroCinematicDirector.cpp)
else()
  message(STATUS "test_intro_cinematic skipped: GLM unavailable")
endif()


astro_add_test(test_frame_sequence src/FrameSequencePlayer.cpp)


# Preserve assert() in tests even in Release configurations (Issue #187).
# MSVC passes /DNDEBUG by default in Release; /UNDEBUG undefines it.
# Clang/GCC use -UNDEBUG.
# ASTRO_TEST_TARGETS accumulated by astro_add_test() - see helper above.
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
