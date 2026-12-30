#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CityDsgRuntimeUIComponent.generated.h"

class SWidget;

UCLASS(ClassGroup = (CityGen))
class PROJECT_5_7_API UCityDsgRuntimeUIComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCityDsgRuntimeUIComponent();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TSharedPtr<SWidget> RuntimeDebugWidget;
};
