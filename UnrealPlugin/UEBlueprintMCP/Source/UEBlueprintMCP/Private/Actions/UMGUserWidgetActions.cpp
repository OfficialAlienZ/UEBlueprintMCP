// Copyright (c) 2025 zolnoor. All rights reserved.

#include "Actions/UMGUserWidgetActions.h"
#include "Actions/UMGActions.h"
#include "MCPCommonUtils.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "WidgetBlueprint.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelWidget.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "EdGraphSchema_K2_Actions.h"
#include "K2Node_ConstructObjectFromClass.h"
#include "K2Node_VariableSet.h"
#include "Kismet2/BlueprintEditorUtils.h"

namespace
{
	// Guards the widget-nesting walk against pathological or cyclic data
	constexpr int32 UW_MaxNestingDepth = 16;

	/** True if Haystack is Needle or (transitively) embeds Needle as a user widget child */
	bool UW_ContainsWidgetBlueprint(UWidgetBlueprint* Haystack, const UWidgetBlueprint* Needle, TSet<UWidgetBlueprint*>& Visited, int32 Depth)
	{
		if (Haystack == Needle)
		{
			return true;
		}
		if (!Haystack || !Haystack->WidgetTree || Depth >= UW_MaxNestingDepth || Visited.Contains(Haystack))
		{
			return false;
		}
		Visited.Add(Haystack);

		TArray<UWidget*> Widgets;
		Haystack->WidgetTree->GetAllWidgets(Widgets);
		for (UWidget* Widget : Widgets)
		{
			if (!Widget)
			{
				continue;
			}
			UWidgetBlueprint* Nested = Cast<UWidgetBlueprint>(UBlueprint::GetBlueprintFromClass(Widget->GetClass()));
			if (UW_ContainsWidgetBlueprint(Nested, Needle, Visited, Depth + 1))
			{
				return true;
			}
		}
		return false;
	}
}

// =============================================================================
// FAddUserWidgetToWidgetAction
// =============================================================================

bool FAddUserWidgetToWidgetAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString Value;
	return GetRequiredString(Params, TEXT("widget_name"), Value, OutError)
		&& GetRequiredString(Params, TEXT("user_widget"), Value, OutError);
}

TSharedPtr<FJsonObject> FAddUserWidgetToWidgetAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	const FString WidgetName = Params->GetStringField(TEXT("widget_name"));
	const FString UserWidgetName = Params->GetStringField(TEXT("user_widget"));

	UWidgetBlueprint* WidgetBlueprint = FindWidgetBlueprintByName(WidgetName);
	if (!WidgetBlueprint)
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("Widget Blueprint '%s' not found in /Game/UI, /Game/Widgets, or /Game"), *WidgetName));
	}

	UWidgetBlueprint* ChildBlueprint = FindWidgetBlueprintByName(UserWidgetName);
	if (!ChildBlueprint)
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("User widget '%s' not found in /Game/UI, /Game/Widgets, or /Game"), *UserWidgetName));
	}
	if (!ChildBlueprint->GeneratedClass)
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("User widget '%s' has no compiled class. Compile it first."), *UserWidgetName));
	}

	TSet<UWidgetBlueprint*> Visited;
	if (UW_ContainsWidgetBlueprint(ChildBlueprint, WidgetBlueprint, Visited, 0))
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("Cannot embed '%s' in '%s': it would create a self or circular widget reference"), *UserWidgetName, *WidgetName));
	}

	const FString ChildName = GetOptionalString(Params, TEXT("child_name"), ChildBlueprint->GetName());
	if (WidgetBlueprint->WidgetTree->FindWidget(FName(*ChildName)))
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("A widget named '%s' already exists in '%s'"), *ChildName, *WidgetName));
	}

	FString Error;
	UPanelWidget* Parent = ResolveParentPanel(WidgetBlueprint, GetOptionalString(Params, TEXT("parent_widget")), Error);
	if (!Parent)
	{
		return FMCPCommonUtils::CreateErrorResponse(Error);
	}

	UUserWidget* Child = WidgetBlueprint->WidgetTree->ConstructWidget<UUserWidget>(TSubclassOf<UWidget>(ChildBlueprint->GeneratedClass), *ChildName);
	if (!Child)
	{
		return FMCPCommonUtils::CreateErrorResponse(TEXT("Failed to create user widget instance"));
	}

	UPanelSlot* Slot = Parent->AddChild(Child);
	if (!Slot)
	{
		return FMCPCommonUtils::CreateErrorResponse(TEXT("Failed to add user widget to parent panel"));
	}
	ApplyCanvasSlotLayout(Slot, Params);

	CompileAndSaveWidgetBlueprint(WidgetBlueprint);

	TSharedPtr<FJsonObject> ResultObj = MakeShared<FJsonObject>();
	ResultObj->SetBoolField(TEXT("success"), true);
	ResultObj->SetStringField(TEXT("widget_name"), ChildName);
	ResultObj->SetStringField(TEXT("user_widget"), ChildBlueprint->GetName());
	ResultObj->SetStringField(TEXT("parent"), Parent->GetName());
	return ResultObj;
}

// =============================================================================
// FAddCreateWidgetNodeAction
// =============================================================================

bool FAddCreateWidgetNodeAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString WidgetClass;
	if (!GetRequiredString(Params, TEXT("widget_class"), WidgetClass, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddCreateWidgetNodeAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	const FString WidgetClassName = Params->GetStringField(TEXT("widget_class"));
	const FString VariableName = GetOptionalString(Params, TEXT("variable_name"));
	const FVector2D Position = GetNodePosition(Params);

	UWidgetBlueprint* WidgetBlueprint = FindWidgetBlueprintByName(WidgetClassName);
	if (!WidgetBlueprint)
	{
		return CreateErrorResponse(FString::Printf(
			TEXT("Widget Blueprint '%s' not found in /Game/UI, /Game/Widgets, or /Game"), *WidgetClassName), TEXT("not_found"));
	}
	UClass* WidgetClass = WidgetBlueprint->GeneratedClass;
	if (!WidgetClass)
	{
		return CreateErrorResponse(FString::Printf(
			TEXT("Widget Blueprint '%s' has no compiled class. Compile it first."), *WidgetClassName), TEXT("validation_failed"));
	}

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);
	const UEdGraphSchema_K2* K2Schema = Cast<const UEdGraphSchema_K2>(TargetGraph->GetSchema());
	if (!K2Schema)
	{
		return CreateErrorResponse(TEXT("Target graph does not use the Blueprint schema"), TEXT("execution_failed"));
	}

	if (!VariableName.IsEmpty() && FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, FName(*VariableName)) == INDEX_NONE)
	{
		return CreateErrorResponse(FString::Printf(
			TEXT("Variable '%s' not found in '%s'. Create it with add_blueprint_variable first."), *VariableName, *Blueprint->GetName()), TEXT("not_found"));
	}

	// K2Node_CreateWidget is private to UMGEditor, so instantiate it by class path
	UClass* CreateWidgetNodeClass = FindObject<UClass>(nullptr, TEXT("/Script/UMGEditor.K2Node_CreateWidget"));
	if (!CreateWidgetNodeClass)
	{
		return CreateErrorResponse(TEXT("K2Node_CreateWidget is not available (UMGEditor module not loaded)"), TEXT("execution_failed"));
	}

	// Pre-allocate pins before PostPlacedNewNode runs, as the spawn-from-class node does
	UK2Node_ConstructObjectFromClass* CreateNode = Cast<UK2Node_ConstructObjectFromClass>(FEdGraphSchemaAction_K2NewNode::CreateNode(
		TargetGraph, TArrayView<UEdGraphPin*>(), Position,
		[CreateWidgetNodeClass](UEdGraph* InGraph) -> UK2Node*
		{
			return NewObject<UK2Node>(InGraph, CreateWidgetNodeClass);
		},
		[](UK2Node* NewNode)
		{
			CastChecked<UK2Node_ConstructObjectFromClass>(NewNode)->AllocateDefaultPins();
		},
		EK2NewNodeFlags::None));
	if (!CreateNode)
	{
		return CreateErrorResponse(TEXT("Failed to create Create Widget node"), TEXT("execution_failed"));
	}

	UEdGraphPin* ClassPin = CreateNode->GetClassPin();
	if (!ClassPin)
	{
		return CreateErrorResponse(TEXT("Create Widget node has no Class pin"), TEXT("execution_failed"));
	}
	K2Schema->TrySetDefaultObject(*ClassPin, WidgetClass);
	// Rebuilds the Return Value pin for the chosen widget class
	CreateNode->ReconstructNode();

	RegisterCreatedNode(CreateNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), CreateNode->NodeGuid.ToString());
	ResultData->SetStringField(TEXT("widget_class"), WidgetClass->GetName());

	if (!VariableName.IsEmpty())
	{
		UK2Node_VariableSet* SetNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_VariableSet>(
			TargetGraph, FVector2D(CreateNode->NodePosX + 320, CreateNode->NodePosY), EK2NewNodeFlags::None,
			[&VariableName](UK2Node_VariableSet* Node)
			{
				Node->VariableReference.SetSelfMember(FName(*VariableName));
			}
		);
		SetNode->ReconstructNode();

		UEdGraphPin* ThenPin = CreateNode->FindPin(UEdGraphSchema_K2::PN_Then);
		UEdGraphPin* ExecPin = SetNode->FindPin(UEdGraphSchema_K2::PN_Execute);
		UEdGraphPin* ResultPin = CreateNode->GetResultPin();
		UEdGraphPin* ValuePin = SetNode->FindPin(FName(*VariableName));

		const bool bExecConnected = ThenPin && ExecPin && K2Schema->TryCreateConnection(ThenPin, ExecPin);
		const bool bValueConnected = ResultPin && ValuePin && K2Schema->TryCreateConnection(ResultPin, ValuePin);

		RegisterCreatedNode(SetNode, Context);

		ResultData->SetStringField(TEXT("variable_name"), VariableName);
		ResultData->SetStringField(TEXT("set_node_id"), SetNode->NodeGuid.ToString());
		ResultData->SetBoolField(TEXT("exec_connected"), bExecConnected);
		ResultData->SetBoolField(TEXT("value_connected"), bValueConnected);
		if (!bValueConnected)
		{
			ResultData->SetStringField(TEXT("warning"),
				TEXT("Return Value was not wired to the variable (types are incompatible). Wire it manually or change the variable type."));
		}
	}

	MarkBlueprintModified(Blueprint, Context);
	return CreateSuccessResponse(ResultData);
}
