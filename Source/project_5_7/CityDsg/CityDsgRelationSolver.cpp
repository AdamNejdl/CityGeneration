#include "CityDsgRelationSolver.h"

bool FCityDsgRelationSolver::IsPointInPolygon2D(const FVector2D& Point, const TArray<FVector2D>& Polygon)
{
	bool bInside = false;
	const int32 Count = Polygon.Num();
	for (int32 i = 0, j = Count - 1; i < Count; j = i++)
	{
		const FVector2D& Pi = Polygon[i];
		const FVector2D& Pj = Polygon[j];

		if (((Pi.Y > Point.Y) != (Pj.Y > Point.Y)) &&
			(Point.X < (Pj.X - Pi.X) * (Point.Y - Pi.Y) / (Pj.Y - Pi.Y + KINDA_SMALL_NUMBER) + Pi.X))
		{
			bInside = !bInside;
		}
	}
	return bInside;
}

float FCityDsgRelationSolver::GetFootprintDiagonal2D(const FExportedNode& Node)
{
	return FMath::Sqrt(
		Node.DimensionsMeters.X * Node.DimensionsMeters.X +
		Node.DimensionsMeters.Y * Node.DimensionsMeters.Y
	);
}

float FCityDsgRelationSolver::GetProjectedHalfWidth2D(const FExportedNode& Box, const FVector2D& UnitNormal)
{
	float SinYaw, CosYaw;
	FMath::SinCos(&SinYaw, &CosYaw, Box.YawRad);

	const FVector2D AxisX(CosYaw, SinYaw);
	const FVector2D AxisY(-SinYaw, CosYaw);
	const float HalfX = Box.DimensionsMeters.X * 0.5f;
	const float HalfY = Box.DimensionsMeters.Y * 0.5f;

	return HalfX * FMath::Abs(FVector2D::DotProduct(AxisX, UnitNormal))
	     + HalfY * FMath::Abs(FVector2D::DotProduct(AxisY, UnitNormal));
}

bool FCityDsgRelationSolver::SegmentIntersectsObb2D(const FVector2D& P0, const FVector2D& P1, const FExportedNode& Box)
{
	float SinYaw, CosYaw;
	FMath::SinCos(&SinYaw, &CosYaw, Box.YawRad);

	const FVector2D Center(Box.CenterMeters.X, Box.CenterMeters.Y);
	const FVector2D Half(Box.DimensionsMeters.X * 0.5f, Box.DimensionsMeters.Y * 0.5f);

	// Transform segment endpoints into Box's local axis-aligned space
	auto ToLocal = [&](const FVector2D& WorldPt) -> FVector2D
	{
		const FVector2D Rel = WorldPt - Center;
		return FVector2D(
			 Rel.X * CosYaw + Rel.Y * SinYaw,
			-Rel.X * SinYaw + Rel.Y * CosYaw
		);
	};

	const FVector2D A = ToLocal(P0);
	const FVector2D B = ToLocal(P1);
	const FVector2D Dir = B - A;

	// Standard 2D Liang-Barsky / Slab intersection test on [-Half.X, Half.X] x [-Half.Y, Half.Y]
	float TMin = 0.0f;
	float TMax = 1.0f;

	for (int32 Axis = 0; Axis < 2; ++Axis)
	{
		const float Start = (Axis == 0) ? A.X : A.Y;
		const float Delta = (Axis == 0) ? Dir.X : Dir.Y;
		const float Extent = (Axis == 0) ? Half.X : Half.Y;

		if (FMath::Abs(Delta) < KINDA_SMALL_NUMBER)
		{
			if (Start < -Extent || Start > Extent)
			{
				return false;
			}
		}
		else
		{
			float T1 = (-Extent - Start) / Delta;
			float T2 = ( Extent - Start) / Delta;
			if (T1 > T2) Swap(T1, T2);

			TMin = FMath::Max(TMin, T1);
			TMax = FMath::Min(TMax, T2);
			if (TMin > TMax)
			{
				return false;
			}
		}
	}

	return true;
}

float FCityDsgRelationSolver::ComputeBoxSurfaceDistance2D(const FExportedNode& A, const FExportedNode& B)
{
	const FVector2D CenterA(A.CenterMeters.X, A.CenterMeters.Y);
	const FVector2D CenterB(B.CenterMeters.X, B.CenterMeters.Y);
	const FVector2D HalfA(A.DimensionsMeters.X * 0.5f, A.DimensionsMeters.Y * 0.5f);
	const FVector2D HalfB(B.DimensionsMeters.X * 0.5f, B.DimensionsMeters.Y * 0.5f);

	float SinA, CosA, SinB, CosB;
	FMath::SinCos(&SinA, &CosA, A.YawRad);
	FMath::SinCos(&SinB, &CosB, B.YawRad);

	const FVector2D AxisA[2] = { FVector2D(CosA, SinA), FVector2D(-SinA, CosA) };
	const FVector2D AxisB[2] = { FVector2D(CosB, SinB), FVector2D(-SinB, CosB) };

	const FVector2D Diff = CenterB - CenterA;
	const FVector2D TestAxes[4] = { AxisA[0], AxisA[1], AxisB[0], AxisB[1] };

	for (const FVector2D& Axis : TestAxes)
	{
		const float CenterDist = FMath::Abs(FVector2D::DotProduct(Diff, Axis));
		const float ProjRadiusA =
			HalfA.X * FMath::Abs(FVector2D::DotProduct(AxisA[0], Axis)) +
			HalfA.Y * FMath::Abs(FVector2D::DotProduct(AxisA[1], Axis));
		const float ProjRadiusB =
			HalfB.X * FMath::Abs(FVector2D::DotProduct(AxisB[0], Axis)) +
			HalfB.Y * FMath::Abs(FVector2D::DotProduct(AxisB[1], Axis));

		if (CenterDist > ProjRadiusA + ProjRadiusB)
		{
			auto PointToObbDist = [](const FVector2D& Pt, const FVector2D& BoxCenter, const FVector2D& BoxHalf, float CosYaw, float SinYaw) -> float
			{
				const FVector2D Rel = Pt - BoxCenter;
				const float LocalX =  Rel.X * CosYaw + Rel.Y * SinYaw;
				const float LocalY = -Rel.X * SinYaw + Rel.Y * CosYaw;

				const float Dx = FMath::Max(0.0f, FMath::Abs(LocalX) - BoxHalf.X);
				const float Dy = FMath::Max(0.0f, FMath::Abs(LocalY) - BoxHalf.Y);
				return FMath::Sqrt(Dx * Dx + Dy * Dy);
			};

			const FVector2D Signs[4] = { {1.f, 1.f}, {1.f, -1.f}, {-1.f, 1.f}, {-1.f, -1.f} };
			float MinDist = FLT_MAX;

			for (const FVector2D& S : Signs)
			{
				const FVector2D CornerA = CenterA + AxisA[0] * (HalfA.X * S.X) + AxisA[1] * (HalfA.Y * S.Y);
				MinDist = FMath::Min(MinDist, PointToObbDist(CornerA, CenterB, HalfB, CosB, SinB));

				const FVector2D CornerB = CenterB + AxisB[0] * (HalfB.X * S.X) + AxisB[1] * (HalfB.Y * S.Y);
				MinDist = FMath::Min(MinDist, PointToObbDist(CornerB, CenterA, HalfA, CosA, SinA));
			}

			return MinDist;
		}
	}

	return 0.0f;
}

void FCityDsgRelationSolver::ComputeRelations(
	const TArray<FExportedNode>& Zones,
	const TArray<FExportedNode>& Objects,
	const FCityDsgSpatialRules& Rules,
	TArray<FExportedEdge>& OutEdges)
{
	OutEdges.Reset();

	// 1. INSIDE: Object center inside closed district polygon
	for (const FExportedNode& Obj : Objects)
	{
		const FVector2D Pt(Obj.CenterMeters.X, Obj.CenterMeters.Y);
		for (const FExportedNode& Zone : Zones)
		{
			if (IsPointInPolygon2D(Pt, Zone.Polygon2DMeters))
			{
				FExportedEdge Edge;
				Edge.Predicate = TEXT("inside");
				Edge.SubjectId = Obj.Id;
				Edge.ObjectIds = { Zone.Id };
				Edge.MetricValue = 1.0f;
				OutEdges.Add(MoveTemp(Edge));
				break;
			}
		}
	}

	// Precompute 2D footprint diagonals and build a scale-safe spatial hash grid
	TArray<float> Diagonals;
	Diagonals.SetNumUninitialized(Objects.Num());

	const float CellSize = FMath::Max(20.0f, Rules.BetweenMaxSpanCapMeters * 0.85f);
	TMap<FIntPoint, TArray<int32>> SpatialGrid;
	TArray<int32> BuildingIndices;

	for (int32 i = 0; i < Objects.Num(); ++i)
	{
		Diagonals[i] = GetFootprintDiagonal2D(Objects[i]);

		const FIntPoint Cell(
			FMath::FloorToInt(Objects[i].CenterMeters.X / CellSize),
			FMath::FloorToInt(Objects[i].CenterMeters.Y / CellSize)
		);
		SpatialGrid.FindOrAdd(Cell).Add(i);

		if (Objects[i].ClassName == TEXT("building") || Objects[i].ClassName == TEXT("skyscraper"))
		{
			BuildingIndices.Add(i);
		}
	}

	// Helper: Checks if any solid building/skyscraper blocks the 2D line of sight between P0 and P1
	auto IsOccludedByBuilding = [&](const FVector2D& P0, const FVector2D& P1, int32 IgnoreIdx1, int32 IgnoreIdx2, int32 IgnoreIdx3 = INDEX_NONE) -> bool
	{
		if (!Rules.bCheckLineOfSightForNextTo) return false;

		for (int32 BldgIdx : BuildingIndices)
		{
			if (BldgIdx == IgnoreIdx1 || BldgIdx == IgnoreIdx2 || BldgIdx == IgnoreIdx3) continue;
			if (SegmentIntersectsObb2D(P0, P1, Objects[BldgIdx]))
			{
				return true;
			}
		}
		return false;
	};

	// 2. NEXT_TO & 3. BETWEEN
	for (int32 i = 0; i < Objects.Num(); ++i)
	{
		const FExportedNode& ObjA = Objects[i];
		const FVector2D PosA(ObjA.CenterMeters.X, ObjA.CenterMeters.Y);
		const float DiagA = Diagonals[i];

		const FIntPoint CenterCell(
			FMath::FloorToInt(PosA.X / CellSize),
			FMath::FloorToInt(PosA.Y / CellSize)
		);

		TArray<int32> NearbyIndices;
		for (int32 dx = -1; dx <= 1; ++dx)
		{
			for (int32 dy = -1; dy <= 1; ++dy)
			{
				if (const TArray<int32>* Bucket = SpatialGrid.Find(CenterCell + FIntPoint(dx, dy)))
				{
					NearbyIndices.Append(*Bucket);
				}
			}
		}

		// --- 2. NEXT_TO (Scale-adaptive OBB distance + line-of-sight check) ---
		for (int32 j : NearbyIndices)
		{
			if (j <= i) continue;

			const FExportedNode& ObjB = Objects[j];
			const float SurfDist = ComputeBoxSurfaceDistance2D(ObjA, ObjB);

			if (Rules.bExcludeIntersectingFromNextTo && SurfDist <= KINDA_SMALL_NUMBER)
			{
				continue;
			}

			const float AdaptiveMaxDist = FMath::Clamp(
				Rules.NextToScaleFactor * FMath::Max(DiagA, Diagonals[j]),
				Rules.NextToMinDistanceMeters,
				Rules.NextToMaxDistanceCapMeters
			);

			if (SurfDist <= AdaptiveMaxDist)
			{
				const FVector2D PosB(ObjB.CenterMeters.X, ObjB.CenterMeters.Y);
				if (IsOccludedByBuilding(PosA, PosB, i, j))
				{
					continue;
				}

				const float Confidence = FMath::Clamp(1.0f - (SurfDist / AdaptiveMaxDist), 0.01f, 1.0f);

				FExportedEdge Edge;
				Edge.Predicate = TEXT("next_to");
				Edge.SubjectId = ObjA.Id;
				Edge.ObjectIds = { ObjB.Id };
				Edge.MetricValue = Confidence;
				OutEdges.Add(MoveTemp(Edge));
			}
		}

		// --- 3. BETWEEN (Scale-compatible anchors + anchor-width visual corridor) ---
		for (int32 idx1 = 0; idx1 < NearbyIndices.Num(); ++idx1)
		{
			const int32 b = NearbyIndices[idx1];
			if (b == i) continue;

			const float DiagB = Diagonals[b];

			for (int32 idx2 = idx1 + 1; idx2 < NearbyIndices.Num(); ++idx2)
			{
				const int32 c = NearbyIndices[idx2];
				if (c == i) continue;

				const float DiagC = Diagonals[c];

				// Prevent tiny props (street lamps) from framing massive structures (skyscrapers)
				if (FMath::Min(DiagB, DiagC) < Rules.BetweenMinAnchorToSubjectScaleRatio * DiagA)
				{
					continue;
				}

				const FVector2D PosB(Objects[b].CenterMeters.X, Objects[b].CenterMeters.Y);
				const FVector2D PosC(Objects[c].CenterMeters.X, Objects[c].CenterMeters.Y);

				const FVector2D BC = PosC - PosB;
				const float SpanSq = BC.SizeSquared();
				if (SpanSq < 1.0f) continue;

				const float AdaptiveMaxSpan = FMath::Clamp(
					Rules.BetweenSpanScaleFactor * 0.5f * (DiagB + DiagC),
					Rules.BetweenMinSpanMeters,
					Rules.BetweenMaxSpanCapMeters
				);

				if (SpanSq > AdaptiveMaxSpan * AdaptiveMaxSpan)
				{
					continue;
				}

				const float T = FVector2D::DotProduct(PosA - PosB, BC) / SpanSq;
				if (T < 0.25f || T > 0.75f)
				{
					continue;
				}

				const float Span = FMath::Sqrt(SpanSq);
				const FVector2D UnitNormal(-BC.Y / Span, BC.X / Span);

				// Corridor half-width equals the average projected half-width of anchors B and C
				const float AnchorCorridorHalfWidth = 0.5f * (
					GetProjectedHalfWidth2D(Objects[b], UnitNormal) +
					GetProjectedHalfWidth2D(Objects[c], UnitNormal)
				);
				const float CorridorRadius = FMath::Max(Rules.BetweenMinCorridorRadiusMeters, AnchorCorridorHalfWidth);

				const FVector2D Proj = PosB + T * BC;
				const float PerpDist = FVector2D::Distance(PosA, Proj);

				if (PerpDist <= CorridorRadius)
				{
					// Ensure neither half of the triplet is blocked by an intervening building
					if (IsOccludedByBuilding(PosA, PosB, i, b, c) || IsOccludedByBuilding(PosA, PosC, i, b, c))
					{
						continue;
					}

					// Graded confidence combining lateral alignment and midpoint centrality
					const float LateralScore = 1.0f - (PerpDist / CorridorRadius);
					const float LongitudinalScore = 1.0f - (FMath::Abs(T - 0.5f) / 0.25f);
					const float Confidence = FMath::Clamp(0.7f * LateralScore + 0.3f * LongitudinalScore, 0.01f, 1.0f);

					FExportedEdge Edge;
					Edge.Predicate = TEXT("between");
					Edge.SubjectId = ObjA.Id;
					Edge.ObjectIds = { Objects[b].Id, Objects[c].Id };
					Edge.MetricValue = Confidence;
					OutEdges.Add(MoveTemp(Edge));
				}
			}
		}
	}
}