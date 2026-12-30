#pragma once

#include "CoreMinimal.h"
#include "CityDsgTypes.h"

class UWorld;
class AActor;

class FCityDsgSceneExtractor
{
public:
	static void CollectDistricts(UWorld* World, const AActor* IgnoredActor, TArray<FExportedNode>& OutZones);
	static void CollectObjects(UWorld* World, const AActor* IgnoredActor, TArray<FExportedNode>& OutObjects);
};