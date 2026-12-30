// CityGenerator.h
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CityDsg/CityDsgTypes.h"
#include "CityGenerator.generated.h"

class USceneComponent;
class ULineBatchComponent;
class UOsmSplineImporterComponent;
class UCityDsgRuntimeUIComponent;

UCLASS()
class PROJECT_5_7_API ACityGenerator : public AActor
{
	GENERATED_BODY()

public:
	ACityGenerator();

	// Components (auto-created on the single placed actor)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UOsmSplineImporterComponent> OsmImporter;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCityDsgRuntimeUIComponent> RuntimeUI;

	// --- OSM / PCG Input ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OSM Import", meta = (FilePathFilter = "json"))
	FFilePath SplinesJsonFile;

	UFUNCTION(CallInEditor, Category = "OSM Import")
	void ImportSplinesFromJson();

	UFUNCTION(CallInEditor, Category = "OSM Import")
	void ClearImportedSplines();

	// --- DSG Export & Config ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Export")
	FString OutputFileName = TEXT("ground_truth_city");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Export")
	bool bExportBinaryFormat = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Spatial Rules")
	FCityDsgSpatialRules SpatialRules;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Debug")
	FCityDsgDebugOptions DebugOptions;

	// Keep top-level category (no '|') on CallInEditor functions to avoid duplicate Details sections
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Spark DSG")
	void ExportGroundTruth();

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Spark DSG")
	void VisualizeRelations();

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Spark DSG")
	void ClearDebugVisualization();

private:
	void GatherSceneData(
		TArray<FExportedNode>& OutZones,
		TArray<FExportedNode>& OutObjects,
		TArray<FExportedEdge>& OutEdges) const;

	UPROPERTY()
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY()
	TObjectPtr<ULineBatchComponent> RelationLineBatch;
};