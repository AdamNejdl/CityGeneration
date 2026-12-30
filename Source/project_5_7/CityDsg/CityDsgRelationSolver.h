#pragma once

#include "CoreMinimal.h"
#include "CityDsgTypes.h"

class FCityDsgRelationSolver
{
public:
	static void ComputeRelations(
		const TArray<FExportedNode>& Zones,
		const TArray<FExportedNode>& Objects,
		const FCityDsgSpatialRules& Rules,
		TArray<FExportedEdge>& OutEdges);

private:
	static bool IsPointInPolygon2D(const FVector2D& Point, const TArray<FVector2D>& Polygon);
	static float GetFootprintDiagonal2D(const FExportedNode& Node);
	static float GetProjectedHalfWidth2D(const FExportedNode& Box, const FVector2D& UnitNormal);
	static float ComputeBoxSurfaceDistance2D(const FExportedNode& A, const FExportedNode& B);
	static bool SegmentIntersectsObb2D(const FVector2D& P0, const FVector2D& P1, const FExportedNode& Box);
};
