// Copyright (c) 2025 zolnoor. All rights reserved.

#include "Actions/UMGLocalizationActions.h"
#include "Actions/UMGActions.h"
#include "MCPCommonUtils.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Internationalization/Text.h"

bool FLocalizeWidgetTextAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	if (!Params->HasField(TEXT("widget_name")))
	{
		OutError = TEXT("Missing 'widget_name' parameter");
		return false;
	}
	return true;
}

TSharedPtr<FJsonObject> FLocalizeWidgetTextAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString BlueprintName = Params->GetStringField(TEXT("widget_name"));
	bool bOverwrite = GetOptionalBool(Params, TEXT("overwrite"), false);

	UWidgetBlueprint* WidgetBlueprint = FindWidgetBlueprintByName(BlueprintName);
	if (!WidgetBlueprint)
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("Widget Blueprint '%s' not found in /Game/UI, /Game/Widgets, or /Game"), *BlueprintName));
	}

	// Default namespace is the Widget Blueprint asset name, so keys stay stable across renames of the display label.
	FString Namespace = Params->HasField(TEXT("namespace")) ? Params->GetStringField(TEXT("namespace")) : WidgetBlueprint->GetName();

	TArray<UWidget*> Widgets;
	WidgetBlueprint->WidgetTree->GetAllWidgets(Widgets);

	TArray<TSharedPtr<FJsonValue>> LocalizedArray;
	TArray<TSharedPtr<FJsonValue>> SkippedArray;

	for (UWidget* Widget : Widgets)
	{
		UTextBlock* TextBlock = Cast<UTextBlock>(Widget);
		if (!TextBlock)
		{
			continue;
		}

		FString TextBlockName = TextBlock->GetName();
		FText Current = TextBlock->GetText();

		auto AddSkipped = [&SkippedArray, &TextBlockName](const TCHAR* Reason)
		{
			TSharedPtr<FJsonObject> Entry = MakeShared<FJsonObject>();
			Entry->SetStringField(TEXT("text_block"), TextBlockName);
			Entry->SetStringField(TEXT("reason"), Reason);
			SkippedArray.Add(MakeShared<FJsonValueObject>(Entry));
		};

		if (Current.IsEmpty())
		{
			AddSkipped(TEXT("empty text"));
			continue;
		}
		if (!bOverwrite && FTextInspector::GetKey(Current).IsSet())
		{
			AddSkipped(TEXT("already has a localization key (pass overwrite=true to re-key)"));
			continue;
		}

		FText Keyed = FText::ChangeKey(FTextKey(Namespace), FTextKey(TextBlockName), Current);
		TextBlock->SetText(Keyed);

		TSharedPtr<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetStringField(TEXT("text_block"), TextBlockName);
		Entry->SetStringField(TEXT("namespace"), Namespace);
		Entry->SetStringField(TEXT("key"), TextBlockName);
		Entry->SetStringField(TEXT("text"), Current.ToString());
		LocalizedArray.Add(MakeShared<FJsonValueObject>(Entry));
	}

	if (LocalizedArray.Num() > 0)
	{
		CompileAndSaveWidgetBlueprint(WidgetBlueprint);
	}

	TSharedPtr<FJsonObject> ResultObj = MakeShared<FJsonObject>();
	ResultObj->SetBoolField(TEXT("success"), true);
	ResultObj->SetStringField(TEXT("widget_name"), WidgetBlueprint->GetName());
	ResultObj->SetStringField(TEXT("namespace"), Namespace);
	ResultObj->SetNumberField(TEXT("localized_count"), LocalizedArray.Num());
	ResultObj->SetArrayField(TEXT("localized"), LocalizedArray);
	ResultObj->SetArrayField(TEXT("skipped"), SkippedArray);
	return ResultObj;
}
