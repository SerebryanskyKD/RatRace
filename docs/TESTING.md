# Автоматические тесты RatRace

Тесты зарегистрированы в UE Automation и доступны в Editor Development. `RatRace.Logic` проверяет правила определения победителей без создания мира. `RatRace.World` создаёт временный игровой мир со штатным GameMode, четырьмя локальными контроллерами и процедурной ареной.

| Тест | Сценарий |
| --- | --- |
| `RatRace.Logic.Scoring.Winners` | Нулевой счёт, единственный победитель и ничья |
| `RatRace.World.Match.Lifecycle` | Обратный отсчёт, игра, результаты раунда, итог матча, сброс для нового матча |
| `RatRace.World.Match.Scoring` | Очки выжившим по таймеру, повторное выбытие, защита от повторного начисления |
| `RatRace.World.Match.EliminationAndRecovery` | Видимость, коллизия и движение при выбытии и возврате, досрочное завершение с одним выжившим |
| `RatRace.World.Tail.GrabAndRelease` | Дистанция захвата, взаимные ссылки, конкурирующий захват и восстановление ориентации |
| `RatRace.World.Tail.BreakAtDistance` | Освобождение хвоста при увеличении дистанции |
| `RatRace.World.Tail.EliminatedTarget` | Запрет захвата выбывшей цели. Текущий дефект описан в [BUGS.md](BUGS.md) |
| `RatRace.Task.Teab2b8c0ab4565c5.TelegraphToStrikeSequence` | Телеграф и удар «Кошачьих лап», границы зоны, коллизия и выбытие игроков |
| `RatRace.Task.Teab2b8c0ab4565c5.CadenceAccelerationAndCleanup` | Ускорение ударов до минимального интервала, синхронное завершение раунда, отказ на слишком маленьком полу и повторный запуск во время удара |
| `RatRace.Input.MenuToArenaRecovery` | Восстановление режима ввода (`IgnoreInput=false`, `MouseCaptureMode`, `MouseLockMode`, скрытие курсора), регистрация клавиатурных биндингов Enhanced Input, движение, прыжок, захват/освобождение хвоста, повторный матч и очистка `IMC` после перехода из `UIOnly`-меню с общим `UGameViewportClient` |
| `RatRace.Menu.LobbyIntegrationAndStartGating` | Интеграция `URatRaceLobbySubsystem` с авторским `WBP_MainMenu`, обнаружение 5 карточек, выбор Cat Paws, присоединение/выход (включая середину списка и защиту хоста), готовность/отмена, блокировка кнопки старта и клавиши навигации |
| `RatRace.World.FullGameLoop.TwoThreeFourPlayers` | Полный сквозной цикл для составов из 2, 3 и 4 игроков: `UIOnly`-меню → подтверждённый состав лобби → загрузка арены без автодобавления лишних игроков → совпадение цветов → 3 раунда с «Кошачьими лапами» → итоги матча → повторный матч |
| `RatRace.Task.T77bd94c164353f5d.*` / `RatRace.Task.Ta266034dd5d7f1d1.*` | Возврат в главное меню из `MatchResults`, очистка HUD, контроллеров, `IMC`, `GamepadRouter` и режима ввода, смена состава лобби и повторный запуск арены |
| `RatRace.Task.Tb265654e101d4c81.*` | Конфигурация упаковки Windows (`DefaultGame.ini`, `DefaultEngine.ini`, `MapsToCook`, NonUFS `Movies`), настройки CDO и валидация путей карт |
| `RatRace.Packaging.IoStoreMapValidation` | Регрессия валидации путей карт в IoStore-сборках (непустой путь без расширения `EPackageExtension::EmptyString`), принятие `L_MainMenu`/`L_RatRace` и отклонение не-карт (`WBP_MainMenu`) |
| `RatRace.Packaging.MenuMediaSourceRelativeAndGcSafe` | Регрессия относительного пути `./Movies/RatRaceMenuBackground.mp4` в сохранённом `UFileMediaSource`, валидация `MP_Menu`/`MP_Menu_Video` и восстановление кэша `ResolvedFullPath` через `SetFilePath` |
| `RatRace.Lobby.RematchPreservesAndMenuResetsRoster` | Разделение повторного матча (сохранение состава, локальных игроков и цветов при сбросе счёта) и возврата в меню (удаление лишних `ULocalPlayer`, сброс готовности/подтверждённого состава/мини-игры), цикл 4 → 2 → 3 игрока |
| `RatRace.Pause.OpenResumeTimersAndInputRecovery` | Биндинги паузы (`Esc` / `Gamepad Start`) без конфликтов с `ReturnToMenu`, заморозка игрового таймера и таймера атак «Кошачьих лап», навигация `SRatRacePauseMenu` и восстановление `GameOnly`-ввода и движения после продолжения |
| `RatRace.Pause.ExitFromAllPhasesAndCleanup` | Выход из матча через меню паузы с подтверждением в фазах `Countdown`, `Playing`, `RoundResults` (очистка угроз, таймеров, захвата хвоста, HUD, лишних игроков), отклонение невалидной карты и блокировка паузы в `MatchResults` |
| `RatRace.Pause.ExitMidMatchAndRelaunchWithNewRoster` | Сквозной сценарий прерывания матча на 4 игроков через паузу во время активного раунда → возврат в меню (1 игрок, мир снят с паузы) → сбор нового состава на 2 игроков → запуск арены с новым составом и восстановленным вводом |
| `RatRace.Plague.InitialSelectionAndVisuals` | Привязка `Card_MiniGame02` к `L_PlagueRat` (`ARatRacePlagueMode`), сохранность пустых незавершённых карточек 3–5, отсутствие атак «Кошачьих лап», выбор ровно одного заражённого, визуальные маркеры при сохранении цвета игрока, ускорение, цветовая тема арены и HUD |
| `RatRace.Plague.BiteDistanceTransferStunAndCooldown` | Ограничение дистанции укуса (`BiteRadius`), передача роли по `E` / `RT`, отсутствие конфликта с захватом хвоста, оглушение (1,0 с) с блокировкой движения/укуса, задержка повторного укуса (1,25 с) против мгновенной переброски и восстановление управления |
| `RatRace.Plague.RoundTimerScoringAndResetBetweenRounds` | Завершение раунда по таймеру (45 с), выбытие оставшегося заражённого (0 очков), +1 очко здоровым крысам, очистка заражения/оглушения/скорости между раундами, итоги 3 раундов и повторный матч |
| `RatRace.Plague.RosterSizesTwoThreeFourAndMenuSelection` | Выбор обеих мини-игр («Кошачьи лапы» и «Чумная крыса») с отображением названий и правил в лобби, запуск и подсчёт очков для 2, 3 и 4 игроков |
| `RatRace.Plague.PauseMenuAndCrossModeIsolation` | Полный сквозной сценарий: «Кошачьи лапы» (2 игрока) → меню → «Чумная крыса» (3 игрока) → пауза с заморозкой таймеров раунда/оглушения/перезарядки → продолжение → выход через паузу → «Кошачьи лапы» (4 игрока) без утечек состояния заражения |
| `RatRace.Plague.PackagingAndIoStoreConfig` | Наличие `/Game/coop/maps/L_PlagueRat` в `MapsToCook` (`DefaultGame.ini`) и валидация пути карты для редактора и IoStore |
| `RatRace.Rotation.ShuffleBagAndPoolFiltering` | Пустой/одиночный/2- и 3-игровой пулы `FRatRaceShuffleBag` без повторов на стыке циклов, детерминизм по seed и фильтрация `BuildRotationPool` |
| `RatRace.Rotation.GameInstanceStateAndGuards` | Переходы состояния Random Match в `UCoopGameInstance`, однократная фиксация очков за раунд, откат при отказе перехода и сброс при возврате в меню |
| `RatRace.Rotation.LobbySelectionAndStartGating` | Кнопка `Random Match (M)` и клавиша `M` в `URatRaceLobbySubsystem`, отображение режима/правил, блокировка старта до готовности 2+ игроков и переключение обратно на карточки мини-игр |
| `RatRace.Rotation.EndToEndMultiRoundCrossModeAndRematch` | Сквозной 3-раундовый Random Match между `ARatRaceGameMode` и `ARatRacePlagueMode` с переносом счёта, отсутствием повторов подряд, `MatchModeLabel` в HUD, итогом матча и повторным матчем |
| `RatRace.Rotation.PauseExitClearsRotationAndAllowsSingleMode` | Выход через меню паузы во время Random Match сбрасывает ротацию и лобби; последующий одиночный матч `Cat Paws` запускается без утечки состояния Random Match |

## Результаты Windows v5 (#21)

- Сохранённый отчёт UE Automation содержит 45/45 пройденных тестов `RatRace` (19 без предупреждений, 26 с предупреждениями, 0 провалов). Сохранены 40 прежних тестов и добавлены 5 тестов `RatRace.Rotation.*`.
- Журналы дымовой проверки подтверждают запуск `L_MainMenu`, `L_RatRace` и `L_PlagueRat` и штатный выход упакованной сборки. Отчёты находятся в `RatRaceTools\Reports\Issue21-Automation-20261221-002004` и `RatRaceTools\Reports\Issue21-Smoke-v5`.
- Владелец подтвердил 28/28 ручных проверок без провалов (меню и лобби 5/5, ротация 10/10, изоляция 3/3, завершение и повторный запуск 10/10). Физические геймпады остаются непроверенными (#5 и #20).

## Запуск тестов

После сборки `RatRaceEditor Win64 Development` выберите ветку `RatRace` в окне Test Automation редактора или запустите `UnrealEditor-Cmd.exe` из PowerShell. Укажите внешний каталог для отчёта и журнала.

```powershell
$report = Join-Path 'C:\Users\Lenovo\RatRaceTools\Reports' ("ManualAutomation-" + (Get-Date -Format yyyyMMdd-HHmmss))
$null = New-Item -ItemType Directory -Path $report
$options = @(
    "$PWD\RatRace.uproject", '/Engine/Maps/Entry', '-unattended', '-nullrhi', '-nosound', '-nop4',
    '-ddc=InstalledNoZenLocalFallback',
    '-ExecCmds=Automation RunTests RatRace', '-TestExit=Automation Test Queue Empty',
    "-ReportExportPath=$report", "-abslog=$(Join-Path $report 'Unreal.log')"
)
& 'C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' @options
```

Для отдельной группы подставьте `RatRace.Logic`, `RatRace.World.Match` или `RatRace.World.Tail`. Фильтры можно объединить знаком `+`. Проверяйте число выполненных тестов и результаты по каждому имени в `index.json`. Отсутствие результатов означает, что проверка не состоялась.

Эти сценарии проверяют C++ в игровом мире. Карты проекта, подключения Blueprint, отрисовка, меню и физические устройства ввода требуют отдельных проверок.
