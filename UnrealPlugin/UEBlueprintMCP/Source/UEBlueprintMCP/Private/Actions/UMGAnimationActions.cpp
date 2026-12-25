// Copyright (c) 2025 zolnoor. All rights reserved.

#include "Actions/UMGAnimationActions.h"
#include "Actions/UMGActions.h"
#include "MCPCommonUtils.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetTree.h"
#include "Animation/WidgetAnimation.h"
#include "Animation/WidgetAnimationBinding.h"
#include "MovieScene.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "Channels/MovieSceneFloatChannel.h"
#include "Sections/MovieSceneFloatSection.h"
#include "Tracks/MovieSceneFloatTrack.h"

namespace
{
	const FFrameRate Anim_TickResolution(24000, 1);
	const FFrameRate Anim_DisplayRate(30, 1);

	struct Anim_KeyRequest
	{
		FFrameNumber Frame;
		float Value;
	};

	struct Anim_TrackRequest
	{
		FName TargetName;
		FName PropertyName;
		TArray<Anim_KeyRequest> Keys;
	};
}

bool FCreateWidgetAnimationAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	if (!Params->HasField(TEXT("widget_name")))
	{
		OutError = TEXT("Missing 'widget_name' parameter");
		return false;
	}
	if (!Params->HasField(TEXT("animation_name")))
	{
		OutError = TEXT("Missing 'animation_name' parameter");
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Tracks = GetOptionalArray(Params, TEXT("tracks"));
	if (!Tracks || Tracks->Num() == 0)
	{
		OutError = TEXT("'tracks' must be a non-empty array");
		return false;
	}
	return true;
}

TSharedPtr<FJsonObject> FCreateWidgetAnimationAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	const FString BlueprintName = Params->GetStringField(TEXT("widget_name"));
	const FString AnimName = Params->GetStringField(TEXT("animation_name"));
	const double Length = GetOptionalNumber(Params, TEXT("length"), 1.0);

	if (AnimName.IsEmpty())
	{
		return FMCPCommonUtils::CreateErrorResponse(TEXT("'animation_name' must not be empty"));
	}
	if (Length <= 0.0)
	{
		return FMCPCommonUtils::CreateErrorResponse(TEXT("'length' must be greater than 0 seconds"));
	}

	UWidgetBlueprint* WidgetBlueprint = FindWidgetBlueprintByName(BlueprintName);
	if (!WidgetBlueprint)
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("Widget Blueprint '%s' not found in /Game/UI, /Game/Widgets, or /Game"), *BlueprintName));
	}

	for (const UWidgetAnimation* Existing : WidgetBlueprint->Animations)
	{
		if (Existing && Existing->GetDisplayLabel() == AnimName)
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
				TEXT("Animation '%s' already exists in '%s'"), *AnimName, *BlueprintName));
		}
	}

	UWidgetTree* Tree = WidgetBlueprint->WidgetTree;
	const FFrameNumber EndFrame = Anim_TickResolution.AsFrameNumber(Length);
	const TArray<TSharedPtr<FJsonValue>>* TrackValues = GetOptionalArray(Params, TEXT("tracks"));

	// Validate every track and key before creating anything, so a bad entry leaves no partial animation behind.
	TArray<Anim_TrackRequest> Requests;
	TSet<FString> SeenTracks;
	for (int32 i = 0; i < TrackValues->Num(); ++i)
	{
		const TSharedPtr<FJsonObject>* TrackObj = nullptr;
		if (!(*TrackValues)[i].IsValid() || !(*TrackValues)[i]->TryGetObject(TrackObj) || !TrackObj)
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(TEXT("tracks[%d] must be an object"), i));
		}

		const FString TargetName = (*TrackObj)->GetStringField(TEXT("target_widget"));
		const FString PropName = (*TrackObj)->GetStringField(TEXT("property"));

		UWidget* Target = Tree->FindWidget(FName(*TargetName));
		if (!Target)
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
				TEXT("tracks[%d]: widget '%s' not found in '%s'"), i, *TargetName, *BlueprintName));
		}
		if (!CastField<FFloatProperty>(Target->GetClass()->FindPropertyByName(FName(*PropName))))
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
				TEXT("tracks[%d]: '%s' is not a float property of %s"), i, *PropName, *Target->GetClass()->GetName()));
		}
		const FString TrackKey = TargetName + TEXT(".") + PropName;
		if (SeenTracks.Contains(TrackKey))
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
				TEXT("tracks[%d]: duplicate track for '%s.%s'"), i, *TargetName, *PropName));
		}
		SeenTracks.Add(TrackKey);

		const TArray<TSharedPtr<FJsonValue>>* KeyValues = nullptr;
		if (!(*TrackObj)->TryGetArrayField(TEXT("keys"), KeyValues) || KeyValues->Num() == 0)
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(TEXT("tracks[%d]: 'keys' must be a non-empty array"), i));
		}

		Anim_TrackRequest Request;
		Request.TargetName = FName(*TargetName);
		Request.PropertyName = FName(*PropName);
		for (const TSharedPtr<FJsonValue>& KeyValue : *KeyValues)
		{
			const TSharedPtr<FJsonObject>* KeyObj = nullptr;
			if (!KeyValue.IsValid() || !KeyValue->TryGetObject(KeyObj) || !KeyObj
				|| !(*KeyObj)->HasTypedField<EJson::Number>(TEXT("time"))
				|| !(*KeyObj)->HasTypedField<EJson::Number>(TEXT("value")))
			{
				return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
					TEXT("tracks[%d]: each key needs numeric 'time' and 'value'"), i));
			}

			const double Time = (*KeyObj)->GetNumberField(TEXT("time"));
			if (Time < 0.0 || Time > Length)
			{
				return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
					TEXT("tracks[%d]: key time %.3f is outside 0..%.3f"), i, Time, Length));
			}

			Anim_KeyRequest Key;
			Key.Frame = Anim_TickResolution.AsFrameNumber(Time);
			Key.Value = static_cast<float>((*KeyObj)->GetNumberField(TEXT("value")));
			Request.Keys.Add(Key);
		}
		Requests.Add(MoveTemp(Request));
	}

	UWidgetAnimation* Anim = NewObject<UWidgetAnimation>(
		WidgetBlueprint, MakeUniqueObjectName(WidgetBlueprint, UWidgetAnimation::StaticClass(), FName(*AnimName)), RF_Transactional);
	Anim->SetDisplayLabel(AnimName);
	Anim->MovieScene = NewObject<UMovieScene>(Anim, NAME_None, RF_Transactional);

	UMovieScene* Scene = Anim->MovieScene;
	Scene->SetTickResolutionDirectly(Anim_TickResolution);
	Scene->SetDisplayRate(Anim_DisplayRate);
	Scene->SetPlaybackRange(FFrameNumber(0), EndFrame.Value);

	TMap<FName, FGuid> Possessables;
	for (const Anim_TrackRequest& Request : Requests)
	{
		UWidget* Target = Tree->FindWidget(Request.TargetName);

		FGuid ObjectGuid;
		if (const FGuid* Existing = Possessables.Find(Request.TargetName))
		{
			ObjectGuid = *Existing;
		}
		else
		{
			ObjectGuid = Scene->AddPossessable(Request.TargetName.ToString(), Target->GetClass());
			Possessables.Add(Request.TargetName, ObjectGuid);

			FWidgetAnimationBinding Binding;
			Binding.WidgetName = Request.TargetName;
			Binding.AnimationGuid = ObjectGuid;
			Binding.bIsRootWidget = (Target == Tree->RootWidget);
			Anim->AnimationBindings.Add(Binding);
		}

		UMovieSceneFloatTrack* Track = Scene->AddTrack<UMovieSceneFloatTrack>(ObjectGuid);
		if (!Track)
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
				TEXT("Failed to create float track for '%s.%s'"), *Request.TargetName.ToString(), *Request.PropertyName.ToString()));
		}
		Track->SetPropertyNameAndPath(Request.PropertyName, Request.PropertyName.ToString());

		UMovieSceneSection* Section = Track->CreateNewSection();
		Section->SetRange(TRange<FFrameNumber>::Inclusive(FFrameNumber(0), EndFrame));
		Track->AddSection(*Section);

		UMovieSceneFloatSection* FloatSection = Cast<UMovieSceneFloatSection>(Section);
		TArrayView<FMovieSceneFloatChannel*> Channels = FloatSection ? FloatSection->GetChannelProxy().GetChannels<FMovieSceneFloatChannel>() : TArrayView<FMovieSceneFloatChannel*>();
		if (Channels.Num() == 0)
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
				TEXT("Float section for '%s.%s' has no channel"), *Request.TargetName.ToString(), *Request.PropertyName.ToString()));
		}
		for (const Anim_KeyRequest& Key : Request.Keys)
		{
			Channels[0]->AddLinearKey(Key.Frame, Key.Value);
		}
	}

	WidgetBlueprint->Modify();
	WidgetBlueprint->Animations.Add(Anim);
	CompileAndSaveWidgetBlueprint(WidgetBlueprint);

	TSharedPtr<FJsonObject> ResultObj = MakeShared<FJsonObject>();
	ResultObj->SetBoolField(TEXT("success"), true);
	ResultObj->SetStringField(TEXT("animation_name"), AnimName);
	ResultObj->SetNumberField(TEXT("length"), Length);
	ResultObj->SetNumberField(TEXT("track_count"), Requests.Num());
	return ResultObj;
}
