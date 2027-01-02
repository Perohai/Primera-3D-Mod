# Stage5 QA, source receipts and deliberate bridge-profile review

Основание для A/B — актуальный опубликованный Stage4 commit 94c6caa. Его 12 измеренных наборов: 6 104 ID, 5 222 принятых нативных тела. Stage5 draft мог начинаться с технического validation snapshot; legacy QA-план и документы должны интегрироваться на финальную Stage4 версию. Пин источника Primera `756b2da5568a2cc42aa68a8c1c3b505f83e68a93`.

## Новые независимые входы

```sh
python prepare_recipe_matrix_qa.py ../Primera tests/recipe_matrix_stage5.json ../recipe-stage5
python prepare_residual_alpha_qa.py ../Primera ../residual-alpha
python prepare_fancy_hat_receipts.py prepare ../Primera ../original/layers.csv ../fancy-hat
```

Первые 464 ID — 10 actual DM source states: два prison uniform, два skub Tee, шесть двухканальных graphic Tee. Пинованное наследование `var/female_sprite_flags` распознаётся из реального DM; каноническая female_full/top для двух prisoner. Все шесть DMI female mask helpers используются дополнительно как независимые возможные source-alias witnesses (не как утверждение, что предмет всегда использует эту маску). 4 исходных палитры на каждом источнике; для шести graphic 3 дополнительных receipt с изменением только видимого logo slot2 A/B/A. 132 конкретных controls запрещают скрытые несовместимые стороны — ни один item name или fit не передаётся runtime matcher.

Stage4 baseline CPU: **0/464**, предварительный Stage5 80 полных, без потерь и дефектов, 72 дополнительных partial. MNQ1 `7163a268434e97fd4f066f807e63cd78caafad916b7fbb6272e2fa89103d369d`. Native baseline может включать ранее известные static exact source; не смешивать с CPU.

Отдельный 224-ID residual-alpha набор собран независимым источниковым probe. Точно сравниваются прямые trousers, настоящие buttondown source recipes с полностью убранным/adjusted shirt при alpha=00 и всеми остальными alpha=ff, включая разные fits и скрытые каналы, а также fractional alpha=128 как отрицательные controls. 336 исходных четырёхсторонних поканальных/альфа сравнений подтвердили равенство соответствующих residual expressions; средняя alpha не превращается в непрозрачный материал. Это synthetic alpha channel test, не утверждение о том, что игровой пользовательский UI разрешает подобную палитру. CPU Stage4 0/224, initial Stage5 48/224, 0 дефектов. MNQ1 `0a0ec8db601c67a2a4f643dfd3e0fcfbb634ffdb773b9588b8bfed92be77a078`.

8 native Headwear cases: четыре точных оригинальных ID `wardrobe-headwear-0000248-l10-s`, 0000249-l08-n, 0000250-l08-e, 0000251-l08-w, verified pinned raw fancy_hat fingerprints, тот же male isolated body, white native tint и исходный target index. Плюс четыре независимых отрицательных source receipt с отличием ровно одного непрозрачного RGB компонента, alpha та же. Original layers.csv — только проверка ID/hash, не Stage4 admissions. MNQ1 `d5840dee65196d84964350b47e9bd0c2a3995475e5cb7bb8e30b86a66992a3a3`. Полный D3D wardrobe gate проверяет четыре actual atlas hash, профиль с 491 гранью, native/backing/eye mismatch, Cid/роль, не разрешает approximate/borrowed headwear.

## Связанные ботинки

Stage4 фиксированный 576-ID набор уже содержит 32 принятых sneakers_chained (старый Boots). Stage5 проверяет именно прежние receipt bytes. Новый append-only cut LinkedFootwear (12) квалифицирован отдельной CPU-проверкой исходного моста. Это **намеренно изменившаяся геометрия** вместо фальшивого соединения старого Boots; она не засчитывается как 32 новых тела. В after-only QA:

```sh
python gags_material_matrix.py cpu . ../stage4-corpus ../stage5-cpu.json --cut-review tests/stage5_chain_cut_migration.json
python gags_material_matrix.py gpu ../stage4-corpus ../stage5-native ../stage5-gpu.json --matcher ../stage5-cpu.json --cut-review tests/stage5_chain_cut_migration.json
```

Проверка закрепляет SHA исходной 576 матрицы и точные 32 chain ID, роль Shoes, разрешённый переход Boots→LinkedFootwear, ref reason. Все другие прежние cases используют исходный cut без послаблений. Old baseline не получает cut review. Все 32 receipt должны остаться admitted; отдельно измеряем, сколько действительно выдали новый cut и изменённый profile/hash. Geometry compares grouped по одному доказанному cut; любые другие изменения shape непредусмотрены. Старая legacy 396-проверка обновляется только для фактически подтверждённых migrated IDs, если они есть.

## Независимый native A/B

Один и тот же бинарный MNQ1 передаётся предыдущему и актуальному standalone Win32 harness; serial chunks, исходные baseline BMP и receipt SHA остаются неизменяемыми. Raw GAGS/metrics.tsv позволяют повторить строгий CPU/GPU alpha/RGB, proof hashes, cut/role, Cid. Для fancy hat требуется полный native wardrobe (не projection-only), аудит:

```sh
python prepare_fancy_hat_receipts.py audit ../fancy-hat ../native-render ../hat-report.json
```

General `RECIPE MATCACHE PASS` проверяет и recipe5, и resid5 receipt, сопоставляя реальные свежие решения с production memo A/B/A, forced hash collision и restoration. Test-only карта не остаётся в процессе между chunks и не влияет на живую логику.

Финальное число 3D тел берётся только из фактических Windows результатов. Все предыдущие 12 тестовых наборов сохраняются независимо от нового корпуса. Никакого отдельного мира, game или BYOND.

## Финальный CPU/source gate

Финальный catalog SHA256 09b600771aed932077578e40c29261d8000282cc3179410a89f2cbc4daece5bf. Независимые матрицы:

| Source receipt corpus | Полные proof Stage4 → Stage5 | Новые/итоговые partial Stage5 |
|---|---:|---:|
| Новые recipe5 | 0 → 80/464 | 72 |
| Residual alpha | 0 → 48/224 | 104 |
| Прежние recipe4 | 338 → 354/576 | 94 total |
| Прежние 192 + 152 + 352 | 76 +114 +102, без изменений | прежние защиты |

Суммарно 1 960 ID, два режима match, 0 потерь, 0 дефектов exact RGBA/role/cut/hidden side. 32/32 прежних chained source cases действительно имеют новый cut12 (а не просто допустимую legacy альтернативу). Отдельный CPU geometry probe построил все 354, 80 и 48 соответствующих профилей; 13, 3 и 2 раздельных физических mesh buffers. У linked footwear один общий 62-face buffer: 28+28 отдельные ступни и 6 низких bridge surfaces; подтверждены 114/114 opaque UV, 16 ink pixels на ближайшей видимой поверхности, 4 bridge surfaces opaque и 6 gap rays empty; ordinary Boots сохраняют 70 граней.

Явно: рассмотрены 80 новых полных материала из 464 — 16+16 raw male prisoner, 24+24 pro/anti-skub S/E/W. Женские prison 16+16 partial, skub N 8+8 partial, 6 graphic families дают в этой матрице по 4 частичных точных ID: другая неизвестная расцветка/неоднозначная посадка не угадывается для полного круга. Residual off-shirt допускается только при заранее независимом source equality; исходный alpha128 не становится полным. На старом corpus 576 +8 slacks и +8 shorts (юг), не потеряны прежние direct proof.

Исходный измеримый знаменатель тот же: 158 объявленных literal worn config-state rows (106 конфигов), 138 имеют простой binary cardinal source, 20 не подходят текущему exact оператору/формату, 31 state positive-reviewed, 1 rival-only, 106 simple source states всё ещё не выбраны. Это **не** 31 полностью отображаемая игровая вещь; один и тот же тип имеет разные палитры и наблюдаемые направления. Не включены file art вне literal greyscale_config_worn, статические вещи и nonliteral new_worn_config.

Реальный Stage4 baseline новых 3 Windows наборов: recipe5 **60/464** (статический exact path, хотя C++ matcher0), residual0/224, hat0/8. Все 696 source receipts вместе с прежними 6104 дают базу 5282/6800 реальных тел. Новые 3D admissions подсчитываются от этого D3D baseline, не от CPU0.

## Фактический native gate Win32 Direct3D9 Stage5

Новые целевые матрицы: **recipe5 60→140/464 (+80)**, **residual 0→48/224 (+48)**, **fancy_hat 0→4/8 (+4)**, без потерь. Сравнение выполнено с реальной Stage4 нативной базой, а не с CPU. Независимый raw TSV аудит (пинованный A/B) — 0 дефектов RGBA, role/cut, реальных четырёхсторонних GPU-атласов, геометрии, нативных texels, Cid. Recipe5 сохранил все 60 прежних статических графических футболок (10 на состояние), новые 80 только prison16+16 и skub24+24. 16 fractional-alpha negative residual controls остались native; 4 same-alpha RGB mutation fancy_hat также native. У всех четырёх исходных fancy_hat — ровно 491 грань и четыре exact atlas, без borrowed/approx, native/backing/eye mismatch; 32/32 Cid. Пройден native memo trace (рецепт 464 ID,301 hit, 1 forced collision; residual 224 ID,190 hit,1 forced collision).

Из прежних 12 наборов prior recipe4 фактически **386→402/576 (+16 slacks/shorts)**, legacy GAGS **168→193/396 (+25)**. Оба независимых строгих аудита — 0 дефектов. В prior 576 ровно32 ранее принятых chained IDs и legacy ровно4 ранее принятых chained IDs подтверждённо поменяли геометрию: Cut7/70 → Cut12/62. Это намеренная миграция source-qualified profile с bridge, не новые тела. Alt source и GPU atlas hash у всех 36 сохранены; роль/Cid/направление прежние. 288/288 positive Cid в этих 36. Никакие обычные Boots этим cut review не затронуты.

В tests/gags_qa_plan.json Stage5 предусмотрены только 25 фактически доказанных положительных legacy ID и четыре явно проверенных изменённых chained expected_cuts. Legacy bitmap validator gags_qa.py --strict по всем 396 подлинным Windows D3D9 BMP (временное read-only объединение архивных неизменённых и реально новых captures) успешно прошёл, exit0, defects0, 1 544/1 544 positive Cid. Старый и новый legacy MNQ1 отличаются **только** 25 булевыми require байтами. Никакого изменения ID, исходной RGBA, tint, направления или провоцирующих контролей. Новый SHA256 e67d76e1c3897967d0e1050d81e418857c56c8c0c2fc231507f696d4a17a2b37.

Полный игровой спавн и производительность живой сессии не проверялись; все результаты выше относятся к локальному CPU и реальному офлайн Direct3D9.

**Полный Windows gate:** все 15 наборов закончены, 6 800 ID / 54 400 видовых проверок. Stage4 baseline на этих же ID 5 282→5 455 Stage5 реальных 3D тел, **+173 / −0**. Прежние 12: 5 222→5 263 (+41); три новых набора: 60→192 (+132). Все 5 246 ранее принятых немигрировавших BMP побайтно прежние; ровно 36 preapproved chain геометрий изменены с доказанным равенством материала. Все 1 345 оставшихся native BMP прежние. 43 640 корректных положительных Cid. Assistant/Clown strict и legacy strict прошли. Сумма относится к фиксированным, частично пересекающимся контрольным ID, а не доле всей экипировки игры.
