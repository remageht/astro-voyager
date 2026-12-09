# RELEASE — astro-voyager

Документ описывает состав официального релизного дистрибутива, правила исключения служебных файлов и шаги предрелизной верификации. Актуальная версия — 5.1.17 (синхронно в `VERSION`, `src/Version.h`, `CMakeLists.txt`).

## 1. Состав релизных артефактов CI (`.github/workflows/build.yml`)

CI собирает три платформы из одного тега. Windows даёт четыре артефакта:

```
astro-voyager-v<ver>-windows-x86_64.zip            # минимальный: exe + README + LICENSE + AV-нота + CHECKSUMS.txt
astro-voyager-v<ver>-windows-x86_64-portable.zip   # полный: exe + shaders/ + res/ (модели, текстуры, видео)
AstroVoyager-v<ver>-setup.exe                       # Inno Setup installer из того же staged payload
astro-voyager.exe                                   # отдельный exe для ручной сборки res/
```

- Минимальный zip — **не играбельный без ассетов**: 3D-модели не лежат в git (`*.obj` в `.gitignore`; игровой пак по факту — 81 `.obj` (~525 МБ; ещё 2 warp-эксперимента вне каталога упаковка отсекает) + 312 атласов). Атласы в паке — PNG: `tools/convert_bmp_to_png.py` конвертирует BMP один-в-один без потерь (2272,8 МБ → 146,9 МБ), загрузчик `ObjModel` предпочитает `.png`-соседа и падает обратно на `.bmp`; BMP остаются исходниками в dev-дереве пака, но в portable не упаковываются при наличии PNG. Итоговый portable по замеру — **714 МБ**. Пак публикуется один раз как asset релиза `astro-voyager-assets-v<ver>.zip`, CI подтягивает его шагом `packaging/fetch-assets.ps1` (fallback — пак последнего релиза; без пака сборка продолжается, модели опциональны — `ObjModel::load` это переживает).
- Portable zip собирается `packaging/build-portable.ps1` и содержит staged-дерево `exe + shaders/ + res/` — именно portable-архив (или installer с тем же payload) является дистрибутивом для игроков.
- macOS: `astro-voyager-macos-arm64.tar.gz` (exe + `shaders/` + `res/`). Linux: AppImage аналогично.
- Для релиза на игровые площадки (Steam и т.п.) деплой собирается из portable payload того же тега; asset-пак тега обязан существовать до публикации (см. §5).

## 2. Политика исключений (что строго НЕ входит в архив и git)

1. **Тяжёлые HDR-панорамы** (`res/textures/*.hdr`, `res/textures/*.exr`):
   - Не упаковываются в архив и не хранятся в git (`.gitignore`).
   - Приложение функционирует автономно благодаря процедурному cubemap звёздного поля и Галактики. Локальный HDR загружается только при ручном добавлении пользователем в `res/textures/starmap_2020_4k_gal.hdr`.
2. **Исходные библиотеки и зависимости** (`Dependencies/`, `src/vendor/`):
   - Исходники GLFW, GLEW, ImGui, GLM и stb_image используются только при локальной сборке и не включаются в релизный пакет.
3. **Промежуточные артефакты сборки** (`build/`, `build-gl/`, `*.obj`, `*.pdb`, `imgui.ini`, `/dist/`).

## 3. Регламент проверки перед релизом

Перед выпуском релиза выполняются следующие обязательные шаги валидации (все — из корня репозитория, конфигурация Release, дерево `build-gl/`):

### Шаг 1. Сборка и unit-тесты
```powershell
cmake --build build-gl --config Release
ctest --test-dir build-gl -C Release --output-on-failure
```
*Критерий:* 0 ошибок сборки; ctest 29/29 (локально допустим только санкционированный сбой `test_save` от песочницы ОС — CI зелёный).

### Шаг 2. Физические демо (контракт физики)
```powershell
.\build-gl\Release\astro-voyager.exe --demo-warp
.\build-gl\Release\astro-voyager.exe --demo-geodesic
.\build-gl\Release\astro-voyager.exe --demo-binet
.\build-gl\Release\astro-voyager.exe --demo-kerr
```
*Критерий:* каждое демо печатает `ALL PASS`.

### Шаг 3. Статические проверки репозитория
```powershell
powershell -ExecutionPolicy Bypass -File tests\test_static_checks.ps1
```
*Критерий:* `All checks passed.` (C++17, синхронизация каталогов JSON/C++, документация, шейдеры, отсутствие секретов, контракты меню/воркшопа).

### Шаг 4. Скриншотные референсы
```powershell
.\build-gl\Release\astro-voyager.exe --screenshot-all
```
*Критерий:* кадры `docs/screens/` побайтно совпадают с hollow-зеркалом (`av.refs` → `SAME`, без `EXTRA`; `REPO_ONLY` = витрины/шоукейсы, допустимо). Плановые визуальные изменения фиксируются только явным обновлением референсов в том же батче (дисциплина av-refs), случайно дрейф запрещён.

### Шаг 5. Визуальный проход меню
```powershell
# outDir обязательно в кавычках (пути с пробелами/кириллицей)
.\build-gl\Release\astro-voyager.exe --capture-menu "<outDir>"
.\build-gl\Release\astro-voyager.exe --capture-workshop "<outDir>"
```
*Критерий:* кадры меню/настроек/архива/воркшопа открыты глазами; переполнений текста, наездов плашек и пустых областей нет; exit code 0.

## 4. Двуязычные описания коммитов и релизов (EN + RU)

Описания — короткие и читаемые: буллеты вместо стен текста, без формул
(формулы живут в коде/docs, в описании — ссылка). Каждое описание —
на двух языках: сначала English, затем Russian.

### 4.1. Формат коммита
```
<type>(<scope>): short English subject (conventional commits)

EN: 2-4 bullet lines, plain words, what changed and why.
- bullet per user-visible change
- key numbers (gates, versions) as a last line if any

RU: то же самое по-русски, 2-4 строки буллетами.
- буллет на каждое видимое изменение
```
Пример:
```
feat(sol): Solar System station with detailed planets

EN: New "sol" station: Sun + 8 planets + Moon, Saturn rings,
asteroid belt, procedural surfaces, fly-to labels.
- Gates: ctest 3/3, static checks 100, doppler 3.29 PASS.

RU: Новая станция "sol": Солнце + 8 планет + Луна, кольца Сатурна,
пояс астероидов, процедурные поверхности, подписи при подлёте.
- Гейты: ctest 3/3, static checks 100, доплер 3.29 PASS.
```

### 4.2. Формат релиза (GitHub release notes + блок CHANGELOG.md)
```markdown
## What's new / Что нового
- EN bullet (one line per change)
- ...
- RU буллет (по строке на изменение)
- ...
Gates / Гейты: ctest 3/3, checks 100, doppler 3.29 PASS.
```
Заголовок релиза двуязычный: `vX.Y.Z — English title / Русский заголовок`.
Старые релизы (до v2.4.0 включительно) остаются как есть — формат
применяется начиная со следующего релиза.

### 4.3. Антивирусная гигиена релиза (v3.8.1)

Неподписанный exe периодически ловит 1-2 генерик-детекта на VirusTotal
(MaxSecure `Trojan.Malware.300983.susgen`, SecureAge `Malicious` — известные
FP-генераторы на мелких unsigned-бинарях). Чеклист:

1. Exe содержит иконку + VERSIONINFO (packaging/app.win.rc.in +
   packaging/app.ico, версия синхронизируется из project(... VERSION ...)) —
   не удалять, это заметно снижает генерик-срабатывания. Оконная иконка
   (панель задач / Alt-Tab) ставится в `src/Window.cpp`: на Windows — из
   ресурса exe (тот же app.ico), на Linux/macOS — из `res/icon.png`.
2. В windows zip входят `win-av-readme.txt` (EN-памятка) и `CHECKSUMS.txt`
   (SHA256 exe) — шаг Package в .github/workflows/build.yml.
3. При появлении новых детектов: подать false-positive заявки —
   готовые шаблоны (EN/RU) с актуальными SHA256 и чеклистом лежат в
   packaging/av-submissions/README.md (обновлять под каждый релиз);
   подавать через VirusTotal (кнопка "Report false positive") и напрямую
   вендорам среагировавших движков.
4. Опционально (блокирует почти все FP): подпись релиза код-сертификатом
   (Certum Open Source Developer — дёшево для опенсорса, или Azure
   Trusted Signing) и прикрепление SHA256SUMS к релизу. Пока сертификата
   нет — секция «Антивирус» в README объясняет пользователям проверку
   хэшей.

## 5. Чеклист первого релиза на игровую площадку (Steam и аналоги)

Статус — честный снапшот на 5.1.17; пункт считается закрытым только с доказательством (гейт/кадр/артефакт), а не по роадмапу.

- [ ] **Гейты зелёные на теге** (шаги 1–5 §3 пройдены на чистом чекауте тега, не на грязном дереве).
- [ ] **Asset-пак тега опубликован** (`astro-voyager-assets-v<ver>.zip` в GitHub release) и portable-zip из CI содержит модели + текстуры + видео; игра из распакованного portable запускается без сети и без исходников. Локально проверено полностью: `packaging/build-portable.ps1` в чистое место (714 МБ, 81 `.obj`, PNG-атласы, без BMP/glb/мёртвых warp-дублей) + `--version`/`--demo-geodesic` exit=0 + `--capture-workshop` из PNG-only дерева (кадры байт-в-байт совпали с dev-деревом). Осталось за владельцем: опубликовать asset-пак тега и проверить portable-zip именно из CI на чистом раннере.
- [ ] **Версии синхронизированы**: `VERSION` = `src/Version.h` = `CMakeLists.txt` = бейдж README; внутриигровые release-notes (страница «Что нового» и модалка) называют ту же версию, что и CHANGELOG.
- [ ] **Визуальный проход**: главное меню, настройки (быстрые: громкость/мышь/пресеты), архив, мастерская и первый полёт проверены на кадрах `--capture-menu`/`--capture-workshop` в RU и EN; известные наезды плашек/переполнения отсутствуют.
- [ ] **Скриншоты витрины актуальны**: `docs/screens/` и шоукейсы соответствуют текущему виду игры (refs-проход без EXTRA), кадры для страницы магазина сняты с финального билда.
- [ ] **Подпись exe**: код-сертификат (Certum/Azure Trusted Signing) настроен в CI-secrets ИЛИ принят остаточный риск FP с AV-памяткой в zip (§4.3).
- [ ] **Страница магазина**: описание RU/EN, системные требования (OpenGL 3.3, место под ~0,75 ГБ ассетов + exe), скриншоты и трейлер (видео-пролог/интро есть в `res/video/`), иконка.
- [ ] **Юридическое**: LICENSE (MIT) в корне и в zip; третьи материалы (шрифты Segoe UI/Georgia/Bahnschrift — системные Windows; HDR-панорамы в пак не входят) перечислены; лицензионная чистота asset-пака подтверждена.
- [ ] **Саппорт**: известные ограничения из README (нет полного Керра в метрике — только спин-эффекты шейдера; производительность на интегрированной графике) честно указаны на странице.
