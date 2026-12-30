#include "OsmSplineImporterComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

UOsmSplineImporterComponent::UOsmSplineImporterComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UOsmSplineImporterComponent::ImportSplinesFromJson(const FString& JsonFilePath)
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner)
	{
		return;
	}

	if (JsonFilePath.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("SplinesJsonFile is not set! Select a JSON file in the Details panel."));
		return;
	}

	// Convert relative path (if picked inside Content/Project) to full disk path
	FString FullPath = FPaths::ConvertRelativePathToFull(JsonFilePath);

	FString JsonString;
	if (!FFileHelper::LoadFileToString(JsonString, *FullPath))
	{
		UE_LOG(LogTemp, Error, TEXT("Failed to load JSON file: %s"), *FullPath);
		return;
	}

	TSharedPtr<FJsonObject> RootObject;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonString);
	if (!FJsonSerializer::Deserialize(Reader, RootObject) || !RootObject.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("Failed to parse JSON in: %s"), *FullPath);
		return;
	}

	const TArray<TSharedPtr<FJsonValue>>* SplinesArray;
	if (!RootObject->TryGetArrayField(TEXT("Splines"), SplinesArray))
	{
		UE_LOG(LogTemp, Warning, TEXT("JSON does not contain 'Splines' array."));
		return;
	}

	// Clear old imported splines before spawning new ones
	ClearImportedSplines();

	const FVector OriginOffset = Owner->GetActorLocation();
	int32 SpawnedCount = 0;

	for (const TSharedPtr<FJsonValue>& SplineVal : *SplinesArray)
	{
		TSharedPtr<FJsonObject> SplineObj = SplineVal->AsObject();
		if (!SplineObj.IsValid()) continue;

		const TArray<TSharedPtr<FJsonValue>>* PointsArray;
		if (!SplineObj->TryGetArrayField(TEXT("Points"), PointsArray) || PointsArray->Num() < 2)
			continue;

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		AActor* SplineActor = World->SpawnActor<AActor>(AActor::StaticClass(), OriginOffset, FRotator::ZeroRotator, SpawnParams);
		if (!SplineActor) continue;

		USplineComponent* SplineComp = NewObject<USplineComponent>(SplineActor, TEXT("RoadSplineComponent"));
		SplineComp->RegisterComponent();
		SplineActor->SetRootComponent(SplineComp);
		SplineActor->AddInstanceComponent(SplineComp); // Ensures the component persists in the editor Outliner
		SplineComp->ClearSplinePoints(false);

		FString HighwayType = TEXT("unclassified");
		SplineObj->TryGetStringField(TEXT("HighwayType"), HighwayType);

		FString RoadName = TEXT("Unnamed");
		SplineObj->TryGetStringField(TEXT("Name"), RoadName);

		int64 OsmId = 0;
		SplineObj->TryGetNumberField(TEXT("OsmId"), OsmId);

		// Tag actors so your PCG Graph can filter by "Road" or specific highway types (e.g. "primary")
		SplineActor->Tags.Add(FName("Road"));
		SplineActor->Tags.Add(FName(*HighwayType));

#if WITH_EDITOR
		SplineActor->SetActorLabel(FString::Printf(TEXT("Spline_%s_%lld_%s"), *HighwayType, OsmId, *RoadName));
		SplineActor->SetFolderPath(FName("OSM_Imported_Roads"));
#endif

		for (int32 i = 0; i < PointsArray->Num(); ++i)
		{
			TSharedPtr<FJsonObject> PtObj = (*PointsArray)[i]->AsObject();
			if (!PtObj.IsValid()) continue;

			FVector PointLoc(
				PtObj->GetNumberField(TEXT("X")),
				PtObj->GetNumberField(TEXT("Y")),
				PtObj->GetNumberField(TEXT("Z"))
			);

			SplineComp->AddSplinePoint(OriginOffset + PointLoc, ESplineCoordinateSpace::World, false);
			SplineComp->SetSplinePointType(i, ESplinePointType::Curve, false);
		}

		SplineComp->UpdateSpline();
		SpawnedCount++;
	}

	UE_LOG(LogTemp, Log, TEXT("Successfully imported %d road splines into level."), SpawnedCount);
}

void UOsmSplineImporterComponent::ClearImportedSplines()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	TArray<AActor*> ExistingSplines;
	UGameplayStatics::GetAllActorsWithTag(World, FName("Road"), ExistingSplines);

	for (AActor* Actor : ExistingSplines)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
}