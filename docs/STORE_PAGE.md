# Черновик страницы магазина (Steam и аналоги)

Статус: текст и список кадров готовы на билде 5.1.17; трейлер и капча на 1080p+ — финальный проход перед публикацией (capture-сьют снимает 720p, для витрины кадры из `docs/screens/pub/` и шоукейсов выше разрешением).

## Capsule/витрина: предлагаемые кадры

- `docs/screens/pub/sgra.png` — Sgr A* с аккреционным диском (главный арт);
- `docs/screens/sol.png` — Солнечная система;
- `docs/screens/ship_ring.png` — кольцевной варп-крейсер;
- `vibe_videos/menu_v13/menu.png` — главное меню;
- `vibe_videos/workshop_v5/workshop_jumpgate_pbr.png` — мастерская моделей (PBR);
- трейлер: `res/video/intro/` + `res/video/entry/` (ролики интро/перехода; смонтировать 30–60 с нарезкой).

## Короткое описание (RU)

Физически честный космический симулятор: численное релятивистское линзирование чёрных дыр (RK4/RKF45, спин Керра, эргосфера), варп-привод Алькубьерре между реальными станциями (Sgr A*, квазар 3C 273, M13, туманности), сюжетная экспедиция с бортовым ИИ Егоркой, колонии, кодекс открытий и мастерская из 67 трёхмерных моделей.

## Short description (EN)

A physically faithful space simulator: numerical relativistic lensing of Schwarzschild and Kerr black holes (ergosphere, frame dragging), an Alcubierre warp drive between real stations (Sgr A*, quasar 3C 273, M13, nebulae), a story expedition with the onboard AI Egorka, colonies, a discovery codex and a workshop of 67 3D models.

## Длинное описание (RU, черновик)

**Astro Voyager** — экспедиция через релятивистскую Вселенную на корабле СМК-01 с бортовым интеллектом Егоркой.

- **Настоящая физика света**: лучи интегрируются по геодезическим в метрике Шварцшильда и Керра (RKF45) — тень горизонта, фотонные кольца, гравитационное красное смещение неба, увлечение систем отсчёта.
- **Варп Алькубьерре**: круиз на X, фактор 1–9 на [ ], прыжок Enter к цели экспедиции; топливо, сложность и конденсаторы влияют на цену прыжка.
- **Семь финалов человечества**: сюжетные главы от Солнечной системы до Гипердиска, бортовой журнал, кодекс открытий за спектрометр (C) и исследовательские очки на колонии и контракты.
- **Живой мир**: динамические события (SOS, болиды, зонды-реликты), колонии с районами и энергосетью, экипаж и торговля услугами станций.
- **Мастерская**: 67 моделей (флот, колонии, станции) с PBR-текстурами, студийным светом и разбором подсистем.
- **Голосовой борт**: Егорка-6, Миа Сато и Елена Ростова — реплики, радиостанция мостика и каталог голосов для прослушивания.

Управление: WASD + мышь, X — варп, Enter — прыжок, Tab — терминал, J — журнал, K — кодекс, F1 — справка. Полный список — в игре (F1) и Wiki.

## Long description (EN, draft)

**Astro Voyager** is an expedition across a relativistic universe aboard the SMK-01 with onboard AI Egorka.

- **Real light physics**: rays are integrated along geodesics in Schwarzschild and Kerr metrics (RKF45) — horizon shadow, photon rings, gravitational redshift of the sky, frame dragging.
- **Alcubierre warp drive**: cruise on X, factor 1–9 on [ ], jump with Enter to the expedition objective; fuel, difficulty and capacitors shape the jump cost.
- **Seven endings for humanity**: story chapters from the Solar System to the Hyperdisk, a captain's log, a discovery codex earned with the spectrometer (C) and research points spent on colonies and contracts.
- **A living world**: dynamic events (SOS signals, rogue asteroids, relic probes), colonies with districts and a power grid, crew and station services.
- **Workshop**: 67 models (fleet, colonies, stations) with PBR textures, studio lighting and subsystem inspection.
- **A voiced bridge**: Egorka-6, Mia Sato and Elena Rostova — voice lines, bridge radio and a voice catalog to preview them.

Controls: WASD + mouse, X warp, Enter jump, Tab terminal, J journal, K codex, F1 help. Full list in-game (F1) and on the Wiki.

## Системные требования (честно, по факту билда 5.1.17)

- ОС: Windows 10/11 64-bit (Linux/macOS — сборки CI, без гарантии тех же перфомансов);
- OpenGL 3.3+ (любой актуальный драйвер; интегрированная графика тянет пресеты Balanced/Fast);
- Место: ~0,8 ГБ (portable-архив 714 МБ в распакованном виде);
- Известные ограничения: полная метрика Керра не решается — спин реализован геометрическими эффектами шейдера; на слабом железе используйте пресеты качества в быстрых настройках главного меню.
