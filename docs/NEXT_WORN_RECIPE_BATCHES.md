# Следующие проверяемые Stage6+ партии (source triage, не готовая поддержка)

После Stage5 полная инвентаризация literal worn DM references остаётся на том же source pin. 158 объявленных config/state rows из 106 resolved literal worn типов, 138 simple binary cardinal, 31 positive-reviewed, 1 rival-only, 106 оставшихся simple и 20 non-simple. Это отдельный знаменатель от 754 all-registry recipe rows (туда входят другие конфигурации) и от статических wardrobe DMI. Эта таблица не утверждает, что один state соответствует одному пригодному 3D-телу. У точного wide fancy_hat уже может появиться отдельная статическая геометрия, но его произвольный GAGS цвет требует собственного доказательства.

## Приоритет

1. **Длинные верхние слои и объемные профили** (trenchcoat/trenchcoat_t, fancy_coat, jacket_oversized): четыре преднамеренно отложенных в Stage4 state. Сначала доказать фактическую нижнюю кромку, совместимость alpha/overlap и видимый натуральный контур со стойкой/ходьбой; не подменять более длинное пальто коротким Jacket/каноническим Labcoat. Положительный legacy aug не даёт разрешения на новую произвольную palette. Включить обычные Jacket и Labcoat в неизменный negative/regression control.
2. **Обычные юбки и комплекты с юбкой** (buttondown_skirt, plaidskirt, cardiganskirt, turtleskirt, seifuku): существующий Skirt cut — лишь первоначальный кандидат, а не автоматический допуск. Проверить RAW и реальный female mask, роль Uniform, область ниже кромки, открытые ноги и реальные аксессуары. У каждого рецепта проверять скрытую пряжку и альтернативный fit/alt state. Старый jumpskirt остаётся контрольным. Не расширять на _d обычной человеческой геометрией.
3. **Новые простые outer-фасоны**: jacket_lawyer/{normal,t}, далее hoodie_pullover/zipup и зимние пальто. Для hood/worn control отдельно проверить одежду головы, волосы, глаза/маску и слой тела. Возможная source ambiguity у сложной многослойной одежды не решается только названием куртки.
4. **Графические Tee**: текущие 6 source states уже positive-reviewed, но различные скрытые pigment/fit/alpha witnesses не дают полный круг для выбранных палитр. Добавить отдельную проверку точной арифметики source overlay и неизвестной fractional *palette* alpha, не смешивать со статической альфой DMI. В исходном inventory эти raw recipes simple binary-cardinal; это не доказательство, что все неизвестные каналы/перекрытия полностью разрешены. Никакого ослабления hidden-slot veto.
5. **Headwear, Mask, Neck/Accessories**: сохранять отдельные профили и source role conflict. У beanie/beret/fedora и головных уборов с toggles сначала exact source census и профиль. У bandana/facescarf и breathscarf обязателен исходный слой перекрытия лица/глаз/волос, а не только material. У плащей/scarf/waistcoat/sweatervest — проверить attachment/order и геометрию; 11 масок и 24 head-source rows не считать обычными Uniform.
6. **Digitigrade и специализированные тела**: 11 простых _d source rows отделяются; это другая фактическая посадка. Нужны реальные body receipts и профили. Не использовать обычное human M/F как доказательство другого вида. Один cleric_mace вне одежды держать вне humanoid wardrobe scope.
7. **Непростые 20**: отдельно exact supported operations (fractional source alpha — 5, blank cardinal — 12, unsupported operator — 2, animated/noncardinal — 1). Сначала реальная source compositing semantics и receipts, затем новые безопасные geometry controls. Без догадок по невидимому.

## Полная остаточная ведомость simple state rows

Все перечисленные state key из независимой пинованной инвентаризации Stage5, не из предположений по имени предмета. Это очередь проверок; приоритетный набор выбирается по реальной source qualification и отсутствию потерь.

### accessories: 2

- `sweatervest/worn:sweatervest`
- `waistcoat/worn:waistcoat`

### feet: 1

- `jester_shoes/worn:jester_map`

### head: 24

- `beanie/worn:beanie`
- `beret/worn:beret`
- `beret/worn:beret_flat`
- `beret_badge/worn:beret_badge`
- `breathscarf/worn:breathscarf`
- `breathscarf/worn:breathscarf_up`
- `fancy_hat/worn:fancy_hat`
- `fedora/worn:fedora_greyscale`
- `festive_hat/worn:xmashat_grey`
- `football_helmet/worn:football_helmet`
- `hoodie_pullover_hood/worn:hood_pullover`
- `hoodie_zipup_hood/worn:hood_zipup`
- `hoodie_zipup_hood/worn:hood_zipup_t`
- `jester_hat/worn:jester_map`
- `jester_hat_alt/worn:jester_alt`
- `lizard_hat/worn:lizard_hat`
- `maid_headband/worn:maid`
- `party_hat/worn:party_hat`
- `santa_hat/worn:santa_hat`
- `stealth_cloak_hood/worn:stealth_cloak`
- `ushanka/worn:ushanka_gagdown`
- `ushanka/worn:ushanka_gagup`
- `winter_hoods/worn:hood_winter`
- `witch_hat/worn:witch_hat`

### mask: 11

- `bandana/skull/worn:bandskull`
- `bandana/skull/worn:bandskull_up`
- `bandana/striped/worn:bandstriped`
- `bandana/striped/worn:bandstriped_up`
- `bandana/worn:bandana`
- `bandana/worn:bandana_up`
- `carnival_mask_feather/worn:feather`
- `carnival_mask_triangles/worn:triangles`
- `facescarf/worn:facescarf`
- `facescarf/worn:facescarf_up`
- `kitsune/worn:kitsune_up`

### neck: 6

- `colorable_cloak/worn:color_cloak`
- `infinity_scarf/worn:infinity_scarf`
- `robe_cape/worn:robe_cape`
- `scarf/worn:large_scarf`
- `scarf/worn:scarf`
- `stealth_cloak/worn:stealth_cloak`

### other: 1

- `cleric_mace:default`

### suits: 24

- `ctf_light/worn:light`
- `ctf_standard/worn:standard`
- `fancy_coat/worn:fancy_coat`
- `football_armor/worn:football_armor`
- `heck_suit/worn:hostile_env`
- `heck_suit/worn:hostile_env_t`
- `hoodie_pullover/worn:pullover`
- `hoodie_pullover/worn:pullover_t`
- `hoodie_zipup/worn:zipup`
- `hoodie_zipup/worn:zipup_hood`
- `hoodie_zipup/worn:zipup_hood_t`
- `hoodie_zipup/worn:zipup_t`
- `jacket_lawyer/worn:jacket_lawyer`
- `jacket_lawyer/worn:jacket_lawyer_t`
- `jacket_oversized/worn:jacket_oversized`
- `mothcoat/worn:mothcoat`
- `mothcoat_winter/worn:mothcoat_winter`
- `overalls/worn:overalls`
- `suspenders/worn:suspenders`
- `suspenders/worn:suspenders_t`
- `trenchcoat/worn:trenchcoat`
- `trenchcoat/worn:trenchcoat_t`
- `winter_coats/worn:coatwinter`
- `winter_coats/worn:coatwinter_t`

### under: 37

- `buttondown_shorts/worn:buttondown_shorts_d`
- `buttondown_skirt/worn:buttondown_skirt`
- `buttondown_skirt/worn:buttondown_skirt_d`
- `buttondown_slacks/worn:buttondown_slacks_d`
- `cardiganskirt/worn:cardiganskirt`
- `carnival_dress_corset/worn:dress_corset`
- `carnival_formal/worn:formal`
- `carnival_jacket/worn:jacket`
- `eth_tunic/worn:eth_tunic`
- `evening_dress/worn:evening_gown`
- `football_suit/worn:football_suit`
- `gi/worn:martial_arts_gi`
- `gi/worn:martial_arts_gi_goku`
- `jeans/worn:jeans_d`
- `jester_suit/worn:jester_map`
- `jester_suit_alt/worn:jester_alt`
- `jumpsuit/prison/worn:jumpskirt_d`
- `jumpsuit/prison/worn:jumpsuit_d`
- `jumpsuit/worn:jumpskirt_d`
- `jumpsuit/worn:jumpsuit_d`
- `maid/worn:maid`
- `plaidskirt/worn:plaidskirt`
- `plaidskirt/worn:plaidskirt_d`
- `sailor_dress/worn:sailor_dress`
- `seifuku/worn:seifuku`
- `seifuku/worn:seifuku_d`
- `slacks/worn:slacks_d`
- `striped_dress/worn:stripeddress`
- `sundress/worn:sundress`
- `tango/worn:tango`
- `trek/worn:trek_ent`
- `trek/worn:trek_next`
- `trek/worn:trek_tos`
- `trek/worn:trek_tos_com`
- `trek/worn:trek_tos_sec`
- `trek/worn:trek_voy`
- `turtleskirt/worn:turtleskirt`
