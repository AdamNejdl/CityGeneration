// CityGenerator.cpp
#include "CityGenerator.h"
#include "Components/SceneComponent.h"
#include "Components/LineBatchComponent.h"
#include "Engine/World.h"
#include "Misc/Paths.h"
#include "OsmSplineImporterComponent.h"
#include "CityDsg/CityDsgRuntimeUIComponent.h"
#include "CityDsg/CityDsgSceneExtractor.h"
#include "CityDsg/CityDsgRelationSolver.h"
#include "CityDsg/CityDsgSerializer.h"
#include "CityDsg/CityDsgVisualizer.h"

ACityGenerator::ACityGenerator()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	RelationLineBatch = CreateDefaultSubobject<ULineBatchComponent>(TEXT("RelationLineBatch"));
	RelationLineBatch->SetupAttachment(SceneRoot);

	OsmImporter = CreateDefaultSubobject<UOsmSplineImporterComponent>(TEXT("OsmImporter"));
	RuntimeUI = CreateDefaultSubobject<UCityDsgRuntimeUIComponent>(TEXT("RuntimeUI"));
}

void ACityGenerator::ImportSplinesFromJson()
{
	if (OsmImporter)
	{
		OsmImporter->ImportSplinesFromJson(SplinesJsonFile.FilePath);
	}
}

void ACityGenerator::ClearImportedSplines()
{
	if (OsmImporter)
	{
		OsmImporter->ClearImportedSplines();
	}
}

void ACityGenerator::GatherSceneData(
	TArray<FExportedNode>& OutZones,
	TArray<FExportedNode>& OutObjects,
	TArray<FExportedEdge>& OutEdges) const
{
	UWorld* World = GetWorld();
	if (!World) return;

	FCityDsgSceneExtractor::CollectDistricts(World, this, OutZones);
	FCityDsgSceneExtractor::CollectObjects(World, this, OutObjects);
	FCityDsgRelationSolver::ComputeRelations(OutZones, OutObjects, SpatialRules, OutEdges);
}

void ACityGenerator::ExportGroundTruth()
{
	UWorld* World = GetWorld();
	if (!World) return;

	TArray<FExportedNode> Zones, Objects;
	TArray<FExportedEdge> Edges;
	GatherSceneData(Zones, Objects, Edges);

	FString CleanName = OutputFileName.TrimStartAndEnd();
	if (CleanName.IsEmpty())
	{
		CleanName = TEXT("ground_truth_city");
	}

	const FString BaseName = FPaths::GetBaseFilename(CleanName, false);
	const FString TargetFileName = BaseName + (bExportBinaryFormat ? TEXT(".sparkdsg") : TEXT(".json"));
	const FString FullPath = FPaths::ProjectSavedDir() / TargetFileName;

	FString MapName = World->GetMapName();
	MapName.RemoveFromStart(World->StreamingLevelsPrefix);

	if (FCityDsgSerializer::Save(FullPath, MapName, Zones, Objects, Edges))
	{
		UE_LOG(LogTemp, Warning, TEXT("[SparkDSG] Export successful -> %s"), *FullPath);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("[SparkDSG] Export Error: %s"), *FullPath);
	}

	if (DebugOptions.bDrawDebugAfterExport)
	{
		FCityDsgVisualizer::Draw(RelationLineBatch, Zones, Objects, Edges, DebugOptions);
	}
}

void ACityGenerator::VisualizeRelations()
{
	TArray<FExportedNode> Zones, Objects;
	TArray<FExportedEdge> Edges;
	GatherSceneData(Zones, Objects, Edges);
	FCityDsgVisualizer::Draw(RelationLineBatch, Zones, Objects, Edges, DebugOptions);
}

void ACityGenerator::ClearDebugVisualization()
{
	FCityDsgVisualizer::Clear(RelationLineBatch);
}