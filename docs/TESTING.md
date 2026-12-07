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
