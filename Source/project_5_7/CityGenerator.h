#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PCGComponent.h"
#include "CityGenerator.generated.h"

UENUM(BlueprintType)
enum class ESemanticCategory : uint8
{
	Unknown = 0,
	District = 100,
	Building = 1,
	Car = 2,
	StreetLamp = 3,
	Tree = 4,
	Road = 99
};

struct FExportedNode
{
	FString Id;
	int32 SemanticLabel = 0;
	FString ClassName;
	bool bIsZone = false;
	FVector CenterMeters = FVector::ZeroVector;     // Right-handed Z-up (ROS / Spark-DSG)
	FVector DimensionsMeters = FVector::ZeroVector; // Full size [dx, dy, dz] v metrech
	float YawRad = 0.0f;
	TArray<FVector2D> Polygon2DMeters;              // Pro uzavřené spliny distriktů
};

struct FExportedEdge
{
	FString Predicate; // "inside", "next_to", "between"
	FString SubjectId;
	TArray<FString> ObjectIds;
	float MetricValue = 0.0f;
};

class USceneComponent;
class ULineBatchComponent;
class SWidget;

UCLASS()
class PROJECT_5_7_API ACityGenerator : public AActor
{
	GENERATED_BODY()
	
public:	
	// Sets default values for this actor's properties
	ACityGenerator();

	// File picker in the Details panel for the exported RoadSplines_*.json
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OSM Import", meta = (FilePathFilter = "json"))
	FFilePath SplinesJsonFile;

	UFUNCTION(CallInEditor, Category = "OSM Import")
	void ImportSplinesFromJson();

	UFUNCTION(CallInEditor, Category = "OSM Import")
	void ClearImportedSplines();
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Export")
	FString OutputFileName = TEXT("ground_truth_city.json");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Export")
	bool bExportBinaryFormat = false;

	// Use a top-level category (no '|') on CallInEditor functions to prevent duplicate sections
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Spark DSG")
	void ExportGroundTruth();

// --- Public UPROPERTYs (Category = "Spark DSG|Spatial Rules") ---

	// Exclude overlapping bounding boxes (surface distance == 0) from "next_to"
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Spatial Rules|Next To")
	bool bExcludeIntersectingFromNextTo = true;

	// Prevent "next_to" if a building/skyscraper blocks the line of sight between centers
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Spatial Rules|Next To")
	bool bCheckLineOfSightForNextTo = true;

	// Fraction of the larger object's 2D footprint diagonal used as allowed gap
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Spatial Rules|Next To")
	float NextToMinDistanceMeters = 3.0f;

	// Fraction of the larger object's 2D footprint diagonal: bridges curb + sidewalk (~4.5–6.5 m)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Spatial Rules|Next To")
	float NextToScaleFactor = 0.40f;

	// Upper cap (m) for medium skyscrapers so curbside cars link to the skyscraper without jumping across wide avenues
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Spatial Rules|Next To")
	float NextToMaxDistanceCapMeters = 10.0f;

	// Multiplier on average anchor footprint diagonal to compute max B-C span
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Spatial Rules|Between")
	float BetweenSpanScaleFactor = 1.25f;

	// Minimum max-span (m) so small anchors (e.g. street lamps 6m apart) can still form triplets
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Spatial Rules|Between")
	float BetweenMinSpanMeters = 6.0f;

	// Upper cap on B-C anchor span (m) for medium skyscrapers framing a plaza/building
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Spatial Rules|Between")
	float BetweenMaxSpanCapMeters = 45.0f;

	// Minimum lateral corridor half-width (m) for narrow anchors like poles
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Spatial Rules|Between")
	float BetweenMinCorridorRadiusMeters = 1.2f;

	// Prevents tiny props (lamps) from framing huge structures (skyscrapers)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Spatial Rules|Between")
	float BetweenMinAnchorToSubjectScaleRatio = 0.12f;
	float BetweenCorridorRadiusMeters = 1.5f;
	
	
	//Debug
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Debug")
	bool bShowRuntimeUI = true;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Debug")
	bool bDrawDebugAfterExport = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Debug")
	bool bShowBoundingBoxes = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Debug")
	bool bShowNextTo = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Debug")
	bool bShowBetween = true;

	// Vypnuto ve výchozím stavu, protože kreslí čáru ke každému objektu v distriktu
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spark DSG|Debug")
	bool bShowInside = false;

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Spark DSG")
	void VisualizeRelations();

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Spark DSG")
	void ClearDebugVisualization();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TSharedPtr<SWidget> RuntimeDebugWidget;
	
	UPROPERTY()
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY()
	TObjectPtr<ULineBatchComponent> RelationLineBatch;
	
	static FVector UePosToDsgMeters(const FVector& UePos);
	static FVector UeExtentToDsgDimensions(const FVector& UeFullSize);
	static float UeYawToDsgRad(float UeYawDeg);

	// Klasifikace objektu podle tagů nebo názvu meshe
	static ESemanticCategory ClassifyEntity(const AActor* Actor, const UActorComponent* Comp, const UStaticMesh* Mesh);
	static FString CategoryToString(ESemanticCategory Cat);

	// Geometrické testy pro prostorové vztahy
	static bool IsPointInPolygon2D(const FVector2D& Point, const TArray<FVector2D>& Polygon);
	static float GetFootprintDiagonal2D(const FExportedNode& Node);
	static float GetProjectedHalfWidth2D(const FExportedNode& Box, const FVector2D& UnitNormal);
	static float ComputeBoxSurfaceDistance2D(const FExportedNode& A, const FExportedNode& B);
	static bool SegmentIntersectsObb2D(const FVector2D& P0, const FVector2D& P1, const FExportedNode& Box);

	void CollectDistricts(UWorld* World, TArray<FExportedNode>& OutZones);
	void CollectObjects(UWorld* World, TArray<FExportedNode>& OutObjects);
	void ComputeRelations(const TArray<FExportedNode>& Zones, const TArray<FExportedNode>& Objects, TArray<FExportedEdge>& OutEdges);
	// bool SaveToJsonFile(const FString& FilePath, const TArray<FExportedNode>& Zones, const TArray<FExportedNode>& Objects, const TArray<FExportedEdge>& Edges);
	bool SaveToSparkDsgFile(const FString& FilePath, const TArray<FExportedNode>& Zones, const TArray<FExportedNode>& Objects, const TArray<FExportedEdge>& Edges) const;
	
	//Debug
	static FVector DsgMetersToUePos(const FVector& DsgPos);
    static FVector DsgDimensionsToUeHalfExtent(const FVector& DsgDims);
    void DrawDebugVisualization(const TArray<FExportedNode>& Zones, const TArray<FExportedNode>& Objects, const TArray<FExportedEdge>& Edges);
};
