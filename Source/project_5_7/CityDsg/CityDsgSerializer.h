#pragma once

#include "CoreMinimal.h"
#include "CityDsgTypes.h"

class FCityDsgSerializer
{
public:
	static bool Save(
		const FString& FilePath,
		const FString& MapName,
		const TArray<FExportedNode>& Zones,
		const TArray<FExportedNode>& Objects,
		const TArray<FExportedEdge>& Edges);
};
