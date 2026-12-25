// Copyright (c) 2025 zolnoor. All rights reserved.

#include "Actions/UMGLayoutActions.h"
#include "Actions/UMGActions.h"
#include "MCPCommonUtils.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelWidget.h"
#include "Components/CanvasPanelSlot.h"

namespace
{
	/** True when Candidate is Widget itself or one of its ancestors. */
	bool IsSelfOrAncestor(UWidget* Candidate, UWidget* Widget)
	{
		for (UWidget* Current = Widget; Current; Current = Current->GetParent())
		{
			if (Current == Candidate)
			{
				return true;
			}
		}
		return false;
	}

	void CollectPanels(UWidget* Widget, TArray<UPanelWidget*>& Out)
	{
		UPanelWidget* Panel = Cast<UPanelWidget>(Widget);
		if (!Panel)
		{
			return;
		}
		Out.Add(Panel);
		for (int32 i = 0; i < Panel->GetChildrenCount(); ++i)
		{
			CollectPanels(Panel->GetChildAt(i), Out);
		}
	}

	/** Move Widget into NewPanel at Index (index is relative to NewPanel after Widget is detached from its old parent). */
	bool MoveWidgetToPanel(UWidget* Widget, UPanelWidget* NewPanel, int32 Index, const TOptional<FAnchorData>& Layout, int32 ZOrder)
	{
		UPanelWidget* OldPanel = Widget->GetParent();
		const int32 OldIndex = OldPanel->GetChildIndex(Widget);

		OldPanel->Modify();
		NewPanel->Modify();
		OldPanel->RemoveChild(Widget);

		UPanelSlot* NewSlot = NewPanel->InsertChildAt(Index, Widget);
		if (!NewSlot)
		{
			// Put the widget back where it was so the tree is not left with an orphaned widget
			OldPanel->InsertChildAt(OldIndex, Widget);
			return false;
		}

		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(NewSlot))
		{
			if (Layout.IsSet())
			{
				CanvasSlot->SetLayout(Layout.GetValue());
				CanvasSlot->SetZOrder(ZOrder);
			}
		}
		return true;
	}

	bool TryGetCapturedCanvasLayout(UWidget* Widget, TOptional<FAnchorData>& OutLayout, int32& OutZOrder)
	{
		UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot);
		if (!CanvasSlot)
		{
			return false;
		}
		OutLayout = CanvasSlot->GetLayout();
		OutZOrder = CanvasSlot->GetZOrder();
		return true;
	}
}

// =============================================================================
// FCheckWidgetOverlapAction
// =============================================================================

bool FCheckWidgetOverlapAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	if (!Params->HasField(TEXT("widget_name")))
	{
		OutError = TEXT("Missing 'widget_name' parameter");
		return false;
	}
	return true;
}

TSharedPtr<FJsonObject> FCheckWidgetOverlapAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString BlueprintName = Params->GetStringField(TEXT("widget_name"));
	FString ScopeName = Params->HasField(TEXT("parent_widget")) ? Params->GetStringField(TEXT("parent_widget")) : FString();

	UWidgetBlueprint* WidgetBlueprint = FindWidgetBlueprintByName(BlueprintName);
	if (!WidgetBlueprint)
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("Widget Blueprint '%s' not found in /Game/UI, /Game/Widgets, or /Game"), *BlueprintName));
	}

	UWidget* Scope = ScopeName.IsEmpty() ? WidgetBlueprint->WidgetTree->RootWidget : WidgetBlueprint->WidgetTree->FindWidget(FName(*ScopeName));
	if (!Scope)
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("Parent widget '%s' not found in '%s'"), ScopeName.IsEmpty() ? TEXT("(root)") : *ScopeName, *BlueprintName));
	}

	TArray<UPanelWidget*> Panels;
	CollectPanels(Scope, Panels);

	TArray<TSharedPtr<FJsonValue>> Overlaps;
	int32 SkippedPairs = 0;

	for (UPanelWidget* Panel : Panels)
	{
		struct FChildRect
		{
			UWidget* Widget;
			FAnchors Anchors;
			FVector2D Min;
			FVector2D Max;
		};
		TArray<FChildRect> Rects;

		for (int32 i = 0; i < Panel->GetChildrenCount(); ++i)
		{
			UWidget* Child = Panel->GetChildAt(i);
			UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Child->Slot);
			if (!CanvasSlot)
			{
				continue;
			}
			// Alignment shifts the pivot: the top-left corner is Position - Alignment * Size
			const FVector2D Size = CanvasSlot->GetSize();
			const FVector2D Min = CanvasSlot->GetPosition() - CanvasSlot->GetLayout().Alignment * Size;
			Rects.Add({ Child, CanvasSlot->GetAnchors(), Min, Min + Size });
		}

		for (int32 a = 0; a < Rects.Num(); ++a)
		{
			for (int32 b = a + 1; b < Rects.Num(); ++b)
			{
				const FChildRect& First = Rects[a];
				const FChildRect& Second = Rects[b];

				// Positions are only comparable when both widgets are anchored the same way
				if (First.Anchors.Minimum != Second.Anchors.Minimum || First.Anchors.Maximum != Second.Anchors.Maximum)
				{
					++SkippedPairs;
					continue;
				}

				const float OverlapW = FMath::Min(First.Max.X, Second.Max.X) - FMath::Max(First.Min.X, Second.Min.X);
				const float OverlapH = FMath::Min(First.Max.Y, Second.Max.Y) - FMath::Max(First.Min.Y, Second.Min.Y);
				if (OverlapW <= 0.f || OverlapH <= 0.f)
				{
					continue;
				}

				TSharedPtr<FJsonObject> Entry = MakeShared<FJsonObject>();
				Entry->SetStringField(TEXT("parent"), Panel->GetName());
				Entry->SetStringField(TEXT("first"), First.Widget->GetName());
				Entry->SetStringField(TEXT("second"), Second.Widget->GetName());
				TArray<TSharedPtr<FJsonValue>> OverlapSize;
				OverlapSize.Add(MakeShared<FJsonValueNumber>(OverlapW));
				OverlapSize.Add(MakeShared<FJsonValueNumber>(OverlapH));
				Entry->SetArrayField(TEXT("overlap_size"), OverlapSize);
				Overlaps.Add(MakeShared<FJsonValueObject>(Entry));
			}
		}
	}

	TSharedPtr<FJsonObject> ResultObj = MakeShared<FJsonObject>();
	ResultObj->SetBoolField(TEXT("success"), true);
	ResultObj->SetNumberField(TEXT("panels_checked"), Panels.Num());
	ResultObj->SetNumberField(TEXT("overlap_count"), Overlaps.Num());
	ResultObj->SetNumberField(TEXT("pairs_skipped_mixed_anchors"), SkippedPairs);
	ResultObj->SetArrayField(TEXT("overlaps"), Overlaps);
	return ResultObj;
}

// =============================================================================
// FReparentWidgetAction
// =============================================================================

bool FReparentWidgetAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	if (!Params->HasField(TEXT("widget_name")))
	{
		OutError = TEXT("Missing 'widget_name' parameter");
		return false;
	}
	if (!Params->HasField(TEXT("target_widget")))
	{
		OutError = TEXT("Missing 'target_widget' parameter");
		return false;
	}
	if (!Params->HasField(TEXT("new_parent")))
	{
		OutError = TEXT("Missing 'new_parent' parameter");
		return false;
	}
	return true;
}

TSharedPtr<FJsonObject> FReparentWidgetAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString BlueprintName = Params->GetStringField(TEXT("widget_name"));
	FString TargetName = Params->GetStringField(TEXT("target_widget"));
	FString ParentName = Params->GetStringField(TEXT("new_parent"));

	UWidgetBlueprint* WidgetBlueprint = FindWidgetBlueprintByName(BlueprintName);
	if (!WidgetBlueprint)
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("Widget Blueprint '%s' not found in /Game/UI, /Game/Widgets, or /Game"), *BlueprintName));
	}

	UWidgetTree* Tree = WidgetBlueprint->WidgetTree;
	UWidget* Target = Tree->FindWidget(FName(*TargetName));
	if (!Target)
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("Widget '%s' not found in '%s'"), *TargetName, *BlueprintName));
	}
	if (Target == Tree->RootWidget)
	{
		return FMCPCommonUtils::CreateErrorResponse(TEXT("The root widget cannot be reparented"));
	}

	UPanelWidget* OldPanel = Target->GetParent();
	UWidget* ParentWidget = ParentName.IsEmpty() ? Tree->RootWidget : Tree->FindWidget(FName(*ParentName));
	if (!ParentWidget)
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("Parent widget '%s' not found in the widget tree"), *ParentName));
	}
	if (ParentWidget == OldPanel)
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("'%s' is already a child of '%s'; use reorder_widget_children to change its position"), *TargetName, *ParentWidget->GetName()));
	}
	if (IsSelfOrAncestor(Target, ParentWidget))
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("Cannot move '%s' into itself or one of its descendants"), *TargetName));
	}

	FString Error;
	UPanelWidget* NewPanel = ResolveParentPanel(WidgetBlueprint, ParentName, Error);
	if (!NewPanel)
	{
		return FMCPCommonUtils::CreateErrorResponse(Error);
	}

	const int32 Count = NewPanel->GetChildrenCount();
	int32 Index = Count;
	if (Params->HasField(TEXT("index")))
	{
		Index = static_cast<int32>(Params->GetNumberField(TEXT("index")));
		if (Index < 0 || Index > Count)
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
				TEXT("index %d is out of range for '%s' (0..%d)"), Index, *NewPanel->GetName(), Count));
		}
	}

	TOptional<FAnchorData> Layout;
	int32 ZOrder = 0;
	TryGetCapturedCanvasLayout(Target, Layout, ZOrder);

	if (!MoveWidgetToPanel(Target, NewPanel, Index, Layout, ZOrder))
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("'%s' could not be added to '%s'"), *TargetName, *NewPanel->GetName()));
	}

	if (UPanelSlot* NewSlot = Target->Slot)
	{
		ApplyCanvasSlotLayout(NewSlot, Params);
	}

	CompileAndSaveWidgetBlueprint(WidgetBlueprint);

	TSharedPtr<FJsonObject> ResultObj = MakeShared<FJsonObject>();
	ResultObj->SetBoolField(TEXT("success"), true);
	ResultObj->SetStringField(TEXT("widget"), TargetName);
	ResultObj->SetStringField(TEXT("old_parent"), OldPanel->GetName());
	ResultObj->SetStringField(TEXT("new_parent"), NewPanel->GetName());
	ResultObj->SetNumberField(TEXT("index"), Index);
	return ResultObj;
}

// =============================================================================
// FReorderWidgetChildrenAction
// =============================================================================

bool FReorderWidgetChildrenAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	if (!Params->HasField(TEXT("widget_name")))
	{
		OutError = TEXT("Missing 'widget_name' parameter");
		return false;
	}
	if (!Params->HasField(TEXT("target_widget")))
	{
		OutError = TEXT("Missing 'target_widget' parameter");
		return false;
	}
	const int32 Modes = (Params->HasField(TEXT("index")) ? 1 : 0)
		+ (Params->HasField(TEXT("before_widget")) ? 1 : 0)
		+ (Params->HasField(TEXT("after_widget")) ? 1 : 0);
	if (Modes != 1)
	{
		OutError = TEXT("Provide exactly one of 'index', 'before_widget' or 'after_widget'");
		return false;
	}
	return true;
}

TSharedPtr<FJsonObject> FReorderWidgetChildrenAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString BlueprintName = Params->GetStringField(TEXT("widget_name"));
	FString TargetName = Params->GetStringField(TEXT("target_widget"));

	UWidgetBlueprint* WidgetBlueprint = FindWidgetBlueprintByName(BlueprintName);
	if (!WidgetBlueprint)
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("Widget Blueprint '%s' not found in /Game/UI, /Game/Widgets, or /Game"), *BlueprintName));
	}

	UWidgetTree* Tree = WidgetBlueprint->WidgetTree;
	UWidget* Target = Tree->FindWidget(FName(*TargetName));
	if (!Target)
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("Widget '%s' not found in '%s'"), *TargetName, *BlueprintName));
	}
	UPanelWidget* Panel = Target->GetParent();
	if (!Panel)
	{
		return FMCPCommonUtils::CreateErrorResponse(TEXT("The root widget has no siblings to reorder against"));
	}

	const int32 OldIndex = Panel->GetChildIndex(Target);
	// Index after Target is detached, i.e. within the siblings that remain
	int32 NewIndex = OldIndex;

	if (Params->HasField(TEXT("index")))
	{
		NewIndex = static_cast<int32>(Params->GetNumberField(TEXT("index")));
		if (NewIndex < 0 || NewIndex > Panel->GetChildrenCount() - 1)
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
				TEXT("index %d is out of range for '%s' (0..%d)"), NewIndex, *Panel->GetName(), Panel->GetChildrenCount() - 1));
		}
	}
	else
	{
		const bool bBefore = Params->HasField(TEXT("before_widget"));
		FString SiblingName = bBefore ? Params->GetStringField(TEXT("before_widget")) : Params->GetStringField(TEXT("after_widget"));
		UWidget* Sibling = Tree->FindWidget(FName(*SiblingName));
		if (!Sibling || Sibling->GetParent() != Panel)
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
				TEXT("'%s' is not a sibling of '%s'"), *SiblingName, *TargetName));
		}
		if (Sibling == Target)
		{
			return FMCPCommonUtils::CreateErrorResponse(TEXT("A widget cannot be positioned relative to itself"));
		}
		const int32 SiblingIndex = Panel->GetChildIndex(Sibling);
		const int32 SiblingAfterDetach = SiblingIndex > OldIndex ? SiblingIndex - 1 : SiblingIndex;
		NewIndex = bBefore ? SiblingAfterDetach : SiblingAfterDetach + 1;
	}

	if (NewIndex == OldIndex)
	{
		TSharedPtr<FJsonObject> UnchangedObj = MakeShared<FJsonObject>();
		UnchangedObj->SetBoolField(TEXT("success"), true);
		UnchangedObj->SetBoolField(TEXT("changed"), false);
		UnchangedObj->SetNumberField(TEXT("index"), OldIndex);
		return UnchangedObj;
	}

	TOptional<FAnchorData> Layout;
	int32 ZOrder = 0;
	TryGetCapturedCanvasLayout(Target, Layout, ZOrder);

	if (!MoveWidgetToPanel(Target, Panel, NewIndex, Layout, ZOrder))
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("'%s' could not be reordered in '%s'"), *TargetName, *Panel->GetName()));
	}

	CompileAndSaveWidgetBlueprint(WidgetBlueprint);

	TSharedPtr<FJsonObject> ResultObj = MakeShared<FJsonObject>();
	ResultObj->SetBoolField(TEXT("success"), true);
	ResultObj->SetBoolField(TEXT("changed"), true);
	ResultObj->SetStringField(TEXT("widget"), TargetName);
	ResultObj->SetStringField(TEXT("parent"), Panel->GetName());
	ResultObj->SetNumberField(TEXT("old_index"), OldIndex);
	ResultObj->SetNumberField(TEXT("index"), NewIndex);
	return ResultObj;
}

// =============================================================================
// FApplyWidgetLayoutAction
// =============================================================================

bool FApplyWidgetLayoutAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	if (!Params->HasField(TEXT("widget_name")))
	{
		OutError = TEXT("Missing 'widget_name' parameter");
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Entries;
	if (!Params->TryGetArrayField(TEXT("entries"), Entries) || Entries->Num() == 0)
	{
		OutError = TEXT("Missing or empty 'entries' array");
		return false;
	}
	return true;
}

TSharedPtr<FJsonObject> FApplyWidgetLayoutAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString BlueprintName = Params->GetStringField(TEXT("widget_name"));

	UWidgetBlueprint* WidgetBlueprint = FindWidgetBlueprintByName(BlueprintName);
	if (!WidgetBlueprint)
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("Widget Blueprint '%s' not found in /Game/UI, /Game/Widgets, or /Game"), *BlueprintName));
	}

	const TArray<TSharedPtr<FJsonValue>>* Entries;
	Params->TryGetArrayField(TEXT("entries"), Entries);

	// Validate every entry before touching the tree, so a bad entry changes nothing
	TArray<TPair<UPanelSlot*, TSharedPtr<FJsonObject>>> Pending;
	for (const TSharedPtr<FJsonValue>& Value : *Entries)
	{
		const TSharedPtr<FJsonObject>* EntryObj;
		if (!Value.IsValid() || !Value->TryGetObject(EntryObj))
		{
			return FMCPCommonUtils::CreateErrorResponse(TEXT("Each entry must be an object with 'target_widget'"));
		}
		if (!(*EntryObj)->HasField(TEXT("target_widget")))
		{
			return FMCPCommonUtils::CreateErrorResponse(TEXT("Each entry needs a 'target_widget' field"));
		}
		if (!(*EntryObj)->HasField(TEXT("position")) && !(*EntryObj)->HasField(TEXT("size")))
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
				TEXT("Entry for '%s' has neither 'position' nor 'size'"), *(*EntryObj)->GetStringField(TEXT("target_widget"))));
		}

		FString TargetName = (*EntryObj)->GetStringField(TEXT("target_widget"));
		UWidget* Target = WidgetBlueprint->WidgetTree->FindWidget(FName(*TargetName));
		if (!Target)
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
				TEXT("Widget '%s' not found in '%s'"), *TargetName, *BlueprintName));
		}
		UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Target->Slot);
		if (!CanvasSlot)
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
				TEXT("Widget '%s' is not inside a Canvas Panel; apply_widget_layout only sets canvas positions"), *TargetName));
		}
		Pending.Add(TPair<UPanelSlot*, TSharedPtr<FJsonObject>>(CanvasSlot, *EntryObj));
	}

	TArray<TSharedPtr<FJsonValue>> Updated;
	for (const TPair<UPanelSlot*, TSharedPtr<FJsonObject>>& Item : Pending)
	{
		Item.Key->Modify();
		ApplyCanvasSlotLayout(Item.Key, Item.Value);
		Updated.Add(MakeShared<FJsonValueString>(Item.Value->GetStringField(TEXT("target_widget"))));
	}

	CompileAndSaveWidgetBlueprint(WidgetBlueprint);

	TSharedPtr<FJsonObject> ResultObj = MakeShared<FJsonObject>();
	ResultObj->SetBoolField(TEXT("success"), true);
	ResultObj->SetArrayField(TEXT("updated"), Updated);
	return ResultObj;
}
