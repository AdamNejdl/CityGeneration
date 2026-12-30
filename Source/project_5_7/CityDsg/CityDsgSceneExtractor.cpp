#include "CityDsgSceneExtractor.h"
#include "CityDsgUtils.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/StaticMesh.h"

void FCityDsgSceneExtractor::CollectDistricts(UWorld* World, const AActor* IgnoredActor, TArray<FExportedNode>& OutZones)
{
	OutZones.Reset();
	if (!World)
	{
		return;
	}

	int32 ZoneCounter = 0;

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor || Actor == IgnoredActor) continue;

		if (Actor->IsHidden()) continue;
#if WITH_EDITOR
		if (Actor->IsHiddenEd()) continue;
#endif

		USplineComponent* Spline = Actor->FindComponentByClass<USplineComponent>();
		if (!Spline) continue;

		// Rozpozná distrikt podle Actor Tagu "District" nebo podle názvu Blueprint třídy (např. BP_District)
		const ESemanticCategory Cat = CityDsgUtils::ClassifyEntity(Actor, Spline, nullptr);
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
			const FVector DsgPt = CityDsgUtils::UePosToDsgMeters(WorldPt);
			ZoneNode.Polygon2DMeters.Add(FVector2D(DsgPt.X, DsgPt.Y));
			Bounds += DsgPt;
		}

		ZoneNode.CenterMeters = Bounds.GetCenter();
		ZoneNode.DimensionsMeters = Bounds.GetSize();
		ZoneNode.DimensionsMeters.Z = FMath::Max(ZoneNode.DimensionsMeters.Z, 20.0f); // Výchozí výška zóny 20 m

		OutZones.Add(MoveTemp(ZoneNode));
	}
}

void FCityDsgSceneExtractor::CollectObjects(UWorld* World, const AActor* IgnoredActor, TArray<FExportedNode>& OutObjects)
{
	OutObjects.Reset();
	if (!World)
	{
		return;
	}

	int32 ObjCounter = 0;
	TSet<FString> LoggedUnknownMeshes;

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor || Actor == IgnoredActor) continue;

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
			ESemanticCategory Cat = CityDsgUtils::ClassifyEntity(Actor, SMC, Mesh);

			// Pokud celý Actor nese tag/název District (např. PCG spawnuje budovy přímo na BP_District),
			// vyhodnotíme konkrétní komponentu a její StaticMesh samostatně bez vlivu Actor tagu:
			if (Cat == ESemanticCategory::District)
			{
				Cat = CityDsgUtils::ClassifyEntity(nullptr, SMC, Mesh);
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
					Node.ClassName = CityDsgUtils::CategoryToString(Cat);
					Node.CenterMeters = CityDsgUtils::UePosToDsgMeters(WorldCenter);
					Node.DimensionsMeters = CityDsgUtils::UeExtentToDsgDimensions(WorldSize);
					Node.YawRad = CityDsgUtils::UeYawToDsgRad(WorldXf.GetRotation().Rotator().Yaw);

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
				Node.ClassName = CityDsgUtils::CategoryToString(Cat);
				Node.CenterMeters = CityDsgUtils::UePosToDsgMeters(WorldCenter);
				Node.DimensionsMeters = CityDsgUtils::UeExtentToDsgDimensions(WorldSize);
				Node.YawRad = CityDsgUtils::UeYawToDsgRad(WorldXf.GetRotation().Rotator().Yaw);

				OutObjects.Add(MoveTemp(Node));
			}
		}
	}
}