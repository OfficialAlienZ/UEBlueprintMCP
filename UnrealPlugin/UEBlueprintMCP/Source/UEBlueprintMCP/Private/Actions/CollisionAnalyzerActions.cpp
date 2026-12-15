// Copyright (c) 2025 zolnoor. All rights reserved.

#include "Actions/CollisionAnalyzerActions.h"

#if MCP_WITH_COLLISION_ANALYZER

#include "CollisionAnalyzer.h"
#include "CollisionAnalyzerModule.h"
#include "Dom/JsonValue.h"
#include "Framework/Docking/TabManager.h"
#include "GameFramework/Actor.h"
#include "MCPInspectionUtils.h"
#include "Widgets/Docking/SDockTab.h"

namespace
{
	/** Tab registered by CollisionAnalyzerModule.cpp (the name is private to that module). */
	const FName CA_TabId(TEXT("CollisionAnalyzerApp"));

	/**
	 * Recorded queries, or null when the module is not running.
	 * Only the Queries member is read through the concrete class: the engine does not export FCollisionAnalyzer's methods,
	 * so everything else must go through ICollisionAnalyzer.
	 */
	const TArray<FCAQuery>* CA_GetQueries()
	{
		ICollisionAnalyzer* Analyzer = FCollisionAnalyzerModule::Get();
		return Analyzer ? &static_cast<FCollisionAnalyzer*>(Analyzer)->Queries : nullptr;
	}

	bool CA_IsRecording()
	{
		ICollisionAnalyzer* Analyzer = FCollisionAnalyzerModule::Get();
		return Analyzer && Analyzer->IsRecording();
	}

	const TCHAR* CA_TypeName(ECAQueryType::Type Type)
	{
		switch (Type)
		{
		case ECAQueryType::Raycast:     return TEXT("raycast");
		case ECAQueryType::GeomSweep:   return TEXT("geom_sweep");
		case ECAQueryType::GeomOverlap: return TEXT("geom_overlap");
		default:                        return TEXT("unknown");
		}
	}

	const TCHAR* CA_ShapeName(ECAQueryShape::Type Shape)
	{
		switch (Shape)
		{
		case ECAQueryShape::Sphere:  return TEXT("sphere");
		case ECAQueryShape::Box:     return TEXT("box");
		case ECAQueryShape::Capsule: return TEXT("capsule");
		case ECAQueryShape::Convex:  return TEXT("convex");
		default:                     return TEXT("unknown");
		}
	}

	const TCHAR* CA_ModeName(ECAQueryMode::Type Mode)
	{
		switch (Mode)
		{
		case ECAQueryMode::Test:   return TEXT("test");
		case ECAQueryMode::Single: return TEXT("single");
		case ECAQueryMode::Multi:  return TEXT("multi");
		default:                   return TEXT("unknown");
		}
	}

	/** Enum value name without the "Enum::" prefix, e.g. ECC_Visibility. */
	FString CA_ShortEnumName(const UEnum* Enum, int64 Value)
	{
		FString Name = Enum->GetNameStringByValue(Value);
		int32 Separator = INDEX_NONE;
		if (Name.FindLastChar(TEXT(':'), Separator))
		{
			Name = Name.Mid(Separator + 1);
		}
		return Name;
	}

	/** Accepts "ECC_Visibility" or "Visibility" (case-insensitive). */
	bool CA_ResolveChannel(const UEnum* Enum, const FString& Input, int64& OutValue)
	{
		const FString Wanted = Input.StartsWith(TEXT("ECC_"), ESearchCase::IgnoreCase) ? Input : FString(TEXT("ECC_")) + Input;
		for (int32 Index = 0; Index < Enum->NumEnums(); ++Index)
		{
			const int64 Value = Enum->GetValueByIndex(Index);
			if (CA_ShortEnumName(Enum, Value).Equals(Wanted, ESearchCase::IgnoreCase))
			{
				OutValue = Value;
				return true;
			}
		}
		return false;
	}

	double CA_Number(const TSharedRef<FJsonObject>& Params, const TCHAR* Name, double Default)
	{
		double Value = Default;
		Params->TryGetNumberField(Name, Value);
		return Value;
	}

	/** Parsed and validated query_collision_analyzer parameters. */
	struct FCAQueryRequest
	{
		FString Type;                       // "" = any
		const UEnum* ChannelEnum = nullptr;
		bool bHasChannel = false;
		int64 ChannelValue = 0;
		FString Actor;                      // "" = any
		TOptional<bool> HasHits;
		double MinCPUMs = 0.0;
		int32 FrameMin = 0;
		int32 FrameMax = MAX_int32;
		int32 Limit = 50;
		int32 Offset = 0;
		int32 MaxHits = 8;
		bool bSummary = false;
	};

	bool CA_ParseQueryRequest(const TSharedPtr<FJsonObject>& Params, FCAQueryRequest& Out, FString& OutError)
	{
		const TSharedRef<FJsonObject> P = Params.IsValid() ? Params.ToSharedRef() : MakeShared<FJsonObject>();

		Out.ChannelEnum = FMCPInspectionUtils::FindEnum(TEXT("ECollisionChannel"));
		if (!Out.ChannelEnum)
		{
			OutError = TEXT("The ECollisionChannel enum was not found");
			return false;
		}

		P->TryGetStringField(TEXT("type"), Out.Type);
		Out.Type = Out.Type.ToLower();
		if (!Out.Type.IsEmpty() && Out.Type != TEXT("raycast") && Out.Type != TEXT("geom_sweep") && Out.Type != TEXT("geom_overlap"))
		{
			OutError = FString::Printf(TEXT("Invalid type '%s'. Use raycast, geom_sweep or geom_overlap."), *Out.Type);
			return false;
		}

		FString ChannelName;
		if (P->TryGetStringField(TEXT("channel"), ChannelName) && !ChannelName.IsEmpty())
		{
			if (!CA_ResolveChannel(Out.ChannelEnum, ChannelName, Out.ChannelValue))
			{
				OutError = FString::Printf(TEXT("Unknown collision channel '%s'. Use a name such as ECC_Visibility or ECC_WorldStatic."), *ChannelName);
				return false;
			}
			Out.bHasChannel = true;
		}

		P->TryGetStringField(TEXT("actor"), Out.Actor);

		bool bHasHits = false;
		if (P->TryGetBoolField(TEXT("has_hits"), bHasHits))
		{
			Out.HasHits = bHasHits;
		}

		Out.MinCPUMs = CA_Number(P, TEXT("min_cpu_ms"), 0.0);
		if (Out.MinCPUMs < 0.0)
		{
			OutError = TEXT("min_cpu_ms must not be negative");
			return false;
		}

		const double FrameMin = CA_Number(P, TEXT("frame_min"), 0.0);
		const double FrameMax = CA_Number(P, TEXT("frame_max"), static_cast<double>(MAX_int32));
		if (FrameMin < 0.0 || FrameMax < FrameMin)
		{
			OutError = TEXT("frame_min and frame_max must be non-negative, with frame_min <= frame_max");
			return false;
		}
		Out.FrameMin = static_cast<int32>(FMath::Min(FrameMin, static_cast<double>(MAX_int32)));
		Out.FrameMax = static_cast<int32>(FMath::Min(FrameMax, static_cast<double>(MAX_int32)));

		const double Limit = CA_Number(P, TEXT("limit"), 50.0);
		if (Limit < 1.0 || Limit > 500.0)
		{
			OutError = TEXT("limit must be between 1 and 500");
			return false;
		}
		Out.Limit = static_cast<int32>(Limit);

		const double Offset = CA_Number(P, TEXT("offset"), 0.0);
		if (Offset < 0.0 || Offset > static_cast<double>(MAX_int32))
		{
			OutError = TEXT("offset must be a non-negative integer");
			return false;
		}
		Out.Offset = static_cast<int32>(Offset);

		const double MaxHits = CA_Number(P, TEXT("max_hits"), 8.0);
		if (MaxHits < 0.0 || MaxHits > 256.0)
		{
			OutError = TEXT("max_hits must be between 0 and 256");
			return false;
		}
		Out.MaxHits = static_cast<int32>(MaxHits);

		P->TryGetBoolField(TEXT("summary"), Out.bSummary);
		return true;
	}

	bool CA_HitsMatchActor(const TArray<FHitResult>& Hits, const FString& Needle)
	{
		for (const FHitResult& Hit : Hits)
		{
			AActor* Actor = Hit.GetActor();
			if (Actor && (Actor->GetActorLabel().Contains(Needle, ESearchCase::IgnoreCase) || Actor->GetName().Contains(Needle, ESearchCase::IgnoreCase)))
			{
				return true;
			}
		}
		return false;
	}

	bool CA_Matches(const FCAQueryRequest& Request, const FCAQuery& Query)
	{
		if (!Request.Type.IsEmpty() && Request.Type != CA_TypeName(Query.Type))
		{
			return false;
		}
		if (Request.bHasChannel && static_cast<int64>(Query.Channel) != Request.ChannelValue)
		{
			return false;
		}
		if (Query.CPUTime < Request.MinCPUMs)
		{
			return false;
		}
		if (Query.FrameNum < Request.FrameMin || Query.FrameNum > Request.FrameMax)
		{
			return false;
		}
		const bool bAnyHit = Query.Results.Num() > 0 || Query.TouchAllResults.Num() > 0;
		if (Request.HasHits.IsSet() && Request.HasHits.GetValue() != bAnyHit)
		{
			return false;
		}
		if (!Request.Actor.IsEmpty() && !CA_HitsMatchActor(Query.Results, Request.Actor) && !CA_HitsMatchActor(Query.TouchAllResults, Request.Actor))
		{
			return false;
		}
		return true;
	}

	TSharedPtr<FJsonObject> CA_HitToJson(const FHitResult& Hit)
	{
		TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
		if (AActor* Actor = Hit.GetActor())
		{
			Json->SetStringField(TEXT("actor"), Actor->GetActorLabel());
			Json->SetStringField(TEXT("actor_class"), Actor->GetClass()->GetName());
		}
		if (UPrimitiveComponent* Component = Hit.GetComponent())
		{
			Json->SetStringField(TEXT("component"), Component->GetName());
		}
		if (!Hit.BoneName.IsNone())
		{
			Json->SetStringField(TEXT("bone"), Hit.BoneName.ToString());
		}
		Json->SetBoolField(TEXT("blocking"), Hit.bBlockingHit);
		Json->SetBoolField(TEXT("start_penetrating"), Hit.bStartPenetrating);
		Json->SetNumberField(TEXT("time"), Hit.Time);
		Json->SetNumberField(TEXT("distance"), Hit.Distance);
		return Json;
	}

	void CA_SetVector(const TSharedPtr<FJsonObject>& Json, const TCHAR* Name, const FVector& Value)
	{
		TArray<TSharedPtr<FJsonValue>> Components;
		Components.Add(MakeShared<FJsonValueNumber>(Value.X));
		Components.Add(MakeShared<FJsonValueNumber>(Value.Y));
		Components.Add(MakeShared<FJsonValueNumber>(Value.Z));
		Json->SetArrayField(Name, Components);
	}

	TArray<TSharedPtr<FJsonValue>> CA_HitsToJson(const TArray<FHitResult>& Hits, int32 MaxHits)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (int32 Index = 0; Index < Hits.Num() && Index < MaxHits; ++Index)
		{
			Out.Add(MakeShared<FJsonValueObject>(CA_HitToJson(Hits[Index])));
		}
		return Out;
	}

	TSharedPtr<FJsonObject> CA_QueryToJson(const FCAQuery& Query, const UEnum* ChannelEnum, int32 MaxHits)
	{
		TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetNumberField(TEXT("id"), Query.ID);
		Json->SetNumberField(TEXT("frame"), Query.FrameNum);
		Json->SetStringField(TEXT("type"), CA_TypeName(Query.Type));
		Json->SetStringField(TEXT("shape"), CA_ShapeName(Query.Shape));
		Json->SetStringField(TEXT("mode"), CA_ModeName(Query.Mode));
		Json->SetStringField(TEXT("channel"), CA_ShortEnumName(ChannelEnum, Query.Channel));
		Json->SetStringField(TEXT("trace_tag"), Query.Params.TraceTag.ToString());
		Json->SetNumberField(TEXT("cpu_ms"), Query.CPUTime);
		CA_SetVector(Json, TEXT("start"), Query.Start);
		CA_SetVector(Json, TEXT("end"), Query.End);
		CA_SetVector(Json, TEXT("dims"), Query.Dims);
		Json->SetNumberField(TEXT("hit_count"), Query.Results.Num());
		Json->SetNumberField(TEXT("touch_all_count"), Query.TouchAllResults.Num());
		Json->SetArrayField(TEXT("hits"), CA_HitsToJson(Query.Results, MaxHits));
		Json->SetArrayField(TEXT("touch_all_hits"), CA_HitsToJson(Query.TouchAllResults, MaxHits));
		return Json;
	}

	TSharedPtr<FJsonObject> CA_Summarize(const TArray<const FCAQuery*>& Matched, const UEnum* ChannelEnum)
	{
		TMap<FString, int32> TypeCounts;
		TMap<FString, int32> ChannelCounts;
		double TotalCPU = 0.0;
		double MaxCPU = 0.0;
		int32 WithHits = 0;

		for (const FCAQuery* Query : Matched)
		{
			++TypeCounts.FindOrAdd(FString(CA_TypeName(Query->Type)));
			++ChannelCounts.FindOrAdd(CA_ShortEnumName(ChannelEnum, Query->Channel));
			TotalCPU += Query->CPUTime;
			MaxCPU = FMath::Max(MaxCPU, static_cast<double>(Query->CPUTime));
			if (Query->Results.Num() > 0 || Query->TouchAllResults.Num() > 0)
			{
				++WithHits;
			}
		}

		TSharedPtr<FJsonObject> ByType = MakeShared<FJsonObject>();
		for (const TPair<FString, int32>& Pair : TypeCounts)
		{
			ByType->SetNumberField(Pair.Key, Pair.Value);
		}
		TSharedPtr<FJsonObject> ByChannel = MakeShared<FJsonObject>();
		for (const TPair<FString, int32>& Pair : ChannelCounts)
		{
			ByChannel->SetNumberField(Pair.Key, Pair.Value);
		}

		TSharedPtr<FJsonObject> Summary = MakeShared<FJsonObject>();
		Summary->SetObjectField(TEXT("by_type"), ByType);
		Summary->SetObjectField(TEXT("by_channel"), ByChannel);
		Summary->SetNumberField(TEXT("queries_with_hits"), WithHits);
		Summary->SetNumberField(TEXT("total_cpu_ms"), TotalCPU);
		Summary->SetNumberField(TEXT("max_cpu_ms"), MaxCPU);
		if (Matched.Num() > 0)
		{
			Summary->SetNumberField(TEXT("first_frame"), Matched[0]->FrameNum);
			Summary->SetNumberField(TEXT("last_frame"), Matched.Last()->FrameNum);
		}
		return Summary;
	}
}

// ---------------------------------------------------------------------------
// get_collision_analyzer_status
// ---------------------------------------------------------------------------

bool FGetCollisionAnalyzerStatusAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	return true;
}

TSharedPtr<FJsonObject> FGetCollisionAnalyzerStatusAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	const TArray<FCAQuery>* Queries = CA_GetQueries();
	if (!Queries)
	{
		return CreateErrorResponse(TEXT("The Collision Analyzer module is not running"), TEXT("not_found"));
	}

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetBoolField(TEXT("is_recording"), CA_IsRecording());
	Result->SetNumberField(TEXT("recorded_queries"), Queries->Num());
	return CreateSuccessResponse(Result);
}

// ---------------------------------------------------------------------------
// query_collision_analyzer
// ---------------------------------------------------------------------------

bool FQueryCollisionAnalyzerAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FCAQueryRequest Request;
	return CA_ParseQueryRequest(Params, Request, OutError);
}

TSharedPtr<FJsonObject> FQueryCollisionAnalyzerAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FCAQueryRequest Request;
	FString Error;
	if (!CA_ParseQueryRequest(Params, Request, Error))
	{
		return CreateErrorResponse(Error, TEXT("validation_failed"));
	}

	const TArray<FCAQuery>* Queries = CA_GetQueries();
	if (!Queries)
	{
		return CreateErrorResponse(TEXT("The Collision Analyzer module is not running"), TEXT("not_found"));
	}

	TArray<const FCAQuery*> Matched;
	for (const FCAQuery& Query : *Queries)
	{
		if (CA_Matches(Request, Query))
		{
			Matched.Add(&Query);
		}
	}

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetBoolField(TEXT("is_recording"), CA_IsRecording());
	Result->SetNumberField(TEXT("total_recorded"), Queries->Num());
	Result->SetNumberField(TEXT("matched"), Matched.Num());
	Result->SetNumberField(TEXT("offset"), Request.Offset);

	if (Request.bSummary)
	{
		Result->SetNumberField(TEXT("returned"), 0);
		Result->SetObjectField(TEXT("summary"), CA_Summarize(Matched, Request.ChannelEnum));
	}
	else
	{
		const int32 Start = FMath::Min(Request.Offset, Matched.Num());
		const int32 End = Start + FMath::Min(Matched.Num() - Start, Request.Limit);

		TArray<TSharedPtr<FJsonValue>> Page;
		for (int32 Index = Start; Index < End; ++Index)
		{
			Page.Add(MakeShared<FJsonValueObject>(CA_QueryToJson(*Matched[Index], Request.ChannelEnum, Request.MaxHits)));
		}
		Result->SetNumberField(TEXT("returned"), Page.Num());
		Result->SetArrayField(TEXT("queries"), Page);
	}
	return CreateSuccessResponse(Result);
}

// ---------------------------------------------------------------------------
// open_collision_analyzer
// ---------------------------------------------------------------------------

bool FOpenCollisionAnalyzerAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	return true;
}

TSharedPtr<FJsonObject> FOpenCollisionAnalyzerAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	if (!FCollisionAnalyzerModule::Get())
	{
		return CreateErrorResponse(TEXT("The Collision Analyzer module is not running"), TEXT("not_found"));
	}

	const TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->TryInvokeTab(FTabId(CA_TabId));
	if (!Tab.IsValid())
	{
		return CreateErrorResponse(TEXT("Could not open the Collision Analyzer tab"), TEXT("execution_failed"));
	}

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetBoolField(TEXT("opened"), true);
	return CreateSuccessResponse(Result);
}

#endif // MCP_WITH_COLLISION_ANALYZER
