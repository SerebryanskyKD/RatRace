# Среда разработки

Проверено 16 декабря 2026 года (историческая ревизия) и обновлено 21 декабря 2026 года (`v0.1.0-alpha.3`, Windows v8).

## Актуальное обновление (21 декабря 2026 года)

- Последний опубликованный игровой релиз: [`v0.1.0-alpha.3`](https://github.com/SerebryanskyKD/RatRace/releases/tag/v0.1.0-alpha.3) (PR [#30](https://github.com/SerebryanskyKD/RatRace/pull/30), тег на `719d1fb`, реализация `3da06a5`); документация обновлена в PR [#31](https://github.com/SerebryanskyKD/RatRace/pull/31) (`dev` `1288d52`, `main` `efa1d5e`).
- `Config/DefaultEngine.ini` переведён в v7/v8 на оптимизированный DX12-профиль под Radeon 780M: `r.AntiAliasingMethod=1` (FXAA), отключены Lumen GI/Reflections, Ray Tracing, Mesh Distance Fields, Substrate, VSM, SkinCache и Motion Blur; 2-каскадный CSM и однократный захват `ASkyLight`. Подробнее: [PERFORMANCE.md](PERFORMANCE.md) и [BUILD.md](BUILD.md).
- `GameInstanceClass=/Script/RatRace.CoopGameInstance`, `MapsToCook` содержит 4 карты (`L_MainMenu`, `L_RatRace`, `L_PlagueRat`, `L_TugOfWar`).

## Историческая проверка (фактическая дата 16 декабря 2026 года; коммиты `1a03fd8` / `1fbc4f6`, опубликованная дата 2026-11-29)

## Проект и ветка

- Проект: `RatRace`, Unreal Engine Project Association `5.7`.
- Рабочая ветка: `dev`.
- Последний локальный коммит на момент обследования: `9db6504 Integrate round scoring`.
- Корень: `<RepoRoot>` (переносимый путь).
- Процессор, графика и память по предоставленной конфигурации: AMD Ryzen 7 8845H, AMD Radeon 780M, 32 ГБ ОЗУ.
- `Source/RatRace/RatRace.Build.cs` подключает `Core`, `CoreUObject`, `Engine`, `InputCore`, `EnhancedInput` и, для Editor, `ApplicationCore`, `Slate`, `SlateCore`.
- В `.uproject` включены EnhancedInput и встроенный ModelingToolsEditorMode. Другие сторонние плагины проектом не заявлены.

## Unreal Engine и инструменты сборки

| Компонент | Результат |
|---|---|
| Unreal Engine | `C:\Program Files\Epic Games\UE_5.7` |
| Версия из `Engine/Build/Build.version` | Unreal Engine 5.7.4, changelist 51494982 |
| Editor | `Engine/Binaries/Win64/UnrealEditor.exe` существует |
| Headless editor | `Engine/Binaries/Win64/UnrealEditor-Cmd.exe` существует |
| UnrealBuildTool | DLL и `Engine/Build/BatchFiles/Build.bat` существуют |
| Visual Studio | Community 2022, версия 17.14.37614.0, установлен компонент VC x86/x64 |
| MSVC | 14.44, компилятор `cl.exe` и компоновщик `link.exe` доступны |
| Windows SDK | SDK 10.0.22621.0 и 10.0.26100.0 обнаружены |
| MSBuild | Visual Studio MSBuild 17.14 присутствует |
| .NET SDK, поставляемый движком | `Engine/Binaries/ThirdParty/DotNet/8.0.412/win-x64`, версия 8.0.412 |

Исходная сборка проекта завершилась успешно за 34,22 с с кодом выхода 0.

## Графика и настройка производительности

`Config/DefaultEngine.ini` задаёт DX12, SM6 и ray tracing, включая `r.RayTracing=True`; также включены динамическое глобальное освещение, отражения и Substrate. Ожидаемые FPS и время GPU не замерялись. Для 780M следует исходить из показателей профилирования, учитывать время построения шейдеров и сохранять доступ к настройкам качества.

## Карты по умолчанию

`Config/DefaultEngine.ini` указывает `/Game/UI/Maps/L_MainMenu` как карту новой игры и `/Game/coop/maps/L_RatRace` как карту запуска редактора. Активный GameMode указан как `/Script/RatRace.RatRaceGameMode`, split screen отключён. Само наличие сериализованной карты не подтверждает корректное открытие или соответствие её содержимого настройкам.

## Git LFS

Установлен Git LFS 3.6.1. Все 28 бинарных ассетов `.uasset`, `.umap` и MP4, включая тестовые файлы, присутствуют в его реестре.
