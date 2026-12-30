#pragma once

#include "CoreMinimal.h"
#include "CityDsgTypes.generated.h"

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
	FVector DimensionsMeters = FVector::ZeroVector; // Full size [dx, dy, dz] in meters
	float YawRad = 0.0f;
	TArray<FVector2D> Polygon2DMeters;              // Closed district spline polygons
};

struct FExportedEdge
{
	FString Predicate; // "inside", "next_to", "between"
	FString SubjectId;
	TArray<FString> ObjectIds;
	float MetricValue = 0.0f;
};

USTRUCT(BlueprintType)
struct FCityDsgSpatialRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Next To")
	bool bExcludeIntersectingFromNextTo = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Next To")
	bool bCheckLineOfSightForNextTo = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Next To")
	float NextToMinDistanceMeters = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Next To")
	float NextToScaleFactor = 0.40f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Next To")
	float NextToMaxDistanceCapMeters = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Between")
	float BetweenSpanScaleFactor = 1.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Between")
	float BetweenMinSpanMeters = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Between")
	float BetweenMaxSpanCapMeters = 45.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Between")
	float BetweenMinCorridorRadiusMeters = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Between")
	float BetweenMinAnchorToSubjectScaleRatio = 0.12f;
};

USTRUCT(BlueprintType)
struct FCityDsgDebugOptions
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bShowRuntimeUI = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bDrawDebugAfterExport = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bShowBoundingBoxes = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bShowNextTo = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bShowBetween = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bShowInside = false;
};