#pragma once

#include "CoreMinimal.h"
#include "CityDsgTypes.h"

class AActor;
class UActorComponent;
class UStaticMesh;

namespace CityDsgUtils
{
	FVector UePosToDsgMeters(const FVector& UePos);
	FVector UeExtentToDsgDimensions(const FVector& UeFullSize);
	float UeYawToDsgRad(float UeYawDeg);

	FVector DsgMetersToUePos(const FVector& DsgPos);
	FVector DsgDimensionsToUeHalfExtent(const FVector& DsgDims);

	ESemanticCategory ClassifyEntity(const AActor* Actor, const UActorComponent* Comp, const UStaticMesh* Mesh);
	FString CategoryToString(ESemanticCategory Cat);
}