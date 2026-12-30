#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OsmSplineImporterComponent.generated.h"

UCLASS(ClassGroup = (CityGen))
class PROJECT_5_7_API UOsmSplineImporterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOsmSplineImporterComponent();

	void ImportSplinesFromJson(const FString& JsonFilePath);
	void ClearImportedSplines();
};
