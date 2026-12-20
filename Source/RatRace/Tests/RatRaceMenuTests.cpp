#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Widget.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Tests/AutomationCommon.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatRaceCatPawsCardTest, "RatRace.Menu.CatPawsCardMap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRatRaceCatPawsCardTest::RunTest(const FString& Parameters)
{
	const UWidgetBlueprintGeneratedClass* MenuClass = LoadObject<UWidgetBlueprintGeneratedClass>(
		nullptr, TEXT("/Game/UI/Blueprints/WBP_MainMenu.WBP_MainMenu_C"));
	if (!TestNotNull(TEXT("Main menu widget class"), MenuClass))
	{
		return false;
	}

	const UWidgetTree* MenuTree = MenuClass->GetWidgetTreeArchetype();
	const UWidget* CatPawsCard = MenuTree ? MenuTree->FindWidget(TEXT("Card_MiniGame01")) : nullptr;
	if (!TestNotNull(TEXT("Cat Paws card in the authored menu"), CatPawsCard))
	{
		return false;
	}

	const FStrProperty* LevelMapPath = FindFProperty<FStrProperty>(CatPawsCard->GetClass(), TEXT("LevelMapPath"));
	if (!TestNotNull(TEXT("Card travel destination property"), LevelMapPath))
	{
		return false;
	}

	const FString PackageName = LevelMapPath->GetPropertyValue_InContainer(CatPawsCard);
	FString Filename;
	const bool bExpectedPackage = TestEqual(TEXT("Card uses the complete Cat Paws package name"),
		PackageName, FString(TEXT("/Game/coop/maps/L_RatRace")));
	const bool bMapExists = TestTrue(TEXT("Card destination resolves to a saved map"),
		FPackageName::DoesPackageExist(PackageName, &Filename) &&
		FPaths::GetExtension(Filename, true) == FPackageName::GetMapPackageExtension());
	return bExpectedPackage && bMapExists;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatRaceMenuLocalPlayersTest, "RatRace.Menu.LocalControllerRegistration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRatRaceMenuLocalPlayersTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper TestWorld;
	if (!TestWorld.CreateTestWorld(EWorldType::Game))
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}

	UWorld* World = TestWorld.GetTestWorld();
	UGameInstance* GameInstance = World->GetGameInstance();
	FWorldContext& Context = GEngine->GetWorldContextFromWorldChecked(World);
	Context.GameViewport = NewObject<UGameViewportClient>(GEngine);
	Context.GameViewport->Init(Context, GameInstance, false);
	World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();

	if (!TestWorld.BeginPlayInTestWorld())
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}

	TSet<APlayerController*> Controllers;
	for (int32 ControllerId = 0; ControllerId < 4; ++ControllerId)
	{
		APlayerController* Controller = UGameplayStatics::CreatePlayer(World, ControllerId, true);
		if (!TestNotNull(TEXT("Local player has a spawned controller"), Controller))
		{
			return false;
		}

		ULocalPlayer* LocalPlayer = Controller->GetLocalPlayer();
		if (!TestNotNull(TEXT("Spawned controller belongs to a local player"), LocalPlayer))
		{
			return false;
		}

		Controllers.Add(Controller);
		TestEqual(TEXT("Each join adds one local player"), GameInstance->GetNumLocalPlayers(), ControllerId + 1);
		TestEqual(TEXT("Each local controller is distinct"), Controllers.Num(), ControllerId + 1);
		TestEqual(TEXT("Controller resolves by its ID"),
			UGameplayStatics::GetPlayerControllerFromID(World, ControllerId), Controller);
		TestEqual(TEXT("Controller is registered to its local player"), LocalPlayer->GetPlayerController(World), Controller);
	}
	return true;
}

#endif
