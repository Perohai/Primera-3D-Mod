# Как собрать ветку `character-3d` для Windows

Собирайте эту ветку форка, чтобы получить модели персонажей. Готовый [upstream-релиз v0.2.1](https://github.com/Namen-n/Primera-3D-Mod/releases/tag/v0.2.1) их не содержит.

## Подготовка

Нужны Windows x64, .NET Framework 4.8 с системным компилятором C#, Git, Python 3.11 или 3.12 и Visual Studio 2022 Build Tools с C++ для x86/x64 и Windows SDK. Целевая архитектура мода — x86. Компилятору нужен 64-разрядный процесс из-за размера графических данных. Ресурсы берутся из публичного репозитория [SpaceStation220/Primera](https://github.com/SpaceStation220/Primera/tree/756b2da5568a2cc42aa68a8c1c3b505f83e68a93). Сам сервер для сборки и тестов не нужен.

Откройте PowerShell в пустой папке. Если уже распаковали исходники, пропустите первую команду и подставьте имя своей папки в `Set-Location`.

```powershell
git clone --branch character-3d --depth 1 https://github.com/Perohai/Primera-3D-Mod.git Primera-3D-Mod
git clone --filter=blob:none --no-checkout https://github.com/SpaceStation220/Primera.git Primera
git -C Primera sparse-checkout set --no-cone "/icons/**/*.dmi" "/modular_bandastation/**/*.dmi" "/icons/turf/walls/wall.png"
git -C Primera checkout --detach 756b2da5568a2cc42aa68a8c1c3b505f83e68a93
Set-Location Primera-3D-Mod
$env:PRIMERA_ROOT = (Resolve-Path ..\Primera).Path
py -3.11 -m venv ..\primera-venv
$env:PRIMERA_PYTHON = (Resolve-Path ..\primera-venv\Scripts\python.exe).Path
& $env:PRIMERA_PYTHON -m pip install -r requirements.txt Pillow==11.1.0
```

Если установлен Python 3.12, используйте `py -3.12` вместо `py -3.11`. Индексы и ракурсы компилируются из выбранной ревизии спрайтов и не хранятся в Git. После изменения списка классификаций или набора ресурсов нужна полная сборка, не `--code-only`.

Вместо Visual Studio можно использовать LLVM для Windows x64 и подготовленные xwin библиотеки CRT и Windows SDK для x86. Для релиза использованы clang-cl 20.1.8, LLD и llvm-rc. Укажите в переменной `PRIMERA_LLVM_DIR` папку с подкаталогом `bin`, а в `PRIMERA_XWIN_DIR` папку с подкаталогами `crt` и `sdk`. Если установлен Visual Studio C++, скрипт отдаёт ему приоритет.

## Сборка и проверка

Выполняйте команды в том же окне по очереди. При ошибке остановитесь и проверьте вывод команды.

```powershell
.\build.cmd
$env:PRIMERA_TEST_CHARACTER_DEVICE = "1"  # Опционально: настоящий D3D9-адаптер, без игры.
$env:PRIMERA_BENCH_CHARACTERS = "1"      # Опционально: время построения геометрии на CPU, не FPS.
.\check_first_person.cmd
.\build-launcher.cmd --test
& $env:PRIMERA_PYTHON .\test_tools.py
& $env:PRIMERA_PYTHON .\test_direction_art.py
& $env:PRIMERA_PYTHON .\test_mannequin_qa.py
& $env:PRIMERA_PYTHON .\test_character_layers.py
& $env:PRIMERA_PYTHON .\test_clothing_presets.py --assets-root $env:PRIMERA_ROOT
& $env:PRIMERA_PYTHON .\test_utility_meshes.py
& $env:PRIMERA_PYTHON .\test_equipment_meshes.py --assets-root $env:PRIMERA_ROOT
& $env:PRIMERA_PYTHON .\test_additional_model_audit.py
& $env:PRIMERA_PYTHON .\check_asset_geometry.py
& $env:PRIMERA_PYTHON .\package_release.py
```

Результаты — `bin\Primera-3D.exe`, `bin\scene_probe.dll`, `bin\launch.exe` и архив `package\Primera-3D.zip`. Запуск описан в [README](README.md). Программа проверяет хеши установленного BYOND по файлу [compatibility.json](compatibility.json). В архив не входят BYOND, сервер, пользовательские настройки и журналы.

Проверки развёртки одежды, геометрии и собственной модели, а также сценарий для настоящего DreamSeeker описаны в [памятке по персонажам](docs/CHARACTER_3D.md).

Визуальные проверки переносимых предметов, точный охват и следующие задачи перечислены в [очереди моделей](docs/MODEL_BACKLOG.md). Для просмотра всех выбранных пищевых состояний можно запустить `preview_consumables.py --assets-root <путь-к-Primera> --output <новая-папка>` через Python с установленным NumPy. Это отдельная офлайн-проверка GLB, не запуск игры.

Для проверки нового ограничения `FacePlayer` на реальных направлениях DMI подготовьте отдельные временные кадры из той же закреплённой ревизии, затем повторите нативный тест. Настоящий DreamSeeker не запускается.

```powershell
$env:PRIMERA_FACING_QA_DIR = Join-Path (Get-Location) ("bin\verify-facing-" + (Get-Date -Format yyyyMMddHHmmss))
& $env:PRIMERA_PYTHON .\prepare_facing_qa.py $env:PRIMERA_ROOT $env:PRIMERA_FACING_QA_DIR
$env:PRIMERA_TEST_CHARACTER_DEVICE = "1"
.\check_first_person.cmd
```

Обязательная проверка новой одежды на реальных манекенах, одинаковое сравнение старого и нового рендера и полный проход по новым профилям описаны в [MANNEQUIN_QA.md](docs/MANNEQUIN_QA.md). Перед сборкой после изменения `compile_character_layers.py` отдельно обновите каталог `& $env:PRIMERA_PYTHON .\compile_character_layers.py --assets-root $env:PRIMERA_ROOT`; если остальные ресурсы не менялись, затем допустима `.\build.cmd --code-only`.

Метаданные подтверждённых нейтральных пресетов одежды генерируются из тех же закреплённых DMI; при изменении правил пресетов отдельно выполните `& $env:PRIMERA_PYTHON .\compile_clothing_presets.py --assets-root $env:PRIMERA_ROOT` перед `.\build.cmd --code-only`. Полная сборка вызывает генератор сама. Файл `clothing_presets.generated.h` является производным и не добавляется в Git.

Исключение для 33 точных штатных GAGS-палитр (16 одноцветных комбинезонов, 16 одноцветных юбок и чёрные кеды) теперь требует **полный закреплённый исходный набор**, а не только распакованные DMI: 2528 DMI из `icons/` и `modular_bandastation/`, 258 DM/JSON из `code/datums/greyscale/config_types/`, `code/datums/greyscale/json_configs/`, `modular_bandastation/objects/code/greyscale/config_types/` и `code/__DEFINES/species_clothing_paths.dm`. Генератор сверяет количество, пути и Git-blob байты обеих областей с `756b2da5568a2cc42aa68a8c1c3b505f83e68a93`. При неполном/изменённом наборе выводится `Authored palette proof disabled`: старые правила и fallback сохраняются; новый допуск 132 точных исходных направлений отключён. Для нового плана GAGS требуется именно полный закреплённый источник.

Для общего параметрического GAGS (jumpsuit, jumpskirt, sneakers, jeans, labcoat, buttondown_slacks) требуется также полный реестр объявлений /datum/greyscale_config, в том числе вне стандартных каталогов config_types, все связанные JSON и точные engine/type DM из ENGINE_FILES в gags_source_recipes.py. Рекомендуемый источник — отдельная рабочая копия pinned SHA 756b2da, содержащая эти DM/JSON и полный проверяемый DMI-корпус. Старый сокращённый пакет 2798 файлов может воспроизвести прежние фиксированные палитры, но новый вывод color_source_guard=False оставит общий GAGS отключённым. Не отключайте проверку хеша реестра и не используйте другой SHA за этот pin. Для итерации 2 также обязателен code/modules/clothing/under/costume.dm (pinned) для наследуемого флага посадки buttondown_slacks; прежняя сокращённая выборка без него намеренно не включает параметрический GAGS. Для итерации 4 полный pinned набор включает также engine/item DM из актуального ENGINE_FILES (shorts, jacket, shirt, costume, cowboy, toggles и toggle_suit); source guard сверяет новый registry digest. Опциональный аргумент --coverage-report сохраняет машинный реестр исходных рецептов и статус каждого, не выдавая его за результат рендера.

Для ожидаемых вариантов посадки дополнительно нужны шесть точных DM исходников из **того же** pin: `code/__DEFINES/inventory.dm`, `code/modules/clothing/under/_under.dm`, `code/modules/clothing/under/color.dm`, `code/modules/mob/living/carbon/human/human_update_icons.dm`, `modular_bandastation/datums/female_uniform_datum.dm`, `modular_bandastation/objects/code/items/clothing/under/under.dm`. Вместе с графикой и `wall.png` это проверенный набор из 2793 файлов. При отсутствии/изменении этих шести файлов генератор сообщает `Bounded fitted proof disabled`: прежние 33 точные необработанные палитры сохраняются, 136 дополнительных исходных ключей ожидаемой посадки не допускаются. Это проверка исходной бинарной маски, не фактическое чтение результата BYOND. Обновите оба generated-заголовка после изменения исходных доказательств.

Объёмная сумка и осторожная отрисовка подтверждённых задних вариантов головного убора используют отдельные точные свидетельства полного набора из 2528 DMI. Обычные старые заголовки, неполный или изменённый набор не должны включать новые допуски. Сохраняются исходные видимые RGBA, точный текущий слой и отдельные признаки ограниченной непрозрачности/цвета неизвестной стороны. См. [проверку сумок](docs/BACKPACK_QA.md). Гарнитура также допускается только при полном точном DMI-наборе и проверенной фактически полученной кардинальной графике; новая геометрия отдельного материала не должна дублировать плоскую отметку или скрытую графику лица.

Для этапа обычного Assistant добавлена воспроизводимая проверка `prepare_assistant_stage_qa.py` с точными исходными файлами из указанного pin и локальным pinned Git. Поддерживает полный план 1360 native-source входов / 10880 ракурсов и `--smoke` 272 / 2176 (все попарные сочетания, не полный декартов проход). `mannequin_qa.py --strict --no-sheets` требует весь запрошенный кадр/модель/роль/направление/центр-клик; пустая по источнику W сторона гарнитуры не должна создавать роль. Это offscreen QA, не серверная проверка и не подтверждённая фактическая обработка женского слоя в живом BYOND.

Для текущей ветки Clown дополнительно к 2793 исходным файлам нужны пять pinned DM из того же `756b2da`: `code/modules/clothing/under/jobs/civilian/clown_mime.dm`, `code/modules/clothing/suits/jobs.dm`, `code/modules/clothing/suits/labcoat.dm`, `code/modules/clothing/suits/toggles.dm`, `code/datums/components/toggle_suit.dm`. Проверенный полный набор 2798. При отсутствии/изменении соответствующей части точного набора новые fitted/ограниченные toggle-доказательства отключаются; предыдущие исходные допуски сохраняются. `prepare_clown_stage_qa.py` готовит конечный основной набор 896 source-native случаев/7168 наблюдений или 224/1792 smoke (все попарные сочетания и весь базовый материал). Четыре дополнительных источника масок пока явно удерживаются; отдельная узкая проверка совместимости Clown duffel и service right headset устранила 42 отказа обязательной видимой роли в CPU-матрице; все 336 фактически видимых гарнитур теперь имеют отдельную модель. Это ещё WIP, не принятый Windows Clown.

### Установщик Windows

Для сборки MSI дополнительно распакуйте [wix314-binaries.zip из WiX 3.14.1](https://github.com/wixtoolset/wix3/releases/tag/wix3141rtm) в папку `bin\wix` и запустите следующую команду.

```powershell
& $env:PRIMERA_PYTHON .\package_release.py --wix bin\wix
```

В `package` появятся MSI и ZIP. Оба используют одни и те же десять файлов, включая `BUILD_INFO.txt`: версия BYOND, ожидаемая ревизия графики и точный коммит чистой рабочей копии на момент упаковки. Перед распространением собирайте заново из чистого коммита, а не из незакоммиченных изменений. Инсталлятор создаёт ярлыки для текущего пользователя. При обновлении сохраняйте `UpgradeCode` и меняйте номер версии в `Installer.wxs` и `Launcher.cs`.

## Что менять

- Интерфейс описан в `Launcher.xaml`, отрисовка шапки в `Skyline.cs`, выбор клиента и подключение в `Launcher.cs`. Для пересборки окна достаточно `.\build-launcher.cmd`. Тесты используют временную папку. Если указать полный путь к официальному ZIP в `PRIMERA_TEST_BYOND_ZIP`, тесты также проверят распаковку клиента и отказ при подмене DLL.

- Камера и ввод находятся в `first_person.cpp`, отрисовка в `volume.cpp`. После изменения только C++ можно использовать `.\build.cmd --code-only` при наличии уже сгенерированных данных.
- Если изменился индекс направлений для `FacePlayer`, перед сборкой `--code-only` пересоздайте ресурс: `& $env:PRIMERA_PYTHON .\compile_views.py --assets-root $env:PRIMERA_ROOT`. Старый индекс не содержит положительных признаков отсутствия отдельных ракурсов и поэтому не разрешает новый поворот.

- `compile_geometry.py` читает графику из `icons` и `modular_bandastation`, создаёт заголовки C++ и вызывает генераторы ракурсов и 3D-моделей. `views.rc` встраивает оба индекса в DLL. Генерация GLB не требует запуска игры.
- Исходные описания объектов находятся в `models/primera.json` и `models/machinery.json`. Геометрию задают `structure_meshes.py`, `structure_parts.py`, `machinery_meshes.py`, `door_meshes.py`, `station_devices.py`, модули `*_meshes.py` для отделов станции, флагов и растений. После их изменения выполните полную сборку. Подробнее в [описании рендера](docs/RENDERING.md).
- При распространении изменённой сборки обновите ссылки на исходники, дату и описание изменений. Сохраните [авторство](AUTHORS.md), [лицензию кода](LICENSE) и [условия для графики](THIRD_PARTY.md).
Итерация 5: при обновлении доказательств пересоберите оба generated-каталога из полного pinned набора. Для связанных кед отдельная геометрия LinkedFootwear (cut 12) допускается только по точному исходному bridge-профилю; прочая обувь сохраняет прежний профиль. Для широкого fancy_hat добавлен узкий fingerprint-профиль, без расширения общего допуска по ширине. Проверки исходников: test_clothing_presets.py, check_linked_footwear_sources.py, test_wide_headwear_sources.py; матрицы и native offscreen gate описаны в [SPRINT5_QA.md](docs/SPRINT5_QA.md). Не путайте исходный CPU matcher и фактический D3D9 итог.
Для полного Stage 5 engine source guard дополнительно нужны закреплённые `code/modules/clothing/under/jobs/security.dm` и `code/controllers/subsystem/processing/greyscale.dm`; сокращённый предыдущий набор не эквивалентен. Не подменяйте источник незакреплёнными файлами.

Итерация 6: полный registry pin Stage6 включает pinned `code/modules/clothing/under/trek.dm`, `code/modules/clothing/suits/jobs.dm`, `code/modules/clothing/suits/wintercoats.dm` (22 engine DM files). Для узкого точного mixed-alpha proof дополнительно проверяются `dependencies.sh` и `code/_compile_options.dm`; эти файлы читаются, не исполняются. При отсутствии exact metadata сохраняется прежний отрицательный guard. Сборка не скачивает и не запускает Rust-G. Обновите оба generated каталога; DrapedCoat и Kitty имеют отдельные source/geometry/facing/tint/overlap проверки. См. [SPRINT6_QA.md](docs/SPRINT6_QA.md), [DRAPED_COAT_SOURCE_PROFILE.md](docs/DRAPED_COAT_SOURCE_PROFILE.md), test_gags_mixed_runtime.py, test_kitty_headwear_sources.py, check_draped_coat_sources.py.
