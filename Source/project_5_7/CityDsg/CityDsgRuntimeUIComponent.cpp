#include "CityDsgRuntimeUIComponent.h"
#include "CityGeneratorDebugWidget.h"
#include "CityGenerator.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

UCityDsgRuntimeUIComponent::UCityDsgRuntimeUIComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UCityDsgRuntimeUIComponent::BeginPlay()
{
	Super::BeginPlay();

	ACityGenerator* Gen = Cast<ACityGenerator>(GetOwner());
	if (!Gen || !Gen->DebugOptions.bShowRuntimeUI || !GEngine || !GEngine->GameViewport)
	{
		return;
	}

	RuntimeDebugWidget = SNew(SCityGeneratorDebugWidget)
		.CityGenerator(Gen);

	GEngine->GameViewport->AddViewportWidgetContent(RuntimeDebugWidget.ToSharedRef(), 100);

	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		PC->bShowMouseCursor = true;
		FInputModeGameAndUI InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(InputMode);
	}
}

void UCityDsgRuntimeUIComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (RuntimeDebugWidget.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(RuntimeDebugWidget.ToSharedRef());
	}
	RuntimeDebugWidget.Reset();

	Super::EndPlay(EndPlayReason);
}