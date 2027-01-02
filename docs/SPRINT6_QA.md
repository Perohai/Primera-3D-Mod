# Stage6 QA — simple sources, fractional logo arithmetic, exact animated headwear

База: фактический Stage5 native 5 455/6 800 IDs, 15 прежних наборов. Пин исходников Primera `756b2da5568a2cc42aa68a8c1c3b505f83e68a93`. Тесты используют локальные CPU probes и настоящий offscreen Windows Direct3D9. Не запускают BYOND, игровой клиент или сервер. Конечное число новых тел определяется только native A/B, не CPU admission.

## Неизменяемые новые матрицы

```sh
python prepare_recipe_matrix_qa.py ../Primera tests/recipe_matrix_stage6.json ../recipe-stage6
python prepare_fractional_logo_qa.py ../Primera ../fractional-stage6
python prepare_kitty_receipts.py prepare ../Primera ../original/layers.csv ../kitty-stage6
```

1. **624 receipt ID**, generalized schema: 12 начальных simple states (trek 6, gi 2, lawyer normal/toggle, pullover и zipup), дополнительно 2 trenchcoat состояния с условным точным draped profile и 4 явных hoodie negative-preset controls (pullover_t, zipup_t, zipup_hood, zipup_hood_t). Все native body/dir и authored→custom→return; 2-channel gi также обособленный channel2 A/B/A, trek actual DM female fit и дополнительные независимые source witnesses. Hoodie overlay source is not a claimed whole outfit: predicate negative_preset запрещает появление нового full symbolic preset, но не удаляет доказанный прежний exact-native слой. Рецепт не сообщается production matcher. 176 конкретных hidden/alias controls. MNQ1 SHA256 `57fbb7efba2db73de97b073601850a8de1ba0e9c620da74771124135d78c769f`.
2. **288 fractional-logo receipt ID**, независимый source oracle фактических six graphic tee states, two body stacks, 4 dirs. 144 opaque A/B/A, 144 отдельные logo palette alpha127/128/254 controls. У этих 144 действительно *бинарный received alpha*, так как подложка непрозрачна; они проверяют inverse ambiguity, а не тривиальный отказ по альфе входа. Exact IconForge 1.0.3 rule исходного overlay над opaque base: `B + trunc_toward_zero((F-B)*a/255)`, каждый RGB B/F независимо получается `floor(source*palette/255)`. Нельзя заменять это обычным округлением Pillow alpha-composite; отрицательное signed trunc отличается от floor. Полный материал разрешён лишь при доказанном едином точном выводе по всем принятым гипотезам. Negative_full_control не может получить full proof/полный GPU material. MNQ1 SHA256 `8217016818a761cfc7c120d4215539c33f646ede75294b90e6ee0f6373752d4b`.
3. **60 kitty receipt ID**: 20 оригинальных архивных white cases (5 настоящих source phases ×4 direction) и ещё 40 true live hair tint grey/blue. Пинованный исходный raw DMI каждого phase/dir fingerprint сверен с архивным layers.csv и точными исходными target indices l10/l08. Не подменяем raw pre-tinted картинкой. У phases 0/1/3/4 фронт одинаков, а скрытая фаза не установлена: 4 архивных S ×3 tints =12 обязательных неоднозначных negative controls. Phase2 S имеет иной источник; остальные 16 белых ID — целевые, но не автоматически положительные. MNQ1 SHA256 `ecb4746676670cfeafea7df928dd84a3a6abc9b434a6e54e4fdba6a66f294832`.

Всего 972 новые source receipts. Прежние Stage5 464 с графическими Tee также сохраняются для точного before/after продвижения. Source/GPM/MNQ bytes и exact ID не меняются при исправлении renderer.

## Native audit

```sh
python gags_material_matrix.py cpu ../stage5-mod ../recipe-stage6 ../before-cpu.json
python gags_material_matrix.py cpu . ../recipe-stage6 ../after-cpu.json
python gags_material_matrix.py gpu ../recipe-stage6 ../native-before ../before-gpu.json --matcher ../before-cpu.json
python gags_material_matrix.py gpu ../recipe-stage6 ../native-after ../after-gpu.json --matcher ../after-cpu.json
python gags_material_matrix.py compare ../before-gpu.json ../after-gpu.json ../delta-gpu.json
python prepare_kitty_receipts.py audit ../kitty-stage6 ../kitty-native ../kitty-report.json
```

Для fractional fixture тот же CPU/GPU audit. Exact per-ID source proof, GPU atlas/native RGBA, role/cut, stable mesh within same proved fit/cut, complete visible body and Cid. Полные headwear captures, не projection-only: actual four native tinted atlas hashes, role/alpha/native/eye/backing, no approximate/borrowed, geometry stable when only tint changes. Partial/negative controls не считаются новыми полными телами.

Нативные runs выполняются serial chunks с сохранением SHA/CRC всех исходных и кадрами before/after через exact-byte baseline archives; не удаляются предыдущие доказательства и пользовательские файлы. Tester memo checks now identifies schema recipeN and mixed6 receipts, preserves only its own independent cache between cases and restores the actual renderer map after each test; no cross-process hit assumptions.

## Предварительный измеренный CPU (не финальный gate)

Stage5 CPU baseline 0/624, 0/288; промежуточный Stage6 header 11b691…2d88: 244/624 full, 96/288 full, prior recipe5 80→274/464, 0 defects/losses. Coats and some tentative profiles await independent source geometry/visibility/depth proof before final catalog. Current 144 partial pigment controls produced no full proof. Не выдавать эти цифры за Windows.

Точная оставшаяся source очередь на уровне literal worn config/state rows приведена в NEXT_WORN_RECIPE_BATCHES.md. Это технический backlog, не вселенная всего игрового art. Для любой новой геометрии допустим только source-pinned reviewed cut migration на конкретных receipt IDs; blanket lift порогов не используется.

# Stage6 QA — проверенные результаты

Оффлайн CPU, pinned sources and actual D3D9 are separate measures. Pinned Primera source 756b2da5568a2cc42aa68a8c1c3b505f83e68a93. Compiler header 8f89a631290dd4d23dce6eeb438a1a69d9c03ec01c8381d83dbcc74ea91790de. No BYOND, game, world or server launch.

## CPU exact source matrix

| Receipts | Stage5 → Stage6 exact material | Defects |
|---|---:|---:|
| New ordinary624 | 0→248, 124 additional partial profiles | 0 |
| New fractional288 | 0→96, 72 partial profiles | 0 |
| Prior graphic464 | 80→274 | 0 |
| Prior general576 | 354→402 | 0 |
| Prior pilot192 | 76→76 | 0 |
| Prior bartender152 | 114→114 | 0 |
| Prior fit352 | 102→102 | 0 |
| Prior residual224 | 48→48 | 0 |

The prior576 coat receipt cut review concerns only 64 exact native fallback source IDs, with unchanged source GPM/MNQ. It does not authorize changing any previously admitted model. No true partial pigment control is admitted as a full material in Stage6: 144 real IconForge fractional-overlay controls retain binary received alpha, but full source inverse ambiguity is not yet solved.

## Actual Windows D3D9 targeted proof

| Native receipt cohort | Before → after Model | Gain | Loss |
|---|---:|---:|---:|
| New ordinary | 32→280/624 | 248 | 0 |
| New fractional | 0→96/288 | 96 | 0 |
| Animated kitty | 0→30/60 | 30 | 0 |
| Prior graphic | 140→334/464 | 194 | 0 |
| Prior general | 402→450/576 | 48 | 0 |
| Prior legacy | 193→232/396 | 39 | 0 |

Native exact source proof, four cardinal source/GPU atlas hashes, role/cut, native facing, nonzero geometry, 8 camera views and Cid are independently audited. Earlier accepted images and metrics remain unchanged in these cohorts. New source receipt IDs are immutable. Independent raw native evidence for ordinary, fractional, prior graphic and prior general all has zero audit defects.

### Kitty: real hidden body, not a failed source/hat proof

The original 60 receipts cover exactly 5 source phases ×4 native directions ×3 actual tint values. The original/reviewed MNQ1 byte hash is identical: ecb4746676670cfeafea7df928dd84a3a6abc9b434a6e54e4fdba6a66f294832. The source-only geometric CPU proof of 128 body/tint combinations is conditional upon an independently known full body, not 128 production admissions.

* 30 E/W live receipts pass exact whole-body native proof, with expected per-phase faces [137,136,141,135,139].
* 12 common-front S phase 0/1/3/4 receipts have identical received phase pixels and unequal hidden phases. Retain native.
* 18 source-proven headwear receipts (15 N +3 unique phase2 S) cannot prove the full observed body. Human male/female head source S/N bytes are equal while hidden E/W differ. Under exact actual skin tint E(13,10) M=[198,139,96,255], F=[0,0,0,0]; E(18,10) M=[171,108,75,255], F=[198,139,96,255]. W(13,10) M=[171,108,75,255], F=[198,139,96,255]; W(18,10) M=[198,139,96,255], F=[0,0,0,0]. Torso identity supplies no proof of head art. Actual diagnostic shows approximateRoles[E/W]=Body, profile proof0 for all 18, with native facing/extras and cardinal source identity correct. All E/W30 proof1 and approximate0; diagnostic rerun all60 BMP + metrics byte-identical. The revised source-specific oracle explicitly distinguishes 18 hidden-body and 12 ambiguous-phase negatives; strict 30/60 actual audit passes zero defects. No renderer guard weakened.

### Legacy strict 396

Exact source plan changed only 39 actual new admissions, with input binary differing in exactly 39 bytes 0→1 (require_model); all other receipt bytes preserved. New binary SHA256 eee1739d3a407959aa21f7dbf98f6388229769f62e4c84a65f36e2f47b5cf3ec. Before raw strict 193/396; after raw strict 232/396; 202 dynamic proofs +30 static legacy, 1,856/1,856 positive native Cid, zero defects. Full bitmap strict decoding is separately performed on Windows.

Four explicit mixed source groups (wornout/messyworn gamer/ian native-logo palettes) were historically exact static N, and now receive new dynamic S/E/W. The strict test demands all three planned dynamic directions plus independent preserved legacy N with exact native texture. The existing four N proof rows and all 8 camera samples per ID are byte-identical before/after. The dynamic profiles retain all four exact alternate/GPU atlas proofs; static N does not misclaim exact hidden alternates. No broad cycle exception: the four exact N IDs and source conditions are listed in gags_qa.py; all previous cycles and negative controls remain enforced.

## Source denominator and limits

158 declared worn state entries across 106 configs, 138 simple literal/cardinal states, 20 other (5 fractional source alpha,12 blank cardinal,2 unsupported ops,1 animated), 43 selected,1 rival-only,94 simple unreviewed. This is a source recipe denominator, not percentage of all in-game equipment, nor a promise of every possible color profile/body combination. No player/server live validation.


## Полный native gate и дополнительная проверка сочетаний

18 наборов, 7 772 фиксированных ID / 62 176 действительных offscreen D3D9 ракурсов: 5 487 → 6 142 Model (+655, −0). Старые 6 800: 5 455 → 5 736 (+281); новые 972: 32 → 406 (+374). Все прежние 5 487 Model и все 1 630 оставшиеся native BMP попарно SHA-идентичны, 49 136 положительных Cid/opaque, ноль ошибочных направлений/потерянных ролей. Строгие Assistant, Clown, legacy, recipe, fractional и Kitty проверки прошли.

Отдельный реальный комплект 96 сочетаний пальто с обычной формой, юбкой и раздутой формой проверен на том же исходном pin. 44 → 50 (+6, −0), 768 ракурсов, 400 положительных Cid. Все 44 прежде объёмных BMP и 46 оставшихся native BMP побайтно прежние. Строгий CPU/GPU с дополнительными слоями: 0 дефектов. Этот комплект не смешан с основными 7 772 ID; неподтверждённые сочетания сохраняют fallback.
