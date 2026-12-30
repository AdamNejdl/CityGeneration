#include "CityDsgUtils.h"
#include "GameFramework/Actor.h"
#include "Components/ActorComponent.h"
#include "Engine/StaticMesh.h"

namespace CityDsgUtils
{
	FVector UePosToDsgMeters(const FVector& UePos)
	{
		// UE5: X dopředu, Y doprava, Z nahoru (cm)
		// ROS / Spark-DSG: X dopředu, Y doleva, Z nahoru (m)
		return FVector(UePos.X * 0.01f, -UePos.Y * 0.01f, UePos.Z * 0.01f);
	}

	FVector UeExtentToDsgDimensions(const FVector& UeFullSize)
	{
		return FVector(FMath::Abs(UeFullSize.X) * 0.01f, FMath::Abs(UeFullSize.Y) * 0.01f, FMath::Abs(UeFullSize.Z) * 0.01f);
	}

	float UeYawToDsgRad(float UeYawDeg)
	{
		return FMath::DegreesToRadians(-UeYawDeg);
	}

	FVector DsgMetersToUePos(const FVector& DsgPos)
	{
		// Inverzní převod: ROS/Spark-DSG (m, Right-Handed) -> UE5 (cm, Left-Handed)
		return FVector(DsgPos.X * 100.0f, -DsgPos.Y * 100.0f, DsgPos.Z * 100.0f);
	}

	FVector DsgDimensionsToUeHalfExtent(const FVector& DsgDims)
	{
		// DsgDims je plný rozměr v metrech -> UE očekává poloviční rozměr (half-extent) v cm
		return DsgDims * 50.0f;
	}

	ESemanticCategory ClassifyEntity(const AActor* Actor, const UActorComponent* Comp, const UStaticMesh* Mesh)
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

	FString CategoryToString(ESemanticCategory Cat)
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
}

