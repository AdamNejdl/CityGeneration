#include "CityDsgVisualizer.h"
#include "CityDsgUtils.h"
#include "Components/LineBatchComponent.h"

void FCityDsgVisualizer::Clear(ULineBatchComponent* LineBatch)
{
	if (LineBatch)
	{
		LineBatch->Flush();
	}
}

void FCityDsgVisualizer::DrawBox(
	ULineBatchComponent* LineBatch,
	const FVector& Center,
	const FVector& HalfExtent,
	const FQuat& Rotation,
	const FLinearColor& Color,
	float Thickness)
{
	if (!LineBatch)
	{
		return;
	}

	const FVector LocalCorners[8] = {
		FVector(-HalfExtent.X, -HalfExtent.Y, -HalfExtent.Z),
		FVector( HalfExtent.X, -HalfExtent.Y, -HalfExtent.Z),
		FVector( HalfExtent.X,  HalfExtent.Y, -HalfExtent.Z),
		FVector(-HalfExtent.X,  HalfExtent.Y, -HalfExtent.Z),
		FVector(-HalfExtent.X, -HalfExtent.Y,  HalfExtent.Z),
		FVector( HalfExtent.X, -HalfExtent.Y,  HalfExtent.Z),
		FVector( HalfExtent.X,  HalfExtent.Y,  HalfExtent.Z),
		FVector(-HalfExtent.X,  HalfExtent.Y,  HalfExtent.Z),
	};

	FVector Corners[8];
	for (int32 i = 0; i < 8; ++i)
	{
		Corners[i] = Center + Rotation.RotateVector(LocalCorners[i]);
	}

	static const int32 BoxEdges[12][2] = {
		{0, 1}, {1, 2}, {2, 3}, {3, 0},
		{4, 5}, {5, 6}, {6, 7}, {7, 4},
		{0, 4}, {1, 5}, {2, 6}, {3, 7}
	};

	for (int32 i = 0; i < 12; ++i)
	{
		LineBatch->DrawLine(Corners[BoxEdges[i][0]], Corners[BoxEdges[i][1]], Color, SDPG_World, Thickness, -1.0f);
	}
}

void FCityDsgVisualizer::DrawSphere(
	ULineBatchComponent* LineBatch,
	const FVector& Center,
	float Radius,
	int32 Segments,
	const FLinearColor& Color,
	float Thickness)
{
	if (!LineBatch || Segments <= 0)
	{
		return;
	}

	const float Step = (2.0f * PI) / Segments;
	for (int32 i = 0; i < Segments; ++i)
	{
		const float A0 = i * Step;
		const float A1 = (i + 1) * Step;
		const float C0 = FMath::Cos(A0) * Radius;
		const float S0 = FMath::Sin(A0) * Radius;
		const float C1 = FMath::Cos(A1) * Radius;
		const float S1 = FMath::Sin(A1) * Radius;

		LineBatch->DrawLine(Center + FVector(C0, S0, 0.0f), Center + FVector(C1, S1, 0.0f), Color, SDPG_World, Thickness, -1.0f);
		LineBatch->DrawLine(Center + FVector(C0, 0.0f, S0), Center + FVector(C1, 0.0f, S1), Color, SDPG_World, Thickness, -1.0f);
		LineBatch->DrawLine(Center + FVector(0.0f, C0, S0), Center + FVector(0.0f, C1, S1), Color, SDPG_World, Thickness, -1.0f);
	}
}

void FCityDsgVisualizer::Draw(
	ULineBatchComponent* LineBatch,
	const TArray<FExportedNode>& Zones,
	const TArray<FExportedNode>& Objects,
	const TArray<FExportedEdge>& Edges,
	const FCityDsgDebugOptions& Options)
{
	if (!LineBatch)
	{
		return;
	}

	LineBatch->Flush();

	TMap<FString, FVector> NodeUePositions;

	// 1. District polygons (magenta)
	for (const FExportedNode& Zone : Zones)
	{
		const FVector ZoneUeCenter = CityDsgUtils::DsgMetersToUePos(Zone.CenterMeters);
		NodeUePositions.Add(Zone.Id, ZoneUeCenter);

		const int32 NumPts = Zone.Polygon2DMeters.Num();
		for (int32 i = 0; i < NumPts; ++i)
		{
			const FVector2D& P1 = Zone.Polygon2DMeters[i];
			const FVector2D& P2 = Zone.Polygon2DMeters[(i + 1) % NumPts];

			const FVector StartUe(P1.X * 100.0, -P1.Y * 100.0, ZoneUeCenter.Z + 150.0);
			const FVector EndUe(P2.X * 100.0, -P2.Y * 100.0, ZoneUeCenter.Z + 150.0);

			LineBatch->DrawLine(StartUe, EndUe, FLinearColor(FColor::Magenta), SDPG_World, 12.0f, -1.0f);
		}
	}

	// 2. Object bounding boxes
	for (const FExportedNode& Obj : Objects)
	{
		const FVector UeCenter = CityDsgUtils::DsgMetersToUePos(Obj.CenterMeters);
		NodeUePositions.Add(Obj.Id, UeCenter);

		if (!Options.bShowBoundingBoxes)
		{
			continue;
		}

		FColor BoxColor = FColor::White;
		if (Obj.ClassName == TEXT("car"))              BoxColor = FColor::Blue;
		else if (Obj.ClassName == TEXT("street_lamp")) BoxColor = FColor::Yellow;
		else if (Obj.ClassName == TEXT("tree"))        BoxColor = FColor::Emerald;

		const FVector HalfExtent = CityDsgUtils::DsgDimensionsToUeHalfExtent(Obj.DimensionsMeters);
		const FQuat Rotation = FQuat(FRotator(0.0f, -FMath::RadiansToDegrees(Obj.YawRad), 0.0f));

		DrawBox(LineBatch, UeCenter, HalfExtent, Rotation, FLinearColor(BoxColor), 3.0f);
	}

	// 3. Spatial relation edges (+80 cm Z offset for readability)
	const FVector ZLift(0.0, 0.0, 80.0);

	for (const FExportedEdge& Edge : Edges)
	{
		const FVector* SubjPos = NodeUePositions.Find(Edge.SubjectId);
		if (!SubjPos)
		{
			continue;
		}

		if (Edge.Predicate == TEXT("inside") && Options.bShowInside && Edge.ObjectIds.Num() >= 1)
		{
			if (const FVector* ZonePos = NodeUePositions.Find(Edge.ObjectIds[0]))
			{
				LineBatch->DrawLine(*SubjPos + ZLift, *ZonePos + ZLift, FLinearColor(FColor::Magenta), SDPG_World, 2.0f, -1.0f);
			}
		}
		else if (Edge.Predicate == TEXT("next_to") && Options.bShowNextTo && Edge.ObjectIds.Num() >= 1)
		{
			if (const FVector* TargetPos = NodeUePositions.Find(Edge.ObjectIds[0]))
			{
				LineBatch->DrawLine(*SubjPos + ZLift, *TargetPos + ZLift, FLinearColor(FColor::Green), SDPG_World, 6.0f, -1.0f);
			}
		}
		else if (Edge.Predicate == TEXT("between") && Options.bShowBetween && Edge.ObjectIds.Num() >= 2)
		{
			const FVector* PosB = NodeUePositions.Find(Edge.ObjectIds[0]);
			const FVector* PosC = NodeUePositions.Find(Edge.ObjectIds[1]);
			if (PosB && PosC)
			{
				LineBatch->DrawLine(*PosB + ZLift, *PosC + ZLift, FLinearColor(FColor::Orange), SDPG_World, 3.0f, -1.0f);
				LineBatch->DrawLine(*SubjPos + ZLift, *PosB + ZLift, FLinearColor(FColor::Cyan), SDPG_World, 6.0f, -1.0f);
				LineBatch->DrawLine(*SubjPos + ZLift, *PosC + ZLift, FLinearColor(FColor::Cyan), SDPG_World, 6.0f, -1.0f);
				DrawSphere(LineBatch, *SubjPos + ZLift, 35.0f, 12, FLinearColor(FColor::Cyan), 4.0f);
			}
		}
	}
}