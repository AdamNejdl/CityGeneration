#include "CityDsgSerializer.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "SparkDsgIncludes.h"

bool FCityDsgSerializer::Save(
	const FString& FilePath,
	const FString& MapName,
	const TArray<FExportedNode>& Zones,
	const TArray<FExportedNode>& Objects,
	const TArray<FExportedEdge>& Edges)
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