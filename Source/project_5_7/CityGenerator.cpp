

#include "CityGenerator.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/LineBatchComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"
#include "EngineUtils.h"
#include "Dom/JsonObject.h"
#include "Data/PCGPointData.h"
#include "DrawDebugHelpers.h"
#include "PCGGraph.h"
#include "Kismet/GameplayStatics.h"
#include "Metadata/PCGMetadata.h"
#include "Metadata/Accessors/PCGAttributeAccessorHelpers.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "SparkDsgIncludes.h"


ACityGenerator::ACityGenerator()
{
	PrimaryActorTick.bCanEverTick = false;
    // RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("RootComponent"));
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	RelationLineBatch = CreateDefaultSubobject<ULineBatchComponent>(TEXT("RelationLineBatch"));
	RelationLineBatch->SetupAttachment(SceneRoot);
}

void ACityGenerator::ImportSplinesFromJson()
{
	UWorld* World = GetWorld();
	if (!World) return;

	if (SplinesJsonFile.FilePath.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("SplinesJsonFile is not set! Select a JSON file in the Details panel."));
		return;
	}

	// Convert relative path (if picked inside Content/Project) to full disk path
	FString FullPath = FPaths::ConvertRelativePathToFull(SplinesJsonFile.FilePath);

	FString JsonString;
	if (!FFileHelper::LoadFileToString(JsonString, *FullPath))
	{
		UE_LOG(LogTemp, Error, TEXT("Failed to load JSON file: %s"), *FullPath);
		return;
	}

	TSharedPtr<FJsonObject> RootObject;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonString);
	if (!FJsonSerializer::Deserialize(Reader, RootObject) || !RootObject.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("Failed to parse JSON in: %s"), *FullPath);
		return;
	}

	const TArray<TSharedPtr<FJsonValue>>* SplinesArray;
	if (!RootObject->TryGetArrayField(TEXT("Splines"), SplinesArray))
	{
		UE_LOG(LogTemp, Warning, TEXT("JSON does not contain 'Splines' array."));
		return;
	}

	// Clear old imported splines before spawning new ones
	ClearImportedSplines();

	const FVector OriginOffset = GetActorLocation();
	int32 SpawnedCount = 0;

	for (const TSharedPtr<FJsonValue>& SplineVal : *SplinesArray)
	{
		TSharedPtr<FJsonObject> SplineObj = SplineVal->AsObject();
		if (!SplineObj.IsValid()) continue;

		const TArray<TSharedPtr<FJsonValue>>* PointsArray;
		if (!SplineObj->TryGetArrayField(TEXT("Points"), PointsArray) || PointsArray->Num() < 2)
			continue;

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		AActor* SplineActor = World->SpawnActor<AActor>(AActor::StaticClass(), OriginOffset, FRotator::ZeroRotator, SpawnParams);
		if (!SplineActor) continue;

		USplineComponent* SplineComp = NewObject<USplineComponent>(SplineActor, TEXT("RoadSplineComponent"));
		SplineComp->RegisterComponent();
		SplineActor->SetRootComponent(SplineComp);
		SplineActor->AddInstanceComponent(SplineComp); // Ensures the component persists in the editor Outliner
		SplineComp->ClearSplinePoints(false);

		FString HighwayType = TEXT("unclassified");
		SplineObj->TryGetStringField(TEXT("HighwayType"), HighwayType);

		FString RoadName = TEXT("Unnamed");
		SplineObj->TryGetStringField(TEXT("Name"), RoadName);

		int64 OsmId = 0;
		SplineObj->TryGetNumberField(TEXT("OsmId"), OsmId);

		// Tag actors so your PCG Graph can filter by "OSM_Road" or specific highway types (e.g. "primary")
		SplineActor->Tags.Add(FName("Road"));
		SplineActor->Tags.Add(FName(*HighwayType));

#if WITH_EDITOR
		SplineActor->SetActorLabel(FString::Printf(TEXT("Spline_%s_%lld_%s"), *HighwayType, OsmId, *RoadName));
		SplineActor->SetFolderPath(FName("OSM_Imported_Roads"));
#endif

		for (int32 i = 0; i < PointsArray->Num(); ++i)
		{
			TSharedPtr<FJsonObject> PtObj = (*PointsArray)[i]->AsObject();
			if (!PtObj.IsValid()) continue;

			FVector PointLoc(
				PtObj->GetNumberField(TEXT("X")),
				PtObj->GetNumberField(TEXT("Y")),
				PtObj->GetNumberField(TEXT("Z"))
			);

			SplineComp->AddSplinePoint(OriginOffset + PointLoc, ESplineCoordinateSpace::World, false);
			SplineComp->SetSplinePointType(i, ESplinePointType::Curve, false);
		}

		SplineComp->UpdateSpline();
		SpawnedCount++;
	}

	UE_LOG(LogTemp, Log, TEXT("Successfully imported %d road splines into level."), SpawnedCount);
}

void ACityGenerator::ClearImportedSplines()
{
	UWorld* World = GetWorld();
	if (!World) return;

	TArray<AActor*> ExistingSplines;
	UGameplayStatics::GetAllActorsWithTag(World, FName("Road"), ExistingSplines);

	for (AActor* Actor : ExistingSplines)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
}


FVector ACityGenerator::UePosToDsgMeters(const FVector& UePos)
{
	// UE5: X dopředu, Y doprava, Z nahoru (cm)
	// ROS / Spark-DSG: X dopředu, Y doleva, Z nahoru (m)
	return FVector(UePos.X * 0.01f, -UePos.Y * 0.01f, UePos.Z * 0.01f);
}

FVector ACityGenerator::UeExtentToDsgDimensions(const FVector& UeFullSize)
{
	return FVector(FMath::Abs(UeFullSize.X) * 0.01f, FMath::Abs(UeFullSize.Y) * 0.01f, FMath::Abs(UeFullSize.Z) * 0.01f);
}

float ACityGenerator::UeYawToDsgRad(float UeYawDeg)
{
	return FMath::DegreesToRadians(-UeYawDeg);
}

ESemanticCategory ACityGenerator::ClassifyEntity(const AActor* Actor, const UActorComponent* Comp, const UStaticMesh* Mesh)
{
	auto CheckKeyword = [](const FString& Text) -> ESemanticCategory
	{
		if (Text.Contains(TEXT("Road"), ESearchCase::IgnoreCase) || Text.Contains(TEXT("Silnice"), ESearchCase::IgnoreCase) || Text.Contains(TEXT("Asphalt"), ESearchCase::IgnoreCase))
			return ESemanticCategory::Road;
		if (Text.Contains(TEXT("District"), ESearchCase::IgnoreCase) || Text.Contains(TEXT("Zone"), ESearchCase::IgnoreCase))
			return ESemanticCategory::District;
		if (Text.Contains(TEXT("Building"), ESearchCase::IgnoreCase) || Text.Contains(TEXT("House"), ESearchCase::IgnoreCase) || Text.Contains(TEXT("Barak"), ESearchCase::IgnoreCase))
			return ESemanticCategory::Building;
		if (Text.Contains(TEXT("Car"), ESearchCase::IgnoreCase) || Text.Contains(TEXT("Vehicle"), ESearchCase::IgnoreCase) || Text.Contains(TEXT("Auto"), ESearchCase::IgnoreCase))
			return ESemanticCategory::Car;
		if (Text.Contains(TEXT("Lamp"), ESearchCase::IgnoreCase) || Text.Contains(TEXT("Light"), ESearchCase::IgnoreCase) || Text.Contains(TEXT("Pole"), ESearchCase::IgnoreCase))
			return ESemanticCategory::StreetLamp;
		if (Text.Contains(TEXT("Tree"), ESearchCase::IgnoreCase) || Text.Contains(TEXT("Strom"), ESearchCase::IgnoreCase) || Text.Contains(TEXT("Bush"), ESearchCase::IgnoreCase))
			return ESemanticCategory::Tree;
		return ESemanticCategory::Unknown;
	};

	// 1. Priorita: Component Tags (nastavené např. v PCG StaticMeshSpawneru)
	if (Comp)
	{
		for (const FName& Tag : Comp->ComponentTags)
		{
			ESemanticCategory Cat = CheckKeyword(Tag.ToString());
			if (Cat != ESemanticCategory::Unknown) return Cat;
		}
	}

	// 2. Priorita: Actor Tags
	if (Actor)
	{
		for (const FName& Tag : Actor->Tags)
		{
			ESemanticCategory Cat = CheckKeyword(Tag.ToString());
			if (Cat != ESemanticCategory::Unknown) return Cat;
		}
	}

	// 3. Fallback: Název Static Meshe
	if (Mesh)
	{
		ESemanticCategory Cat = CheckKeyword(Mesh->GetName());
		if (Cat != ESemanticCategory::Unknown) return Cat;
	}

	// 4. Fallback: Název Actoru
	if (Actor)
	{
#if WITH_EDITOR
		ESemanticCategory Cat = CheckKeyword(Actor->GetActorLabel());
#else
		ESemanticCategory Cat = CheckKeyword(Actor->GetName());
#endif
		if (Cat != ESemanticCategory::Unknown) return Cat;
	}

	return ESemanticCategory::Unknown;
}

FString ACityGenerator::CategoryToString(ESemanticCategory Cat)
{
	switch (Cat)
	{
	case ESemanticCategory::District:   return TEXT("district");
	case ESemanticCategory::Building:   return TEXT("building");
	case ESemanticCategory::Car:        return TEXT("car");
	case ESemanticCategory::StreetLamp: return TEXT("street_lamp");
	case ESemanticCategory::Tree:       return TEXT("tree");
	case ESemanticCategory::Road:       return TEXT("road");
	default:                            return TEXT("unknown");
	}
}

void ACityGenerator::CollectDistricts(UWorld* World, TArray<FExportedNode>& OutZones)
{
	int32 ZoneCounter = 0;

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor || Actor == this) continue;

		if (Actor->IsHidden()) continue;
#if WITH_EDITOR
		if (Actor->IsHiddenEd()) continue;
#endif
		
		USplineComponent* Spline = Actor->FindComponentByClass<USplineComponent>();
		if (!Spline) continue;

		// Rozpozná distrikt podle Actor Tagu "District" nebo podle názvu Blueprint třídy (např. BP_District)
		const ESemanticCategory Cat = ClassifyEntity(Actor, Spline, nullptr);
		const bool bIsDistrictClass = Actor->GetClass()->GetName().Contains(TEXT("District"), ESearchCase::IgnoreCase);

		if (Cat != ESemanticCategory::District && !bIsDistrictClass)
		{
			continue;
		}

		const int32 NumPts = Spline->GetNumberOfSplinePoints();
		if (NumPts < 3) continue;

		FExportedNode ZoneNode;
		ZoneNode.Id = FString::Printf(TEXT("R_%d"), ZoneCounter++);
		ZoneNode.SemanticLabel = static_cast<int32>(ESemanticCategory::District);
		ZoneNode.ClassName = TEXT("district");
		ZoneNode.bIsZone = true;

		FBox Bounds(ForceInit);
		for (int32 i = 0; i < NumPts; ++i)
		{
			const FVector WorldPt = Spline->GetLocationAtSplinePoint(i, ESplineCoordinateSpace::World);
			const FVector DsgPt = UePosToDsgMeters(WorldPt);
			ZoneNode.Polygon2DMeters.Add(FVector2D(DsgPt.X, DsgPt.Y));
			Bounds += DsgPt;
		}

		ZoneNode.CenterMeters = Bounds.GetCenter();
		ZoneNode.DimensionsMeters = Bounds.GetSize();
		ZoneNode.DimensionsMeters.Z = FMath::Max(ZoneNode.DimensionsMeters.Z, 20.0f); // Výchozí výška zóny 20 m

		OutZones.Add(MoveTemp(ZoneNode));
	}
}

void ACityGenerator::CollectObjects(UWorld* World, TArray<FExportedNode>& OutObjects)
{
	int32 ObjCounter = 0;
	TSet<FString> LoggedUnknownMeshes;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor || Actor == this) continue;

		if (Actor->IsHidden()) continue;
#if WITH_EDITOR
		if (Actor->IsHiddenEd()) continue;
#endif
		
		// Projdeme všechny StaticMeshComponenty i InstancedStaticMeshComponenty (výstup z PCG)
		TArray<UStaticMeshComponent*> MeshComps;
		Actor->GetComponents<UStaticMeshComponent>(MeshComps);

		for (UStaticMeshComponent* SMC : MeshComps)
		{
			if (!SMC || !SMC->GetStaticMesh()) continue;

			if (SMC->bIsEditorOnly || !SMC->IsVisible() || SMC->IsA<USplineMeshComponent>())
			{
				continue;
			}
			
			UStaticMesh* Mesh = SMC->GetStaticMesh();
			ESemanticCategory Cat = ClassifyEntity(Actor, SMC, Mesh);

			// Pokud celý Actor nese tag/název District (např. PCG spawnuje budovy přímo na BP_District),
			// vyhodnotíme konkrétní komponentu a její StaticMesh samostatně bez vlivu Actor tagu:
			if (Cat == ESemanticCategory::District)
			{
				Cat = ClassifyEntity(nullptr, SMC, Mesh);
			}

			if (Cat == ESemanticCategory::Unknown)
			{
				if (!LoggedUnknownMeshes.Contains(Mesh->GetName()))
				{
					LoggedUnknownMeshes.Add(Mesh->GetName());
					UE_LOG(LogTemp, Warning, TEXT("[SparkDSG] Ignored Unknown mesh: %s (Actor: %s)"),
						*Mesh->GetName(), *Actor->GetName());
				}
				continue;
			}
			
			if (Cat == ESemanticCategory::Road || Cat == ESemanticCategory::District)
			{
				continue;
			}

			const FBox LocalBox = Mesh->GetBoundingBox();
			const FVector LocalCenter = LocalBox.GetCenter();
			const FVector LocalSize = LocalBox.GetSize();

			// 1. Případ: PCG InstancedStaticMeshComponent (stovky/tisíce instancí v jedné komponentě)
			if (UInstancedStaticMeshComponent* ISMC = Cast<UInstancedStaticMeshComponent>(SMC))
			{
				const int32 InstanceCount = ISMC->GetInstanceCount();
				for (int32 i = 0; i < InstanceCount; ++i)
				{
					FTransform WorldXf;
					if (!ISMC->GetInstanceTransform(i, WorldXf, true)) continue;

					// Skutečný geometrický střed (ne pivot u země)
					const FVector WorldCenter = WorldXf.TransformPosition(LocalCenter);
					const FVector WorldSize = LocalSize * WorldXf.GetScale3D().GetAbs();

					FExportedNode Node;
					Node.Id = FString::Printf(TEXT("O_%d"), ObjCounter++);
					Node.SemanticLabel = static_cast<int32>(Cat);
					Node.ClassName = CategoryToString(Cat);
					Node.CenterMeters = UePosToDsgMeters(WorldCenter);
					Node.DimensionsMeters = UeExtentToDsgDimensions(WorldSize);
					Node.YawRad = UeYawToDsgRad(WorldXf.GetRotation().Rotator().Yaw);

					OutObjects.Add(MoveTemp(Node));
				}
			}
			// 2. Případ: Samostatný StaticMeshActor / komponenta
			else
			{
				const FTransform WorldXf = SMC->GetComponentTransform();
				const FVector WorldCenter = WorldXf.TransformPosition(LocalCenter);
				const FVector WorldSize = LocalSize * WorldXf.GetScale3D().GetAbs();

				FExportedNode Node;
				Node.Id = FString::Printf(TEXT("O_%d"), ObjCounter++);
				Node.SemanticLabel = static_cast<int32>(Cat);
				Node.ClassName = CategoryToString(Cat);
				Node.CenterMeters = UePosToDsgMeters(WorldCenter);
				Node.DimensionsMeters = UeExtentToDsgDimensions(WorldSize);
				Node.YawRad = UeYawToDsgRad(WorldXf.GetRotation().Rotator().Yaw);

				OutObjects.Add(MoveTemp(Node));
			}
		}
	}
}

bool ACityGenerator::IsPointInPolygon2D(const FVector2D& Point, const TArray<FVector2D>& Polygon)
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


float ACityGenerator::GetFootprintDiagonal2D(const FExportedNode& Node)
{
	return FMath::Sqrt(
		Node.DimensionsMeters.X * Node.DimensionsMeters.X +
		Node.DimensionsMeters.Y * Node.DimensionsMeters.Y
	);
}

float ACityGenerator::GetProjectedHalfWidth2D(const FExportedNode& Box, const FVector2D& UnitNormal)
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

bool ACityGenerator::SegmentIntersectsObb2D(const FVector2D& P0, const FVector2D& P1, const FExportedNode& Box)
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

float ACityGenerator::ComputeBoxSurfaceDistance2D(const FExportedNode& A, const FExportedNode& B)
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

void ACityGenerator::ComputeRelations(
	const TArray<FExportedNode>& Zones,
	const TArray<FExportedNode>& Objects,
	TArray<FExportedEdge>& OutEdges)
{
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

	const float CellSize = FMath::Max(20.0f, BetweenMaxSpanCapMeters * 0.85f);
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
		if (!bCheckLineOfSightForNextTo) return false;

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

			if (bExcludeIntersectingFromNextTo && SurfDist <= KINDA_SMALL_NUMBER)
			{
				continue;
			}

			const float AdaptiveMaxDist = FMath::Clamp(
				NextToScaleFactor * FMath::Max(DiagA, Diagonals[j]),
				NextToMinDistanceMeters,
				NextToMaxDistanceCapMeters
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
				if (FMath::Min(DiagB, DiagC) < BetweenMinAnchorToSubjectScaleRatio * DiagA)
				{
					continue;
				}

				const FVector2D PosB(Objects[b].CenterMeters.X, Objects[b].CenterMeters.Y);
				const FVector2D PosC(Objects[c].CenterMeters.X, Objects[c].CenterMeters.Y);

				const FVector2D BC = PosC - PosB;
				const float SpanSq = BC.SizeSquared();
				if (SpanSq < 1.0f) continue;

				const float AdaptiveMaxSpan = FMath::Clamp(
					BetweenSpanScaleFactor * 0.5f * (DiagB + DiagC),
					BetweenMinSpanMeters,
					BetweenMaxSpanCapMeters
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
				const float CorridorRadius = FMath::Max(BetweenMinCorridorRadiusMeters, AnchorCorridorHalfWidth);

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
bool ACityGenerator::SaveToSparkDsgFile(const FString& FilePath, const TArray<FExportedNode>& Zones, const TArray<FExportedNode>& Objects, const TArray<FExportedEdge>& Edges) const
{
	spark_dsg::DynamicSceneGraph Graph;

	// 1. Graph-level metadata & semantic labelspace matching ESemanticCategory
	nlohmann::json Labelspace = {
		{"0", "unknown"},
		{"1", "building"},
		{"2", "car"},
		{"3", "street_lamp"},
		{"4", "tree"},
		{"99", "road"},
		{"100", "district"}
	};

	FString MapName = TEXT("unknown");
	if (const UWorld* World = GetWorld())
	{
		MapName = World->GetMapName();
		MapName.RemoveFromStart(World->StreamingLevelsPrefix);
	}

	Graph.metadata.set(nlohmann::json{
		{"map_name", TCHAR_TO_UTF8(*MapName)},
		{"coordinate_system", "RightHanded_ZUp_Meters"},
		{"labelspace", Labelspace}
	});

	// Maps your string IDs ("R_0", "O_0", ...) to spark_dsg NodeSymbols
	TMap<FString, spark_dsg::NodeSymbol> IdToSymbol;
	IdToSymbol.Reserve(Zones.Num() + Objects.Num());

	// 2. Add Districts to DsgLayers::ROOMS
	for (int32 i = 0; i < Zones.Num(); ++i)
	{
		const FExportedNode& Zone = Zones[i];
		const spark_dsg::NodeSymbol RoomSym('r', static_cast<size_t>(i));

		auto RoomAttrs = std::make_unique<spark_dsg::RoomNodeAttributes>();
		RoomAttrs->name = TCHAR_TO_UTF8(*Zone.Id);
		RoomAttrs->semantic_label = static_cast<spark_dsg::SemanticLabel>(Zone.SemanticLabel);
		RoomAttrs->position = Eigen::Vector3d(
			Zone.CenterMeters.X,
			Zone.CenterMeters.Y,
			Zone.CenterMeters.Z
		);

		const Eigen::Vector3f Dims(
			Zone.DimensionsMeters.X,
			Zone.DimensionsMeters.Y,
			Zone.DimensionsMeters.Z
		);
		const Eigen::Vector3f Center = RoomAttrs->position.cast<float>();
		RoomAttrs->bounding_box = spark_dsg::BoundingBox(Dims, Center, Eigen::Quaternionf::Identity());

		nlohmann::json PolygonJson = nlohmann::json::array();
		for (const FVector2D& Pt : Zone.Polygon2DMeters)
		{
			PolygonJson.push_back({Pt.X, Pt.Y});
		}

		RoomAttrs->metadata.set(nlohmann::json{
			{"ue_id", TCHAR_TO_UTF8(*Zone.Id)},
			{"class", TCHAR_TO_UTF8(*Zone.ClassName)},
			{"polygon_2d_meters", PolygonJson}
		});

		if (Graph.emplaceNode(spark_dsg::DsgLayers::ROOMS, RoomSym, std::move(RoomAttrs)))
		{
			IdToSymbol.Add(Zone.Id, RoomSym);
		}
	}

	// 3. Add Objects (buildings, cars, street_lamps, trees) to DsgLayers::OBJECTS
	for (int32 i = 0; i < Objects.Num(); ++i)
	{
		const FExportedNode& Obj = Objects[i];
		const spark_dsg::NodeSymbol ObjSym('o', static_cast<size_t>(i));

		auto ObjAttrs = std::make_unique<spark_dsg::ObjectNodeAttributes>();
		ObjAttrs->name = TCHAR_TO_UTF8(*Obj.Id);
		ObjAttrs->semantic_label = static_cast<spark_dsg::SemanticLabel>(Obj.SemanticLabel);
		ObjAttrs->position = Eigen::Vector3d(
			Obj.CenterMeters.X,
			Obj.CenterMeters.Y,
			Obj.CenterMeters.Z
		);

		const Eigen::Vector3f Dims(
			Obj.DimensionsMeters.X,
			Obj.DimensionsMeters.Y,
			Obj.DimensionsMeters.Z
		);
		const Eigen::Vector3f Center = ObjAttrs->position.cast<float>();
		// const Eigen::Matrix3f RotMat = Eigen::AngleAxisf(Obj.YawRad, Eigen::Vector3f::UnitZ()).toRotationMatrix();

		const Eigen::Quaternionf RotQuat(Eigen::AngleAxisf(Obj.YawRad, Eigen::Vector3f::UnitZ()));
		ObjAttrs->bounding_box = spark_dsg::BoundingBox(Dims, Center, RotQuat);

		ObjAttrs->metadata.set(nlohmann::json{
			{"ue_id", TCHAR_TO_UTF8(*Obj.Id)},
			{"class", TCHAR_TO_UTF8(*Obj.ClassName)},
			{"yaw_rad", Obj.YawRad}
		});

		if (Graph.emplaceNode(spark_dsg::DsgLayers::OBJECTS, ObjSym, std::move(ObjAttrs)))
		{
			IdToSymbol.Add(Obj.Id, ObjSym);
		}
	}

	// Helper: Inserts a binary edge or appends relation metadata if the pair already has an edge
	// (e.g., when object A is both "next_to" B and "between" B and C)
	auto UpsertEdge = [&Graph](
		spark_dsg::NodeSymbol Source,
		spark_dsg::NodeSymbol Target,
		float Weight,
		const nlohmann::json& RelationEntry)
	{
		if (Source == Target) return;

		if (const auto* Existing = Graph.findEdge(Source, Target))
		{
			nlohmann::json Meta = Existing->attributes().metadata.get();
			if (!Meta.contains("relations") || !Meta["relations"].is_array())
			{
				Meta["relations"] = nlohmann::json::array();
			}
			Meta["relations"].push_back(RelationEntry);
			Existing->attributes().metadata.set(Meta);
			Existing->attributes().weight = FMath::Max(Existing->attributes().weight, static_cast<double>(Weight));
			return;
		}

		auto EdgeAttrs = std::make_unique<spark_dsg::EdgeAttributes>();
		EdgeAttrs->weighted = true;
		EdgeAttrs->weight = static_cast<double>(Weight);
		EdgeAttrs->metadata.set(nlohmann::json{
			{"primary_predicate", RelationEntry.value("predicate", "")},
			{"relations", nlohmann::json::array({RelationEntry})}
		});

		Graph.insertEdge(Source, Target, std::move(EdgeAttrs));
	};

	// 4. Add spatial relation edges ("inside", "next_to", "between")
	for (const FExportedEdge& Edge : Edges)
	{
		const spark_dsg::NodeSymbol* SubjSym = IdToSymbol.Find(Edge.SubjectId);
		if (!SubjSym) continue;

		if (Edge.Predicate == TEXT("inside") && Edge.ObjectIds.Num() >= 1)
		{
			if (const spark_dsg::NodeSymbol* RoomSym = IdToSymbol.Find(Edge.ObjectIds[0]))
			{
				nlohmann::json RelJson = {
					{"predicate", "inside"},
					{"subject", TCHAR_TO_UTF8(*Edge.SubjectId)},
					{"object", TCHAR_TO_UTF8(*Edge.ObjectIds[0])},
					{"metric", Edge.MetricValue}
				};
				// Inter-layer edge: ROOMS -> OBJECTS
				UpsertEdge(*RoomSym, *SubjSym, Edge.MetricValue, RelJson);
			}
		}
		else if (Edge.Predicate == TEXT("next_to") && Edge.ObjectIds.Num() >= 1)
		{
			if (const spark_dsg::NodeSymbol* TargetSym = IdToSymbol.Find(Edge.ObjectIds[0]))
			{
				nlohmann::json RelJson = {
					{"predicate", "next_to"},
					{"subject", TCHAR_TO_UTF8(*Edge.SubjectId)},
					{"object", TCHAR_TO_UTF8(*Edge.ObjectIds[0])},
					{"metric", Edge.MetricValue}
				};
				UpsertEdge(*SubjSym, *TargetSym, Edge.MetricValue, RelJson);
			}
		}
		else if (Edge.Predicate == TEXT("between") && Edge.ObjectIds.Num() >= 2)
		{
			const spark_dsg::NodeSymbol* AnchorBSym = IdToSymbol.Find(Edge.ObjectIds[0]);
			const spark_dsg::NodeSymbol* AnchorCSym = IdToSymbol.Find(Edge.ObjectIds[1]);
			if (AnchorBSym && AnchorCSym)
			{
				// Store exact ternary triplet on subject node A so multi-anchor triplets stay grouped
				if (const auto* SubjNode = Graph.findNode(*SubjSym))
				{
					nlohmann::json NodeMeta = SubjNode->attributes().metadata.get();
					if (!NodeMeta.contains("between_triplets") || !NodeMeta["between_triplets"].is_array())
					{
						NodeMeta["between_triplets"] = nlohmann::json::array();
					}
					NodeMeta["between_triplets"].push_back({
						{"anchor_b_symbol", AnchorBSym->str()},
						{"anchor_c_symbol", AnchorCSym->str()},
						{"anchor_b_id", TCHAR_TO_UTF8(*Edge.ObjectIds[0])},
						{"anchor_c_id", TCHAR_TO_UTF8(*Edge.ObjectIds[1])},
						{"metric", Edge.MetricValue}
					});
					SubjNode->attributes().metadata.set(NodeMeta);
				}

				// Also link A <-> B and A <-> C in the graph topology
				nlohmann::json RelAB = {
					{"predicate", "between"},
					{"subject", TCHAR_TO_UTF8(*Edge.SubjectId)},
					{"anchor_b", TCHAR_TO_UTF8(*Edge.ObjectIds[0])},
					{"anchor_c", TCHAR_TO_UTF8(*Edge.ObjectIds[1])},
					{"metric", Edge.MetricValue}
				};
				UpsertEdge(*SubjSym, *AnchorBSym, Edge.MetricValue, RelAB);
				UpsertEdge(*SubjSym, *AnchorCSym, Edge.MetricValue, RelAB);
			}
		}
	}

	// 5. Ensure target folder exists and serialize via spark_dsg
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(FilePath), true);
	const std::string StdFilePath(TCHAR_TO_UTF8(*FilePath));

	try
	{
		Graph.save(StdFilePath, /*include_mesh=*/false);

		// Round-trip verification: reload from disk to prove the file is readable and intact
		const auto VerifiedGraph = spark_dsg::DynamicSceneGraph::load(StdFilePath);
		if (!VerifiedGraph)
		{
			UE_LOG(LogTemp, Error, TEXT("[SparkDSG] Soubor ulozen, ale nelze ho znovu nacist: %s"), *FilePath);
			return false;
		}

		const size_t RoomCount = VerifiedGraph->hasLayer(spark_dsg::DsgLayers::ROOMS)
			? VerifiedGraph->getLayer(spark_dsg::DsgLayers::ROOMS).numNodes() : 0;
		const size_t ObjectCount = VerifiedGraph->hasLayer(spark_dsg::DsgLayers::OBJECTS)
			? VerifiedGraph->getLayer(spark_dsg::DsgLayers::OBJECTS).numNodes() : 0;

		UE_LOG(LogTemp, Log, TEXT("[SparkDSG] Overeno nactenim -> Distrikty: %llu, Objekty: %llu, Hrany: %llu"),
			static_cast<uint64>(RoomCount),
			static_cast<uint64>(ObjectCount),
			static_cast<uint64>(VerifiedGraph->numEdges()));
	}
	catch (const std::exception& Ex)
	{
		UE_LOG(LogTemp, Error, TEXT("[SparkDSG] Vyjimka pri ukladani/overeni DSG: %s"), UTF8_TO_TCHAR(Ex.what()));
		return false;
	}

	return true;
}


void ACityGenerator::ExportGroundTruth()
{
	UWorld* World = GetWorld();
	if (!World) return;

	TArray<FExportedNode> Zones;
	TArray<FExportedNode> Objects;
	TArray<FExportedEdge> Edges;

	CollectDistricts(World, Zones);
	CollectObjects(World, Objects);
	ComputeRelations(Zones, Objects, Edges);

	FString CleanName = OutputFileName.TrimStartAndEnd();
	if (CleanName.IsEmpty())
	{
		CleanName = TEXT("ground_truth_city");
	}

	const FString BaseName = FPaths::GetBaseFilename(CleanName, /*bRemovePath=*/false);
	const FString TargetFileName = BaseName + (bExportBinaryFormat ? TEXT(".sparkdsg") : TEXT(".json"));
	const FString FullPath = FPaths::ProjectSavedDir() / TargetFileName;

	if (SaveToSparkDsgFile(FullPath, Zones, Objects, Edges))
	{
		UE_LOG(LogTemp, Warning, TEXT("[SparkDSG] Export uspesny -> %s"), *FullPath);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("[SparkDSG] Chyba pri ukladani souboru: %s"), *FullPath);
	}

	if (bDrawDebugAfterExport)
	{
		DrawDebugVisualization(Zones, Objects, Edges);
	}
}


//Visualization
FVector ACityGenerator::DsgMetersToUePos(const FVector& DsgPos)
{
	// Inverzní převod: ROS/Spark-DSG (m, Right-Handed) -> UE5 (cm, Left-Handed)
	return FVector(DsgPos.X * 100.0f, -DsgPos.Y * 100.0f, DsgPos.Z * 100.0f);
}

FVector ACityGenerator::DsgDimensionsToUeHalfExtent(const FVector& DsgDims)
{
	// DsgDims je plný rozměr v metrech -> UE DrawDebugBox očekává poloviční rozměr (half-extent) v cm
	return DsgDims * 50.0f;
}

void ACityGenerator::ClearDebugVisualization()
{
	if (RelationLineBatch)
	{
		RelationLineBatch->Flush();
	}
}

void ACityGenerator::VisualizeRelations()
{
	UWorld* World = GetWorld();
	if (!World) return;

	TArray<FExportedNode> Zones;
	TArray<FExportedNode> Objects;
	TArray<FExportedEdge> Edges;

	CollectDistricts(World, Zones);
	CollectObjects(World, Objects);
	ComputeRelations(Zones, Objects, Edges);

	DrawDebugVisualization(Zones, Objects, Edges);
}

void ACityGenerator::DrawDebugVisualization(
	const TArray<FExportedNode>& Zones,
	const TArray<FExportedNode>& Objects,
	const TArray<FExportedEdge>& Edges)
{
	if (!RelationLineBatch) return;

	RelationLineBatch->Flush();

	auto DrawBatchBox = [this](const FVector& Center, const FVector& HalfExtent, const FQuat& Rotation, const FLinearColor& Color, float Thickness)
	{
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
			RelationLineBatch->DrawLine(Corners[BoxEdges[i][0]], Corners[BoxEdges[i][1]], Color, SDPG_World, Thickness, -1.0f);
		}
	};

	auto DrawBatchSphere = [this](const FVector& Center, float Radius, int32 Segments, const FLinearColor& Color, float Thickness)
	{
		const float Step = (2.0f * PI) / Segments;
		for (int32 i = 0; i < Segments; ++i)
		{
			const float A0 = i * Step;
			const float A1 = (i + 1) * Step;
			const float C0 = FMath::Cos(A0) * Radius;
			const float S0 = FMath::Sin(A0) * Radius;
			const float C1 = FMath::Cos(A1) * Radius;
			const float S1 = FMath::Sin(A1) * Radius;

			RelationLineBatch->DrawLine(Center + FVector(C0, S0, 0.0f), Center + FVector(C1, S1, 0.0f), Color, SDPG_World, Thickness, -1.0f);
			RelationLineBatch->DrawLine(Center + FVector(C0, 0.0f, S0), Center + FVector(C1, 0.0f, S1), Color, SDPG_World, Thickness, -1.0f);
			RelationLineBatch->DrawLine(Center + FVector(0.0f, C0, S0), Center + FVector(0.0f, C1, S1), Color, SDPG_World, Thickness, -1.0f);
		}
	};

	TMap<FString, FVector> NodeUePositions;

	// 1. Vykreslení polygonů distriktů (fialově)
	for (const FExportedNode& Zone : Zones)
	{
		const FVector ZoneUeCenter = DsgMetersToUePos(Zone.CenterMeters);
		NodeUePositions.Add(Zone.Id, ZoneUeCenter);

		const int32 NumPts = Zone.Polygon2DMeters.Num();
		for (int32 i = 0; i < NumPts; ++i)
		{
			const FVector2D& P1 = Zone.Polygon2DMeters[i];
			const FVector2D& P2 = Zone.Polygon2DMeters[(i + 1) % NumPts];

			const FVector StartUe(P1.X * 100.0f, -P1.Y * 100.0f, ZoneUeCenter.Z + 150.0f);
			const FVector EndUe(P2.X * 100.0f, -P2.Y * 100.0f, ZoneUeCenter.Z + 150.0f);

			RelationLineBatch->DrawLine(StartUe, EndUe, FLinearColor(FColor::Magenta), SDPG_World, 12.0f, -1.0f);
		}
	}

	// 2. Vykreslení bounding boxů detekovaných objektů
	for (const FExportedNode& Obj : Objects)
	{
		const FVector UeCenter = DsgMetersToUePos(Obj.CenterMeters);
		NodeUePositions.Add(Obj.Id, UeCenter);

		if (!bShowBoundingBoxes) continue;

		FColor BoxColor = FColor::White;
		if (Obj.ClassName == TEXT("car"))              BoxColor = FColor::Blue;
		else if (Obj.ClassName == TEXT("street_lamp")) BoxColor = FColor::Yellow;
		else if (Obj.ClassName == TEXT("tree"))        BoxColor = FColor::Emerald;

		const FVector HalfExtent = DsgDimensionsToUeHalfExtent(Obj.DimensionsMeters);
		const FQuat Rotation = FQuat(FRotator(0.0f, -FMath::RadiansToDegrees(Obj.YawRad), 0.0f));

		DrawBatchBox(UeCenter, HalfExtent, Rotation, FLinearColor(BoxColor), 3.0f);
	}

	// 3. Vykreslení prostorových relací (posunuté o +80 cm v ose Z pro lepší čitelnost)
	const FVector ZLift(0.0f, 0.0f, 80.0f);

	for (const FExportedEdge& Edge : Edges)
	{
		const FVector* SubjPos = NodeUePositions.Find(Edge.SubjectId);
		if (!SubjPos) continue;

		if (Edge.Predicate == TEXT("inside") && bShowInside && Edge.ObjectIds.Num() >= 1)
		{
			if (const FVector* ZonePos = NodeUePositions.Find(Edge.ObjectIds[0]))
			{
				RelationLineBatch->DrawLine(*SubjPos + ZLift, *ZonePos + ZLift, FLinearColor(FColor::Magenta), SDPG_World, 2.0f, -1.0f);
			}
		}
		else if (Edge.Predicate == TEXT("next_to") && bShowNextTo && Edge.ObjectIds.Num() >= 1)
		{
			if (const FVector* TargetPos = NodeUePositions.Find(Edge.ObjectIds[0]))
			{
				RelationLineBatch->DrawLine(*SubjPos + ZLift, *TargetPos + ZLift, FLinearColor(FColor::Green), SDPG_World, 6.0f, -1.0f);
			}
		}
		else if (Edge.Predicate == TEXT("between") && bShowBetween && Edge.ObjectIds.Num() >= 2)
		{
			const FVector* PosB = NodeUePositions.Find(Edge.ObjectIds[0]);
			const FVector* PosC = NodeUePositions.Find(Edge.ObjectIds[1]);
			if (PosB && PosC)
			{
				RelationLineBatch->DrawLine(*PosB + ZLift, *PosC + ZLift, FLinearColor(FColor::Orange), SDPG_World, 3.0f, -1.0f);
				RelationLineBatch->DrawLine(*SubjPos + ZLift, *PosB + ZLift, FLinearColor(FColor::Cyan), SDPG_World, 6.0f, -1.0f);
				RelationLineBatch->DrawLine(*SubjPos + ZLift, *PosC + ZLift, FLinearColor(FColor::Cyan), SDPG_World, 6.0f, -1.0f);
				DrawBatchSphere(*SubjPos + ZLift, 35.0f, 12, FLinearColor(FColor::Cyan), 4.0f);
			}
		}
	}
}

class SCityGeneratorDebugWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SCityGeneratorDebugWidget) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ACityGenerator>, CityGenerator)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		TWeakObjectPtr<ACityGenerator> WeakGen = InArgs._CityGenerator;

		auto MakeToggle = [WeakGen](
			const FString& Label,
			TFunction<bool(const ACityGenerator*)> Getter,
			TFunction<void(ACityGenerator*, bool)> Setter) -> TSharedRef<SWidget>
		{
			return SNew(SCheckBox)
				.Padding(FMargin(6.0f, 1.0f, 0.0f, 1.0f))
				.IsChecked_Lambda([WeakGen, Getter]() -> ECheckBoxState
				{
					if (const ACityGenerator* Gen = WeakGen.Get())
					{
						return Getter(Gen) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
					}
					return ECheckBoxState::Unchecked;
				})
				.OnCheckStateChanged_Lambda([WeakGen, Setter](ECheckBoxState NewState)
				{
					if (ACityGenerator* Gen = WeakGen.Get())
					{
						Setter(Gen, NewState == ECheckBoxState::Checked);
					}
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(Label))
					.ColorAndOpacity(FLinearColor::White)
				];
		};

		auto MakeButton = [WeakGen](
			const FString& Label,
			TFunction<void(ACityGenerator*)> Action) -> TSharedRef<SWidget>
		{
			return SNew(SButton)
				.HAlign(HAlign_Center)
				.ContentPadding(FMargin(8.0f, 4.0f))
				.Text(FText::FromString(Label))
				.OnClicked_Lambda([WeakGen, Action]() -> FReply
				{
					if (ACityGenerator* Gen = WeakGen.Get())
					{
						Action(Gen);
					}
					return FReply::Handled();
				});
		};

		ChildSlot
		[
			SNew(SOverlay)
			.Visibility(EVisibility::SelfHitTestInvisible)
			+ SOverlay::Slot()
			.HAlign(HAlign_Left)
			.VAlign(VAlign_Top)
			.Padding(16.0f)
			[
				SNew(SBox)
				.WidthOverride(230.0f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(FLinearColor(0.06f, 0.06f, 0.07f, 0.85f))
					.Padding(FMargin(12.0f))
					[
						SNew(SVerticalBox)

						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("Spark DSG Controls")))
							.ColorAndOpacity(FLinearColor::White)
						]

						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
						[ MakeToggle(TEXT("Export Binary (.sparkdsg)"),
							[](const ACityGenerator* G) { return G->bExportBinaryFormat; },
							[](ACityGenerator* G, bool V) { G->bExportBinaryFormat = V; }) ]

						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
						[ MakeToggle(TEXT("Draw Debug After Export"),
							[](const ACityGenerator* G) { return G->bDrawDebugAfterExport; },
							[](ACityGenerator* G, bool V) { G->bDrawDebugAfterExport = V; }) ]

						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
						[ MakeToggle(TEXT("Show Bounding Boxes"),
							[](const ACityGenerator* G) { return G->bShowBoundingBoxes; },
							[](ACityGenerator* G, bool V) { G->bShowBoundingBoxes = V; }) ]

						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
						[ MakeToggle(TEXT("Show Next To"),
							[](const ACityGenerator* G) { return G->bShowNextTo; },
							[](ACityGenerator* G, bool V) { G->bShowNextTo = V; }) ]

						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
						[ MakeToggle(TEXT("Show Between"),
							[](const ACityGenerator* G) { return G->bShowBetween; },
							[](ACityGenerator* G, bool V) { G->bShowBetween = V; }) ]

						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 10.0f)
						[ MakeToggle(TEXT("Show Inside"),
							[](const ACityGenerator* G) { return G->bShowInside; },
							[](ACityGenerator* G, bool V) { G->bShowInside = V; }) ]

						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
						[ MakeButton(TEXT("Export Ground Truth"), [](ACityGenerator* G) { G->ExportGroundTruth(); }) ]

						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
						[ MakeButton(TEXT("Visualize Relations"), [](ACityGenerator* G) { G->VisualizeRelations(); }) ]

						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
						[ MakeButton(TEXT("Clear Debug"), [](ACityGenerator* G) { G->ClearDebugVisualization(); }) ]
					]
				]
			]
		];
	}
};

void ACityGenerator::BeginPlay()
{
	Super::BeginPlay();

	if (!bShowRuntimeUI || !GEngine || !GEngine->GameViewport)
	{
		return;
	}

	RuntimeDebugWidget = SNew(SCityGeneratorDebugWidget)
		.CityGenerator(this);

	GEngine->GameViewport->AddViewportWidgetContent(RuntimeDebugWidget.ToSharedRef(), 100);

	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		PC->bShowMouseCursor = true;
		FInputModeGameAndUI InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(InputMode);
	}
}

void ACityGenerator::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (RuntimeDebugWidget.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(RuntimeDebugWidget.ToSharedRef());
	}
	RuntimeDebugWidget.Reset();

	Super::EndPlay(EndPlayReason);
}
			