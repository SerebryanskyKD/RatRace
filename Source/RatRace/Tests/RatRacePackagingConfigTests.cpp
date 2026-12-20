#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "../CoopGameInstance.h"
#include "../RatRaceCharacter.h"
#include "../RatRaceGameMode.h"
#include "../RatRaceHUD.h"
#include "../RatRacePlayerController.h"
#include "CoreGlobals.h"
#include "FileMediaSource.h"
#include "MediaPlayer.h"
#include "MediaTexture.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/UnrealType.h"

namespace
{
	constexpr EAutomationTestFlags PackagingTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	FString ExtractIniStructFieldValue(const FString& StructValue, const FString& FieldName)
	{
		const FString Prefix = FieldName + TEXT("=");
		const int32 PrefixIdx = StructValue.Find(Prefix, ESearchCase::IgnoreCase, ESearchDir::FromStart);
		if (PrefixIdx == INDEX_NONE)
		{
			return FString();
		}

		FString Tail = StructValue.Mid(PrefixIdx + Prefix.Len()).TrimStart();
		if (Tail.StartsWith(TEXT("\"")))
		{
			Tail.RightChopInline(1);
			int32 ClosingQuote = INDEX_NONE;
			if (Tail.FindChar(TEXT('"'), ClosingQuote))
			{
				return Tail.Left(ClosingQuote).TrimStartAndEnd();
			}
			return Tail.TrimStartAndEnd();
		}

		int32 EndIdx = Tail.Len();
		for (int32 Idx = 0; Idx < Tail.Len(); ++Idx)
		{
			if (Tail[Idx] == TEXT(',') || Tail[Idx] == TEXT(')'))
			{
				EndIdx = Idx;
				break;
			}
		}
		return Tail.Left(EndIdx).TrimStartAndEnd();
	}

	bool IniFileHasSection(const TArray<FString>& Lines, const FString& SectionHeader)
	{
		for (const FString& RawLine : Lines)
		{
			if (RawLine.TrimStartAndEnd().Equals(SectionHeader, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}

	int32 CountIniKeyOccurrencesInSection(
		const TArray<FString>& Lines,
		const FString& SectionHeader,
		const FString& KeyPrefix)
	{
		bool bInSection = false;
		int32 Count = 0;
		for (const FString& RawLine : Lines)
		{
			const FString Trimmed = RawLine.TrimStartAndEnd();
			if (Trimmed.IsEmpty() || Trimmed.StartsWith(TEXT(";")) || Trimmed.StartsWith(TEXT("#")))
			{
				continue;
			}

			if (Trimmed.StartsWith(TEXT("[")) && Trimmed.EndsWith(TEXT("]")))
			{
				bInSection = Trimmed.Equals(SectionHeader, ESearchCase::IgnoreCase);
				continue;
			}

			if (bInSection && Trimmed.StartsWith(KeyPrefix, ESearchCase::IgnoreCase))
			{
				++Count;
			}
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceWindowsPackagingConfigAndMapsTest,
	"RatRace.Task.Tb265654e101d4c81.WindowsPackagingConfigAndMaps",
	PackagingTestFlags)

bool FRatRaceWindowsPackagingConfigAndMapsTest::RunTest(const FString& Parameters)
{
	const FString ProjectDir = FPaths::ProjectDir();
	const FString DefaultGameIniPath = FPaths::Combine(ProjectDir, TEXT("Config/DefaultGame.ini"));
	const FString DefaultEngineIniPath = FPaths::Combine(ProjectDir, TEXT("Config/DefaultEngine.ini"));
	const FString PackageScriptPath = FPaths::Combine(ProjectDir, TEXT("Scripts/PackageWindowsDemo.ps1"));

	TArray<FString> DefaultGameLines;
	if (!TestTrue(TEXT("Config/DefaultGame.ini exists and loads"),
		FFileHelper::LoadFileToStringArray(DefaultGameLines, *DefaultGameIniPath)))
	{
		return false;
	}

	TArray<FString> DefaultEngineLines;
	if (!TestTrue(TEXT("Config/DefaultEngine.ini exists and loads"),
		FFileHelper::LoadFileToStringArray(DefaultEngineLines, *DefaultEngineIniPath)))
	{
		return false;
	}

	TestTrue(TEXT("DefaultGame.ini contains [/Script/UnrealEd.ProjectPackagingSettings]"),
		IniFileHasSection(DefaultGameLines, TEXT("[/Script/UnrealEd.ProjectPackagingSettings]")));
	TestTrue(TEXT("DefaultGame.ini contains [/Script/EngineSettings.GeneralProjectSettings]"),
		IniFileHasSection(DefaultGameLines, TEXT("[/Script/EngineSettings.GeneralProjectSettings]")));

	const TCHAR* PackagingSection = TEXT("/Script/UnrealEd.ProjectPackagingSettings");
	TArray<FString> MapsToCookRaw;
	GConfig->GetArray(PackagingSection, TEXT("MapsToCook"), MapsToCookRaw, GGameIni);
	TestTrue(TEXT("MapsToCook is non-empty"), MapsToCookRaw.Num() >= 2);

	TArray<FString> CookedMapPaths;
	for (const FString& Entry : MapsToCookRaw)
	{
		const FString MapPath = ExtractIniStructFieldValue(Entry, TEXT("FilePath"));
		TestFalse(FString::Printf(TEXT("MapsToCook entry has non-empty FilePath: %s"), *Entry), MapPath.IsEmpty());
		if (!MapPath.IsEmpty())
		{
			CookedMapPaths.Add(MapPath);

			FString DiskFilename;
			const bool bExistsOnDisk = FPackageName::IsValidLongPackageName(MapPath) &&
				FPackageName::DoesPackageExist(MapPath, &DiskFilename) &&
				FPaths::GetExtension(DiskFilename, true) == FPackageName::GetMapPackageExtension();
			TestTrue(FString::Printf(TEXT("MapsToCook entry resolves to existing .umap: %s"), *MapPath), bExistsOnDisk);
		}
	}

	TestTrue(TEXT("MapsToCook explicitly includes /Game/UI/Maps/L_MainMenu"),
		CookedMapPaths.Contains(TEXT("/Game/UI/Maps/L_MainMenu")));
	TestTrue(TEXT("MapsToCook explicitly includes /Game/coop/maps/L_RatRace"),
		CookedMapPaths.Contains(TEXT("/Game/coop/maps/L_RatRace")));

	for (const FString& MapPath : CookedMapPaths)
	{
		TestFalse(FString::Printf(TEXT("MapsToCook excludes prototype map L_CoopTest: %s"), *MapPath),
			MapPath.Contains(TEXT("L_CoopTest"), ESearchCase::IgnoreCase));
		TestFalse(FString::Printf(TEXT("MapsToCook excludes prototype map MainMap: %s"), *MapPath),
			MapPath.Contains(TEXT("MainMap"), ESearchCase::IgnoreCase));
	}

	bool bUsePakFile = false;
	TestTrue(TEXT("UsePakFile is configured"), GConfig->GetBool(PackagingSection, TEXT("UsePakFile"), bUsePakFile, GGameIni));
	TestTrue(TEXT("UsePakFile is True"), bUsePakFile);

	bool bUseIoStore = false;
	TestTrue(TEXT("bUseIoStore is configured"), GConfig->GetBool(PackagingSection, TEXT("bUseIoStore"), bUseIoStore, GGameIni));
	TestTrue(TEXT("bUseIoStore is True"), bUseIoStore);

	bool bCookAll = true;
	TestTrue(TEXT("bCookAll is configured"), GConfig->GetBool(PackagingSection, TEXT("bCookAll"), bCookAll, GGameIni));
	TestFalse(TEXT("bCookAll is False"), bCookAll);

	TArray<FString> NonUfsDirsRaw;
	GConfig->GetArray(PackagingSection, TEXT("DirectoriesToAlwaysStageAsNonUFS"), NonUfsDirsRaw, GGameIni);
	bool bHasMoviesDir = false;
	for (const FString& Entry : NonUfsDirsRaw)
	{
		if (ExtractIniStructFieldValue(Entry, TEXT("Path")).Equals(TEXT("Movies"), ESearchCase::IgnoreCase))
		{
			bHasMoviesDir = true;
			break;
		}
	}
	TestTrue(TEXT("DirectoriesToAlwaysStageAsNonUFS includes Movies"), bHasMoviesDir);

	bool bStartInVR = true;
	TestTrue(TEXT("bStartInVR is configured"),
		GConfig->GetBool(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("bStartInVR"), bStartInVR, GGameIni));
	TestFalse(TEXT("bStartInVR is False"), bStartInVR);

	FString GameDefaultMap;
	TestTrue(TEXT("GameDefaultMap is configured"),
		GConfig->GetString(TEXT("/Script/EngineSettings.GameMapsSettings"), TEXT("GameDefaultMap"), GameDefaultMap, GEngineIni));
	TestEqual(TEXT("GameDefaultMap points to L_MainMenu"),
		GameDefaultMap, FString(TEXT("/Game/UI/Maps/L_MainMenu.L_MainMenu")));

	FString GlobalDefaultGameMode;
	TestTrue(TEXT("GlobalDefaultGameMode is configured"),
		GConfig->GetString(TEXT("/Script/EngineSettings.GameMapsSettings"), TEXT("GlobalDefaultGameMode"), GlobalDefaultGameMode, GEngineIni));
	TestEqual(TEXT("GlobalDefaultGameMode points to RatRaceGameMode"),
		GlobalDefaultGameMode, FString(TEXT("/Script/RatRace.RatRaceGameMode")));

	FString GameInstanceClass;
	TestTrue(TEXT("GameInstanceClass is configured"),
		GConfig->GetString(TEXT("/Script/EngineSettings.GameMapsSettings"), TEXT("GameInstanceClass"), GameInstanceClass, GEngineIni));
	TestEqual(TEXT("GameInstanceClass points to CoopGameInstance"),
		GameInstanceClass, FString(TEXT("/Script/RatRace.CoopGameInstance")));

	bool bUseSplitscreen = true;
	TestTrue(TEXT("bUseSplitscreen is configured"),
		GConfig->GetBool(TEXT("/Script/EngineSettings.GameMapsSettings"), TEXT("bUseSplitscreen"), bUseSplitscreen, GEngineIni));
	TestFalse(TEXT("bUseSplitscreen is False"), bUseSplitscreen);

	FString DefaultGraphicsRHI;
	TestTrue(TEXT("DefaultGraphicsRHI is configured"),
		GConfig->GetString(TEXT("/Script/WindowsTargetPlatform.WindowsTargetSettings"), TEXT("DefaultGraphicsRHI"), DefaultGraphicsRHI, GEngineIni));
	TestEqual(TEXT("DefaultGraphicsRHI is DX12"),
		DefaultGraphicsRHI, FString(TEXT("DefaultGraphicsRHI_DX12")));

	TArray<FString> D3D12ShaderFormats;
	GConfig->GetArray(TEXT("/Script/WindowsTargetPlatform.WindowsTargetSettings"), TEXT("D3D12TargetedShaderFormats"), D3D12ShaderFormats, GEngineIni);
	TestTrue(TEXT("WindowsTargetSettings targets PCD3D_SM6"), D3D12ShaderFormats.Contains(TEXT("PCD3D_SM6")));

	TestEqual(TEXT("DefaultEngine.ini has a single DefaultGraphicsRHI entry"),
		CountIniKeyOccurrencesInSection(
			DefaultEngineLines,
			TEXT("[/Script/WindowsTargetPlatform.WindowsTargetSettings]"),
			TEXT("DefaultGraphicsRHI=")),
		1);
	TestEqual(TEXT("DefaultEngine.ini has a single ActiveGameNameRedirects entry"),
		CountIniKeyOccurrencesInSection(
			DefaultEngineLines,
			TEXT("[/Script/Engine.Engine]"),
			TEXT("+ActiveGameNameRedirects=")),
		1);

	TestTrue(TEXT("Packaging script Scripts/PackageWindowsDemo.ps1 exists"),
		FPaths::FileExists(PackageScriptPath));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceRuntimeDefaultsAndMapValidationTest,
	"RatRace.Task.Tb265654e101d4c81.RuntimeDefaultsAndMapValidation",
	PackagingTestFlags)

bool FRatRaceRuntimeDefaultsAndMapValidationTest::RunTest(const FString& Parameters)
{
	const ARatRaceGameMode* GameModeCDO = GetDefault<ARatRaceGameMode>();
	if (!TestNotNull(TEXT("ARatRaceGameMode CDO exists"), GameModeCDO))
	{
		return false;
	}

	const FBoolProperty* ShowGamepadAssignmentProp =
		FindFProperty<FBoolProperty>(ARatRaceGameMode::StaticClass(), TEXT("bShowGamepadAssignment"));
	if (!TestNotNull(TEXT("bShowGamepadAssignment property exists on ARatRaceGameMode"), ShowGamepadAssignmentProp))
	{
		return false;
	}

	const bool bShowGamepadAssignmentDefault = ShowGamepadAssignmentProp->GetPropertyValue_InContainer(GameModeCDO);
	TestFalse(TEXT("ARatRaceGameMode CDO disables on-screen gamepad assignment debug overlay"),
		bShowGamepadAssignmentDefault);

	TestEqual(TEXT("ARatRaceGameMode CDO MainMenuMapPath points to L_MainMenu"),
		GameModeCDO->GetMainMenuMapPath(), FString(TEXT("/Game/UI/Maps/L_MainMenu")));

	TestEqual(TEXT("ARatRaceGameMode CDO DefaultPawnClass is ARatRaceCharacter"),
		GameModeCDO->DefaultPawnClass.Get(), static_cast<UClass*>(ARatRaceCharacter::StaticClass()));
	TestEqual(TEXT("ARatRaceGameMode CDO PlayerControllerClass is ARatRacePlayerController"),
		GameModeCDO->PlayerControllerClass.Get(), static_cast<UClass*>(ARatRacePlayerController::StaticClass()));
	TestEqual(TEXT("ARatRaceGameMode CDO HUDClass is ARatRaceHUD"),
		GameModeCDO->HUDClass.Get(), static_cast<UClass*>(ARatRaceHUD::StaticClass()));

	// Valid demo maps (including surrounding whitespace)
	TestTrue(TEXT("IsValidMapPackagePath accepts /Game/UI/Maps/L_MainMenu"),
		UCoopGameInstance::IsValidMapPackagePath(TEXT("/Game/UI/Maps/L_MainMenu")));
	TestTrue(TEXT("IsValidMapPackagePath accepts /Game/coop/maps/L_RatRace"),
		UCoopGameInstance::IsValidMapPackagePath(TEXT("/Game/coop/maps/L_RatRace")));
	TestTrue(TEXT("IsValidMapPackagePath accepts valid map with surrounding whitespace"),
		UCoopGameInstance::IsValidMapPackagePath(TEXT("  /Game/UI/Maps/L_MainMenu \t\n")));
	TestTrue(TEXT("IsValidMapPackagePath accepts arena map with surrounding whitespace"),
		UCoopGameInstance::IsValidMapPackagePath(TEXT("\t /Game/coop/maps/L_RatRace  ")));

	// Empty / whitespace-only paths
	TestFalse(TEXT("IsValidMapPackagePath rejects empty string"),
		UCoopGameInstance::IsValidMapPackagePath(TEXT("")));
	TestFalse(TEXT("IsValidMapPackagePath rejects whitespace-only string"),
		UCoopGameInstance::IsValidMapPackagePath(TEXT("   \t\r\n  ")));

	// Non-existent maps
	TestFalse(TEXT("IsValidMapPackagePath rejects non-existent map path"),
		UCoopGameInstance::IsValidMapPackagePath(TEXT("/Game/UI/Maps/L_DoesNotExist")));
	TestFalse(TEXT("IsValidMapPackagePath rejects non-existent arena map path"),
		UCoopGameInstance::IsValidMapPackagePath(TEXT("/Game/coop/maps/L_MissingArena")));

	// Non-map .uasset assets
	TestFalse(TEXT("IsValidMapPackagePath rejects non-map .uasset widget blueprint"),
		UCoopGameInstance::IsValidMapPackagePath(TEXT("/Game/UI/Blueprints/WBP_MainMenu")));

	// Main menu background video path normalization (no developer-machine absolute path dependency)
	TestEqual(TEXT("NormalizeMovieFilePath converts absolute developer path to ./Movies relative path"),
		UCoopGameInstance::NormalizeMovieFilePath(
			TEXT("C:/Users/theof/Documents/Unreal Projects/RatRace/Content/Movies/RatRaceMenuBackground.mp4")),
		FString(TEXT("./Movies/RatRaceMenuBackground.mp4")));
	TestEqual(TEXT("NormalizeMovieFilePath strips file:// prefix and normalizes slashes"),
		UCoopGameInstance::NormalizeMovieFilePath(
			TEXT("file://C:\\Users\\theof\\Documents\\Unreal Projects\\RatRace\\Content\\Movies\\RatRaceMenuBackground.mp4")),
		FString(TEXT("./Movies/RatRaceMenuBackground.mp4")));
	TestTrue(TEXT("Bundled menu background movie exists in Content/Movies"),
		FPaths::FileExists(FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Movies/RatRaceMenuBackground.mp4"))));
	TestTrue(TEXT("NormalizeBundledMediaSources resolves menu media source to project-relative path"),
		UCoopGameInstance::NormalizeBundledMediaSources());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceIoStoreMapValidationRegressionTest,
	"RatRace.Packaging.IoStoreMapValidation",
	PackagingTestFlags)

bool FRatRaceIoStoreMapValidationRegressionTest::RunTest(const FString& Parameters)
{
	// Packaged IoStore builds populate OutFilename with a non-empty local path without extension
	// (EPackageExtension::EmptyString). Ensure valid maps pass and non-map packages fail.
	TestTrue(TEXT("Accepts extensionless IoStore path for L_MainMenu"),
		UCoopGameInstance::IsValidResolvedMapPackageFilename(
			TEXT("/Game/UI/Maps/L_MainMenu"),
			TEXT("../../../RatRace/Content/UI/Maps/L_MainMenu")));
	TestTrue(TEXT("Accepts extensionless IoStore path for L_RatRace"),
		UCoopGameInstance::IsValidResolvedMapPackageFilename(
			TEXT("/Game/coop/maps/L_RatRace"),
			TEXT("../../../RatRace/Content/coop/maps/L_RatRace")));
	TestFalse(TEXT("Rejects extensionless IoStore path for non-map WBP_MainMenu"),
		UCoopGameInstance::IsValidResolvedMapPackageFilename(
			TEXT("/Game/UI/Blueprints/WBP_MainMenu"),
			TEXT("../../../RatRace/Content/UI/Blueprints/WBP_MainMenu")));

	// Loose editor/pak filenames with explicit extensions
	TestTrue(TEXT("Accepts explicit .umap filename"),
		UCoopGameInstance::IsValidResolvedMapPackageFilename(
			TEXT("/Game/UI/Maps/L_MainMenu"),
			TEXT("../../../RatRace/Content/UI/Maps/L_MainMenu.umap")));
	TestFalse(TEXT("Rejects explicit .uasset filename"),
		UCoopGameInstance::IsValidResolvedMapPackageFilename(
			TEXT("/Game/UI/Blueprints/WBP_MainMenu"),
			TEXT("../../../RatRace/Content/UI/Blueprints/WBP_MainMenu.uasset")));

	// Empty filename fallback for valid map package
	TestTrue(TEXT("Accepts empty filename for L_MainMenu"),
		UCoopGameInstance::IsValidResolvedMapPackageFilename(
			TEXT("/Game/UI/Maps/L_MainMenu"),
			TEXT("")));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceMenuMediaSourceRegressionTest,
	"RatRace.Packaging.MenuMediaSourceRelativeAndGcSafe",
	PackagingTestFlags)

bool FRatRaceMenuMediaSourceRegressionTest::RunTest(const FString& Parameters)
{
	static const TCHAR* MediaSourceObjectPath =
		TEXT("/Game/UI/Media/51f1949d-6bd9-4c27-9bd0-db6afb5e88e9.51f1949d-6bd9-4c27-9bd0-db6afb5e88e9");

	UFileMediaSource* MediaSource = Cast<UFileMediaSource>(
		StaticLoadObject(UFileMediaSource::StaticClass(), nullptr, MediaSourceObjectPath));
	if (!TestNotNull(TEXT("Menu FileMediaSource loads"), MediaSource))
	{
		return false;
	}

	// Verify the saved asset itself uses a project-relative path and validates immediately.
	TestEqual(TEXT("Saved FileMediaSource FilePath is project-relative"),
		MediaSource->FilePath, FString(TEXT("./Movies/RatRaceMenuBackground.mp4")));
	TestFalse(TEXT("Saved FileMediaSource does not contain hardcoded developer user path"),
		MediaSource->FilePath.Contains(TEXT(":/"), ESearchCase::IgnoreCase));
	TestTrue(TEXT("Saved FileMediaSource validates against staged project Content/Movies"),
		MediaSource->Validate());
	TestTrue(TEXT("Saved FileMediaSource URL resolves to Content/Movies/RatRaceMenuBackground.mp4"),
		MediaSource->GetUrl().EndsWith(TEXT("Content/Movies/RatRaceMenuBackground.mp4"), ESearchCase::IgnoreCase));

	// Verify MediaPlayer and MediaTexture wiring.
	UMediaPlayer* MenuPlayer = Cast<UMediaPlayer>(
		StaticLoadObject(UMediaPlayer::StaticClass(), nullptr, TEXT("/Game/UI/Media/MP_Menu.MP_Menu")));
	UMediaTexture* MenuTexture = Cast<UMediaTexture>(
		StaticLoadObject(UMediaTexture::StaticClass(), nullptr, TEXT("/Game/UI/Media/MP_Menu_Video.MP_Menu_Video")));
	if (TestNotNull(TEXT("MP_Menu loads"), MenuPlayer) && TestNotNull(TEXT("MP_Menu_Video loads"), MenuTexture))
	{
		TestTrue(TEXT("MP_Menu has PlayOnOpen enabled"), MenuPlayer->PlayOnOpen);
		const FBoolProperty* LoopProp = FindFProperty<FBoolProperty>(UMediaPlayer::StaticClass(), TEXT("Loop"));
		if (TestNotNull(TEXT("UMediaPlayer Loop property exists"), LoopProp))
		{
			TestTrue(TEXT("MP_Menu has Loop enabled"), LoopProp->GetPropertyValue_InContainer(MenuPlayer));
		}
		TestEqual(TEXT("MP_Menu_Video is bound to MP_Menu"), MenuTexture->GetMediaPlayer(), MenuPlayer);
	}

	// Regression: even if FilePath is mutated to a foreign absolute path and ResolvedFullPath is cached,
	// NormalizeBundledMediaSources must reset ResolvedFullPath via SetFilePath and validate again.
	const FString OriginalPath = MediaSource->FilePath;
	MediaSource->SetFilePath(TEXT("C:/Users/theof/Documents/Unreal Projects/RatRace/Content/Movies/RatRaceMenuBackground.mp4"));
	TestFalse(TEXT("Foreign absolute path fails Validate before normalization"), MediaSource->Validate());
	TestTrue(TEXT("NormalizeBundledMediaSources recovers from cached invalid absolute path"),
		UCoopGameInstance::NormalizeBundledMediaSources());
	TestEqual(TEXT("Recovered FilePath is ./Movies/RatRaceMenuBackground.mp4"),
		MediaSource->FilePath, FString(TEXT("./Movies/RatRaceMenuBackground.mp4")));
	TestTrue(TEXT("Recovered FileMediaSource passes Validate"), MediaSource->Validate());
	MediaSource->SetFilePath(OriginalPath);

	return true;
}

#endif
