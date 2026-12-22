# Реестр активов

Список составлен без изменения бинарных ассетов. Наличие объекта в списке не подтверждает его работоспособность, содержимое, качество или фактическое использование в игре.

## Карты

| Файл | Статус инвентаризации |
|---|---|
| `Content/UI/Maps/L_MainMenu.umap` | Карта меню; `GameModeBase`, `BP_MainMenuBootstrap`, фоновое видео `RatRaceMenuBackground.mp4` и локальное лобби подтверждены. |
| `Content/coop/maps/L_RatRace.umap` | Игровая карта мини-игры «Кошачьи лапы» (`ARatRaceGameMode`, процедурная арена `ARatRaceArenaBuilder`). |
| `Content/coop/maps/L_PlagueRat.umap` | Игровая карта мини-игры «Чумная крыса» (`ARatRacePlagueMode`, процедурная арена с отдельной палитрой и случайными точками спавна). |
| `Content/coop/maps/L_TugOfWar.umap` | Игровая карта мини-игры «Перетягивание каната» (`ARatRaceTugMode`, процедурная арена `ARatRaceTugArena` с 3-секционными платформами и канатом; задана через `GameModeMapPrefixes` в `DefaultEngine.ini`). |
| `Content/coop/maps/L_CoopTest.umap` | Тестовая карта; состав акторов не просмотрен. |
| `Content/coop/maps/MainMap.umap` | Дополнительная карта; назначение не подтверждено. |

## Blueprint и интерфейс

| Файлы | Назначение по имени |
|---|---|
| `Content/UI/Blueprints/BP_MainMenuBootstrap.uasset` | Запуск и настройка меню. Граф узлов не проверен. |
| `Content/UI/Blueprints/WBP_MainMenu.uasset` | Главное меню; активны карточки 1–3 (`Cat Paws`, `Plague Rat`, `Tug of War`), карточки 4–5 остаются заблокированными заглушками. |
| `Content/UI/Blueprints/WBP_MiniGameCard.uasset` | Карточка мини-игры. Применение не подтверждено. |
| `Content/UI/Blueprints/WBP_PlayerJoinedToast.uasset` | Уведомление о подключении игрока. Поведение не проверено. |
| `Content/coop/Blueprints/BP_Character.uasset` | Игровой персонаж; зависимость от C++ и актуальность не проверены. |
| `Content/coop/Blueprints/BP_CoopGameInstance.uasset` | GameInstance для кооператива; содержимое не проверено. |
| `Content/coop/Blueprints/BP_CoopGameMode.uasset`, `BP_GameMode.uasset` | Игровые режимы; классы родителей и уровни применения не проверены. |
| `Content/coop/Blueprints/BP_CoopPlayerController.uasset` | Контроллер игрока; граф не проверен. |

## Действия ввода

- `Content/coop/Input/IA_Jump.uasset`
- `Content/coop/Input/IA_Move.uasset`
- `Content/coop/Input/IMC_CoopDefault.uasset`

Настоящая схема ввода в C++ также создаёт Input Action и Mapping Context во время выполнения. Использование перечисленных ассетов игровым контроллером необходимо проверить в редакторе.

## Медиа и звук

| Файлы | Доступные сведения |
|---|---|
| `Content/Movies/RatRaceMenuBackground.mp4` | Видео меню, 10.9 MB. Включено как NonUFS; воспроизведение подтверждено в Windows v2–v8. |
| `Content/UI/Audio/SM_MenuSettings.uasset` | Аудиоресурс; тип и настройки проверить в редакторе. |
| `Content/UI/Audio/SW_UI_Click_PCM.uasset`, `SW_UI_Click_Ready.uasset`, `SW_UI_Click_Replacement.uasset`, `SW_UI_Click_Valid.uasset` | Ресурсы с именами звуков UI; привязки и звучание не проверены. |
| `Content/UI/Audio/d932363d-cd06-4287-91db-74f7d4454412.uasset` | Тип актива по имени файла не установлен; размер 20.2 MB. |
| `Content/UI/Media/MP_Menu.uasset`, `MP_Menu_Video.uasset`, `51f1949d-6bd9-4c27-9bd0-db6afb5e88e9.uasset` | Ресурсы медиа; ссылки на видео и настройки не просмотрены. |

## Персонажи Windows v9

| Пакеты в `Content/RatRaceArt/Characters` | Содержимое |
|---|---|
| `Rat/Meshes` | `SK_Rat`, `SK_Scarf` и общий `SK_Rat_Skeleton` (39 костей, корень `root`). |
| `Plague/Meshes` | `SK_Rat_Plague` со спорами и общим скелетом. |
| `Rat/Animations` | 16 последовательностей `A_Rat_*` с частотой 30 FPS. В игре используются `Idle`, `Walk`, `Run`, `Jump`, `Fall`, `Land`, `Grab`, `Tug`, `Balance`, `Stunned` и `Victory`. В пакете также доступны `Carry`, `Punch`, `PickUp`, `Throw` и `Slide`. |
| `Rat/Materials` | `M_RatColor` и 18 экземпляров `MI_Rat_*` на основе линейных RGBA из манифестов. Слот `Scarf \| Cloth` получает динамический экземпляр для каждого персонажа. |

Источник — комплект `RatRace_Assets`, переданный техническим художником для интеграции по заданию владельца. SHA‑256 всех 60 распакованных FBX совпали с `Manifest.json` и `Kit.json`. В комплекте отсутствует отдельная декларация авторства или лицензии. Условия дальнейшего распространения требуют подтверждения правообладателя.

Два меша крысы содержат по 12 морфов век. Кривые `Idle`, `Land`, `Stunned` и `Victory` импортированы из FBX и сверены с пиковыми значениями `Blink.csv`. Шарф наследует позу через Leader Pose. Число треугольников LOD0 по данным поставки — 34 224 (крыса), 37 996 (заражённая) и 6 208 (шарф). Поставленные LOD отсутствуют.

## Дополнительно

`Content/test_HLOD0_Instancing.uasset` — тестовый актив неясного текущего назначения. `RatRace.png` — изображение в корне проекта; его применение не проверено.

Арены и угрозы процедурно формируются в `Source/RatRace` из базовых мешей и материалов UE. Упрощённая модель персонажа служит резервом при отсутствии комплекта визуальных ресурсов.

Правила Git LFS применяются к `.uasset`, `.umap` и MP4 меню. Бинарные пакеты сохраняются штатными средствами Unreal Editor.
