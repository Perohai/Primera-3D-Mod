# Stage4 — schema-driven GAGS QA, source denominator and native A/B

База — b348e9d, 11 реально проверенных наборов, 4 786 приёмов/5 528 ID. Пин Primera неизменен: `756b2da5568a2cc42aa68a8c1c3b505f83e68a93`. Сборка и тесты только своих CPU probes и существующего нативного Win32 Direct3D9 стенда; мир/сервер/BYOND/game не запускается.

## Повторяемая схема, не жёсткие исключения

```sh
python prepare_recipe_matrix_qa.py ../Primera tests/recipe_matrix_stage4.json ../recipe-corpus
python compile_clothing_presets.py --assets-root ../Primera
python gags_material_matrix.py cpu ../baseline-mod ../recipe-corpus ../before-cpu.json
python gags_material_matrix.py cpu . ../recipe-corpus ../after-cpu.json
python gags_material_matrix.py compare ../before-cpu.json ../after-cpu.json ../delta-cpu.json
```

Схема `tests/recipe_matrix_stage4.json` содержит независимые DM declaration sources, type, state, ожидаемый роль/cut, количество каналов, явное правило реальной переключаемой картинки. Генератор самостоятельно сопоставляет inherited DM config/palette/fit, включая COLOR_WHITE; использует пинованные DMI и JSON, независимый multiply+Pillow oracle. Новая партия добавляет записи в план, не требует новой реализации фикстур и не влияет на production recognition.

В текущей матрице **18 состояний × 4 палитры × 2 human body stacks × 4 directions = 576 ID**. Обе посадки получают исходные native garment frames согласно DM (не приклеивается женская маска к обуви/шортам). Палитры: authored, две независимые многоканальные комбинации заданных #65b8e5/#b3b3b4/#b3b3b3, возврат authored. Все каналы дополнительно имеют независимых source witnesses по каждому реальному цвету с альтернативными крайними значениями. 80 ID имеют реальные совпадающие наблюдения и другие скрытые стороны; в `matrix.json` записаны их witness palette/state/fit и запрещённые exact side bits. Рецепт или роль из плана никогда не передаётся production C++ matcher.

Список фиксированных source controls: slacks, shorts, jeanshorts, buttondown_shorts, sweater + sweater_t, blazer, jacket_oversized, trenchcoat + trenchcoat_t, fancy_coat, sneakers_marisa, lizardboots, sneakers_chained, три wellworn/wornout/messyworn shirt, hawaiian_shirt. Несмотря на отсрочку пяти профилей (oversized jacket, два trenchcoat, fancy_coat, chained sneakers), все их ID остаются в матрице для проверки уже существующих legacy-путей и запрета нового допуска.

MNQ1: SHA256 `a45b361ac081d38f240537b558399bf1e7fbe5227a5101423f83541ac3526a2e`. GPM1: `8925d6ac9c0dfe599f5c6d28af3eb01a0b59ce33d7e76eebd52327ecdeefbcf0`. Не включать generated source art, матрицы, BMP и бинарники в source commit.

## Измеримый знаменатель исходников

```sh
python audit_worn_recipe_inventory.py ../Primera ../worn-inventory
```

Требуется неизменное tracked дерево на точном pin, иначе fail. Инвентаризация перечисляет literal `greyscale_config_worn` references и их resolved DM config/state entries. **Это не совокупность всех игровых предметов или статических спрайтов, и не процент рендера:** отдельные type/state entries могут ссылаться на одинаковое изображение, а динамическая замена конфига не имеет единственного literal binding.

Найдено 106 конфигов, 158 объявленных state-строк, все 106 конфига разрешены; nonliteral assignment `new_worn_config` записан отдельно и исключён из этого знаменателя. Независимая source classification:

| Технический класс | State-строки |
|---|---:|
| Simple binary cardinal | 138 |
| Fractional source alpha | 5 |
| Blank cardinal | 12 |
| Unsupported operator | 2 |
| Animated/noncardinal | 1 |

Из 138 простых state-строк текущая source policy содержит 20 положительно рассмотренных (7 прежних +13 новых), 1 rival-only, 117 других всё ещё ждут shape/role/alias review. Это верхнеуровневый source inventory, а не обещание полного материала на каждом цвете: даже выбранные slacks/shorts могут доказанно отклониться. Все сложные 20 остаются отдельными blockers для дальнейшего расширения. CSV и JSON выводятся отдельно с source qualifier.

## Первые фактические метрики

Финальный CPU, pinned header e60cca09…1674: **160→338/576** полных совпадений, +178/−0, ноль побайтных/роль/cut/hidden-projection дефектов; дополнительно 50 частичных точных проекций. 338 garment profiles построены с 12 физическими CPU face buffers. 696 предыдущих palette/fit ID без изменения полного допуска. Это **материал/профиль**, не тела и не GPU allocation.

Фактическая предыдущая native база новой матрицы — **208/576**, а не 160: 48 дополнительных статических точных tee тел из native/legacy path. Сравнение новых тел возможно только с этим нативным baseline. Пять полных старых C++ рецептов: blazer, fancy_coat, hawaiian_shirt, oversized jacket, sneakers_chained.

Генерализованный тест реального memo `RECIPE MATCACHE PASS: <ID> hit=<0/1> collision=<0/1>` не опирается на имена конкретных вещей. У каждого нативного receipt карта отдельного тестового lifespan временно меняется с настоящим production memo, сравнивается свежий матч, проверяется A/B/A byte identity, ограничение 128 и принудительная коллизия с восстановлением. Затем исходный production memo восстанавливается. Состояние не сохраняется между исполняемыми chunk-процессами. CPU standalone с настоящим production memo проверил 576 ID, 291 действительный cache hit, одну forced collision+restoration. Windows проверяет этот же хук.

Для отдельного Win32 A/B передать один и тот же MNQ1 существующему offscreen harness, сохранить raw gags/metrics TSV; старые BMP сравниваются хешами, новые временные BMP разрешено компактировать после проверки. Не удалять baseline или пользовательские файлы.

```sh
python gags_material_matrix.py gpu ../recipe-corpus ../native-before ../before-gpu.json --matcher ../before-cpu.json
python gags_material_matrix.py gpu ../recipe-corpus ../native-after ../after-gpu.json --matcher ../after-cpu.json
python gags_material_matrix.py compare ../before-gpu.json ../after-gpu.json ../delta-gpu.json
python -m unittest -q test_recipe_matrix_qa test_fit_palette_qa test_sprint2_qa test_gags_material_matrix
```

Проверка CPU и настоящего GPU независимо требует точных RGBA output и доказанных alternate hashes, ожидаемой роли и кроя, геометрии и Cid. Узкий безопасный native fallback не учитывается как 3D.

## Фактический Stage4 Win32 native gate

Новая schema матрица **208→386/576**, ровно **+178 / −0**. Независимый строгий аудит raw Windows TSV повторил результат и проверил все заявленные исходные и GPU-атласы, нативный RGBA, назначение роли и cut, стабильность геометрии, полное тело и Cid на каждом из 4 608 образцов ракурса. У 386 принятых тел 3 088/3 088 положительных Cid. Old 208 admitted и остаточные 190 native сохранены по хешам BMP и метрикам; это проверка Windows audit, не предположение по aggregate.

| Новое семейство | Реальные тела до → после (/32) |
|---|---:|
| buttondown-shorts | 0 → 24 |
| jeanshorts | 0 → 8 |
| lizard-boots | 0 → 30 |
| sneakers-marisa | 0 → 32 |
| sweater | 0 → 24 |
| sweater-t | 0 → 24 |
| wellworn-shirt | 16 → 28 |
| wornout-shirt | 16 → 28 |
| messyworn-shirt | 16 → 28 |

Остальные 9 source states нативно не изменились: blazer, fancy-coat, hawaiian-shirt, jacket-oversized, sneakers-chained остались по 32/32; slacks, shorts, trenchcoat/ trenchcoat_t остались 0/32. 50 дополнительных partial exact доказательств не выдаются за новые тела. Это не освоение всей одежды Primera.

Нативный generalized memo test фактически выполнил **576 уникальных receipt log rows, 368 hits, 1 forced collision/restoration**. Локальный CPU harness с отдельной оболочкой Texture ранее получил 291 hits; эти числа относятся к разному cache timing, не к FPS.

Старый GAGS396 нативно **118→168/396**, +50/−0 (два jeanshorts S, шесть buttondown-shorts S/E/W, 12 sweater/toggle S/E/W, 18 custom tees S/E/W, 8 lizardboots, 4 Marisa). Независимо подтверждены 200 новых alt source side hash и 200 GPU atlas hashes, предыдущие негативные контроли не ослаблены, 1 344/1 344 Cid. Обновлены только 50 подтверждённых expectation flags и явные `required_native_sides` в `tests/gags_qa_plan.json`; новый 396-ID BIN отличается от Stage3 исключительно этими 50 булевыми require байтами, не входными пикселями, порядком, tint или direction. Новый SHA256 `e083382f962dc5a4b222cd05ad6d8a33325c194ca1d5a14ac97366f34e555106`. Суммирование пересекающихся наборов отражает тестовые ID, а не долю всей одежды.
