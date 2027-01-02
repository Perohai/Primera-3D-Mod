# Sprint 2 — независимые приёмочные входы

База этой проверки — фактическая предыдущая сборка **ff4f24b** (изолированный cloud snapshot 13adb86), не исходные d8d7ded/статусы архива. Пин DM/JSON/DMI не менялся: `756b2da5568a2cc42aa68a8c1c3b505f83e68a93`.

## Bartender

Предыдущие 16 входов `prepare_bartender_smoke.py` сохранены без изменения. Дополнительно:

```sh
python compile_clothing_presets.py --assets-root ../Primera
python prepare_bartender_palette_qa.py prepare ../Primera ../bartender-material
python gags_material_matrix.py cpu ../old-mod ../bartender-material ../bartender-before-cpu.json
python gags_material_matrix.py cpu . ../bartender-material ../bartender-after-cpu.json
python gags_material_matrix.py compare ../bartender-before-cpu.json ../bartender-after-cpu.json ../bartender-delta-cpu.json
```

Если экспортированы ассеты, при подготовке указать `--pinned-repo` с исходным git checkout. Генератор проверяет реальные DM-объявления служебного костюма, GAGS-конфиг, маску посадки и точные DMI. Не требуется отдельный мир или запуск игры.

Новый набор составляет 152 записи: 13 палитр × 2 тела × 4 направления = 104 для формы; ещё 6 палитр × 2 × 4 = 48 для того же костюма с настоящими `armoralt` и `laceups`. Включены штатная палитра, три требуемых оттенка, A/B/A по форме и пряжке, отдельная окраска ремня/брюк, три воспроизводимых случайных четырёхканальных палитры. Обе посадки человека получают одну исходную текстуру (`NO_FEMALE_UNIFORM`); 152 — **не** количество разных типов костюма.

В двух DMI-независимых композиторах изменение только пряжки меняет 1/0/1/1 texel S/N/E/W соответственно. Задний кадр не содержит пряжки. Вид N не имеет права утверждать материал S/E/W, даже если другая сторона A или другая особь B с таким же N уже была в memo. Строгий C++ probe проверяет каждый разрешённый вывод по RGBA, полный оборот только при доказанной палитре, затем тот же A/B/A и принудительную коллизию на настоящем memo в Windows harness. Исходя из этих данных, конкретная задача не разрешает выдачу полного оборота из N.

Фактический CPU-result для фиксированных 152 ID: **0→114** полных доказательств, ноль потерь и дефектов, 38 N частичных. Все 152 распознаны как источник. Старый 192-ID GAGS smoke сохранён (76/192, строгая проверка пройдена). Все 114 полных материалов построили 114 непустых профилей формы и использовали один физический CPU face buffer (172 грани) в отдельном probe `check_gags_mesh_projection.cpp`. Это не отчёт о числе GPU-буферов или тел.

Для D3D9 — существующий Windows standalone harness, тот же `mannequin-input.bin` в обеих сборках. Нативная проверка требует сохранения всей геометрии и роли Uniform, атомарной нативной RGBA и согласованных четырёх доказанных атласов. Дополнительно:

```sh
python gags_material_matrix.py gpu ../bartender-material ../render-before ../bartender-before-gpu.json --matcher ../bartender-before-cpu.json
python gags_material_matrix.py gpu ../bartender-material ../render-after ../bartender-after-gpu.json --matcher ../bartender-after-cpu.json
python gags_material_matrix.py compare ../bartender-before-gpu.json ../bartender-after-gpu.json ../bartender-delta-gpu.json
python prepare_bartender_palette_qa.py roles ../bartender-material ../render-after ../bartender-gear-roles.json
```

Новый harness печатает `BARTENDER MATCACHE PASS` после реального memo-теста, `BARTENDER CORE ATLAS PASS: <ID>` только после GPU LockRect обеих дополнительных ролей и побайтного подтверждения их нативных сторон. Отсутствие этой строки у случайно допущенного core не считается подтверждением атласа. Артефакты генератора и BMP не входят в код. Полный спавн Bartender всё ещё не включён: галстук, очки, гарнитура, PDA/ID, сумка и их перекрытия относятся к следующему набору.

## Регрессия рюкзака Messenger

Из оригинальных 1 792 источников **56** оставались непринятыми на базе ff4f24b: только S, Messenger/Messenger clown, cards/sexyclown, 7 форм и оба тела. Остальные 1 736 были реальными принятыми моделями. Не использовать старые CSV-статусы для расчёта прогресса, а только список ID. В нативном A/B:

```sh
python audit_mask_sprint_delta.py <actual-before>/metrics.tsv <actual-after>/metrics.tsv masks ../mask-delta.json --id-reference ../original/combinations.csv
```

Аналогичный CLI подходит для ablate, Assistant, Clown, Individual. Для каждого ID ровно восемь ракурсов; проверяются принятые тела, Cid, обе роли и полноценный Backpack у зарегистрированных наборов с рюкзаками. Отдельно отмечаются gain/loss/unresolved и любые изменённые столбцы ранее принятых ракурсов. Byte-identical TSV означает наличие тех же измерений, но не побайтно идентичный BMP; проверка BMP и условной видимости/глубины/принадлежности пикселей выполняется нативным стендом и отдельным исходным тестом материалов.

```sh
python -m unittest -q test_sprint2_qa test_gags_material_matrix
```

## Фактический native gate (Win32 Direct3D9, без живой игры)

| Один и тот же набор ID | Stage 1 | Stage 2 | Изменение |
|---|---:|---:|---:|
| Дополнительные маски | 1736/1792 | 1764/1792 | +28, −0 |
| Ablate | 160/160 | 160/160 | +0, −0 |
| Bartender прежний smoke | 0/16 | 12/16 | +12, −0 |
| Bartender новая форма отдельно | 0/104 | 78/104 | +78, −0 |
| Bartender форма + реальный жилет и туфли | 0/48 | 36/48 | +36, −0 |

Независимо разобраны оригинальные Windows TSV и receipt-ID. У масок все новые 28 ID — именно SexyClown с Messenger; оставшиеся 28 — Cards. Вся совокупность прежних 1736 принятых и 28 штатных fallback сохранила прежние BMP/метрики согласно проверке байтов Windows-стенда. Мой дополнительный строгий анализ TSV подтвердил 1736/1736 полностью неизменных прежних принятых ID, 14 112/14 112 видимых Cid, роли Backpack, 0 дефектов. Ablate все 160/160 неизменных измерений, 1 280 положительных видовых Cid.

Новый Bartender: **114/152** реальных тел, все S/E/W; 38 N намеренно остались native. Независимо сверены нативные texels, допустимые четыре альтернативы, стабильные хеши геометрии, 912/912 Cid и весь набор 1216 ракурсов без дефектов. 36/36 принятых core-ID имеют точные нативные GPU-атласы туфель и жилета, ненулевые профили и отдельные роли, что подтверждено по каждому ID строки `BARTENDER CORE ATLAS PASS`. Строка `BARTENDER MATCACHE PASS: exact buckle A/B/A; north shared hit; full-byte forced collision` присутствует в фактическом Win32-логе. Суммировать прежние Bartender smoke и новую матрицу как независимую долю всей одежды нельзя: они повторно проверяют часть исходных кадров. Полный комплект профессии и живая игра не проверялись.

Сохранён старый независимый GAGS-корпус: **109 → 118/396** реальных тел, +9 и −0 (три исходные палитры buttondown_slacks: default, service, lawyer × S/E/W). Все 36 новых четырёхсторонних доказательств и 36 GPU-атласов совпадают, 944/944 положительных Cid. Остальные 387 ID сохранили прежние метрики всех ракурсов; у трёх N изменился только диагностический статус матча с Ambiguous на Incomplete, допуск тела/атлас не изменились. Новый `tests/gags_qa_plan.json` закрепляет лишь девять действительно проверенных положительных случаев; `required_native_sides=[0,2,3]` не разрешает непроверенный полный оборот. Генератор прежнего комплекта 396 сравнен побайтово: меняются только девять require-флагов, исходные RGBA, ID, native dir и негативные контроли совпадают. Актуальный bin SHA256 `0c11e605fe3a5fb5027b3251fd26bb37256a41b5ddf67f010968620e2511a7e2`.
