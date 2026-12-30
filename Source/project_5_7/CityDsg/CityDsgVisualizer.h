#pragma once

#include "CoreMinimal.h"
#include "CityDsgTypes.h"

class ULineBatchComponent;

class FCityDsgVisualizer
{
public:
	static void Draw(
		ULineBatchComponent* LineBatch,
		const TArray<FExportedNode>& Zones,
		const TArray<FExportedNode>& Objects,
		const TArray<FExportedEdge>& Edges,
		const FCityDsgDebugOptions& Options);

	static void Clear(ULineBatchComponent* LineBatch);

private:
	static void DrawBox(
		ULineBatchComponent* LineBatch,
		const FVector& Center,
		const FVector& HalfExtent,
		const FQuat& Rotation,
		const FLinearColor& Color,
		float Thickness);

	static void DrawSphere(
		ULineBatchComponent* LineBatch,
		const FVector& Center,
		float Radius,
		int32 Segments,
		const FLinearColor& Color,
		float Thickness);
};