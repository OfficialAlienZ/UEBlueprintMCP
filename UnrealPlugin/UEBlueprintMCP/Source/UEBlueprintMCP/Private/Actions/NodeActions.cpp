// Copyright (c) 2025 zolnoor. All rights reserved.

#include "Actions/NodeActions.h"
#include "MCPCommonUtils.h"
#include "MCPNodeLayout.h"
#include "MCPInspectionUtils.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/Texture2D.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "EdGraphSchema_K2_Actions.h"
#include "K2Node_Event.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_CallFunction.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_InputAction.h"
#include "K2Node_Self.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_CallDelegate.h"
#include "K2Node_AddDelegate.h"
#include "K2Node_SpawnActorFromClass.h"
#if MCP_WITH_ENHANCED_INPUT
#include "K2Node_EnhancedInputAction.h"
#include "InputAction.h"
#endif
#include "K2Node_GetSubsystem.h"
#include "Subsystems/EngineSubsystem.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_GetArrayItem.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "UObject/CoreNetTypes.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UObject/UObjectIterator.h"

// ============================================================================
// Graph Operations (connect, find, delete, inspect)
// ============================================================================

bool FConnectBlueprintNodesAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	if (const TArray<TSharedPtr<FJsonValue>>* Connections = GetOptionalArray(Params, TEXT("connections")))
	{
		if (Connections->Num() == 0)
		{
			OutError = TEXT("'connections' must contain at least one entry");
			return false;
		}
		for (int32 i = 0; i < Connections->Num(); ++i)
		{
			const TSharedPtr<FJsonObject>* Item = nullptr;
			FString Value;
			if (!(*Connections)[i].IsValid() || !(*Connections)[i]->TryGetObject(Item) || !Item || !Item->IsValid())
			{
				OutError = FString::Printf(TEXT("connections[%d] must be an object"), i);
				return false;
			}
			for (const TCHAR* Key : { TEXT("source_node_id"), TEXT("source_pin"), TEXT("target_node_id"), TEXT("target_pin") })
			{
				if (!(*Item)->TryGetStringField(Key, Value) || Value.IsEmpty())
				{
					OutError = FString::Printf(TEXT("connections[%d] is missing required field '%s'"), i, Key);
					return false;
				}
			}
		}
		return ValidateGraph(Params, Context, OutError);
	}

	FString SourceNodeId, TargetNodeId, SourcePin, TargetPin;
	if (!GetRequiredString(Params, TEXT("source_node_id"), SourceNodeId, OutError)) return false;
	if (!GetRequiredString(Params, TEXT("target_node_id"), TargetNodeId, OutError)) return false;
	if (!GetRequiredString(Params, TEXT("source_pin"), SourcePin, OutError)) return false;
	if (!GetRequiredString(Params, TEXT("target_pin"), TargetPin, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FConnectBlueprintNodesAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	// Single connection
	const TArray<TSharedPtr<FJsonValue>>* Connections = GetOptionalArray(Params, TEXT("connections"));
	if (!Connections)
	{
		const FString SourceNodeId = Params->GetStringField(TEXT("source_node_id"));
		const FString TargetNodeId = Params->GetStringField(TEXT("target_node_id"));

		FString Error;
		if (!ConnectPair(TargetGraph, SourceNodeId, Params->GetStringField(TEXT("source_pin")),
			TargetNodeId, Params->GetStringField(TEXT("target_pin")), Context, Error))
		{
			return CreateErrorResponse(Error);
		}

		MarkBlueprintModified(Blueprint, Context);
		Context.RequestSave();

		TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
		ResultData->SetStringField(TEXT("source_node_id"), SourceNodeId);
		ResultData->SetStringField(TEXT("target_node_id"), TargetNodeId);
		return CreateSuccessResponse(ResultData);
	}

	// Batch: apply every connection, then mark/save the Blueprint once
	int32 Applied = 0;
	TArray<TSharedPtr<FJsonValue>> Failures;
	for (int32 i = 0; i < Connections->Num(); ++i)
	{
		const TSharedPtr<FJsonObject> Item = (*Connections)[i]->AsObject();
		FString Error;
		if (ConnectPair(TargetGraph,
			Item->GetStringField(TEXT("source_node_id")), Item->GetStringField(TEXT("source_pin")),
			Item->GetStringField(TEXT("target_node_id")), Item->GetStringField(TEXT("target_pin")), Context, Error))
		{
			++Applied;
		}
		else
		{
			TSharedPtr<FJsonObject> Failure = MakeShared<FJsonObject>();
			Failure->SetNumberField(TEXT("index"), i);
			Failure->SetStringField(TEXT("error"), Error);
			Failures.Add(MakeShared<FJsonValueObject>(Failure));
		}
	}

	if (Applied > 0)
	{
		MarkBlueprintModified(Blueprint, Context);
		Context.RequestSave();
	}

	if (Failures.Num() > 0)
	{
		TArray<FString> Messages;
		for (const TSharedPtr<FJsonValue>& Failure : Failures)
		{
			const TSharedPtr<FJsonObject> Obj = Failure->AsObject();
			Messages.Add(FString::Printf(TEXT("connections[%d]: %s"), (int32)Obj->GetNumberField(TEXT("index")), *Obj->GetStringField(TEXT("error"))));
		}
		return CreateErrorResponse(FString::Printf(TEXT("%d of %d connections applied; %d failed: %s"),
			Applied, Connections->Num(), Failures.Num(), *FString::Join(Messages, TEXT(" | "))));
	}

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetNumberField(TEXT("connected"), Applied);
	return CreateSuccessResponse(ResultData);
}

bool FConnectBlueprintNodesAction::ConnectPair(UEdGraph* TargetGraph, const FString& SourceNodeId, const FString& SourcePinName,
	const FString& TargetNodeId, const FString& TargetPinName, FMCPEditorContext& Context, FString& OutError) const
{
	// Find the nodes
	UEdGraphNode* SourceNode = nullptr;
	UEdGraphNode* TargetNode = nullptr;
	for (UEdGraphNode* Node : TargetGraph->Nodes)
	{
		if (!Node) continue;
		const FString Guid = Node->NodeGuid.ToString();
		if (Guid == SourceNodeId)
		{
			SourceNode = Node;
		}
		if (Guid == TargetNodeId)
		{
			TargetNode = Node;
		}
	}

	if (!SourceNode || !TargetNode)
	{
		OutError = TEXT("Source or target node not found");
		return false;
	}

	// Find pins and provide detailed error messages
	UEdGraphPin* SourcePin = FMCPCommonUtils::FindPin(SourceNode, SourcePinName, EGPD_Output);
	UEdGraphPin* TargetPin = FMCPCommonUtils::FindPin(TargetNode, TargetPinName, EGPD_Input);

	auto GetAvailablePins = [](UEdGraphNode* Node, EEdGraphPinDirection Direction) -> FString
	{
		TArray<FString> PinNames;
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin->Direction == Direction && !Pin->bHidden)
			{
				PinNames.Add(FString::Printf(TEXT("'%s' (%s)"),
					*Pin->PinName.ToString(),
					*Pin->PinType.PinCategory.ToString()));
			}
		}
		return FString::Join(PinNames, TEXT(", "));
	};

	if (!SourcePin)
	{
		FString AvailablePins = GetAvailablePins(SourceNode, EGPD_Output);
		OutError = FString::Printf(
			TEXT("Source pin '%s' not found on node. Available OUTPUT pins: [%s]"),
			*SourcePinName, *AvailablePins);
		return false;
	}

	if (!TargetPin)
	{
		FString AvailablePins = GetAvailablePins(TargetNode, EGPD_Input);
		OutError = FString::Printf(
			TEXT("Target pin '%s' not found on node. Available INPUT pins: [%s]"),
			*TargetPinName, *AvailablePins);
		return false;
	}

	// Connect using the schema
	const UEdGraphSchema* Schema = TargetGraph->GetSchema();
	if (!Schema)
	{
		OutError = TEXT("Failed to get graph schema");
		return false;
	}

	if (!Schema->TryCreateConnection(SourcePin, TargetPin))
	{
		OutError = FString::Printf(
			TEXT("Schema refused connection: '%s' (%s) -> '%s' (%s). Types may be incompatible."),
			*SourcePin->PinName.ToString(), *SourcePin->PinType.PinCategory.ToString(),
			*TargetPin->PinName.ToString(), *TargetPin->PinType.PinCategory.ToString());
		return false;
	}

	SourceNode->PinConnectionListChanged(SourcePin);
	TargetNode->PinConnectionListChanged(TargetPin);
	FMCPNodeLayout::OnPinsConnected(SourcePin, TargetPin, Context);
	return true;
}


bool FDisconnectBlueprintNodesAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	if (const TArray<TSharedPtr<FJsonValue>>* Connections = GetOptionalArray(Params, TEXT("connections")))
	{
		if (Connections->Num() == 0)
		{
			OutError = TEXT("'connections' must contain at least one entry");
			return false;
		}
		for (int32 i = 0; i < Connections->Num(); ++i)
		{
			const TSharedPtr<FJsonObject>* Item = nullptr;
			FString Value;
			if (!(*Connections)[i].IsValid() || !(*Connections)[i]->TryGetObject(Item) || !Item || !Item->IsValid())
			{
				OutError = FString::Printf(TEXT("connections[%d] must be an object"), i);
				return false;
			}
			for (const TCHAR* Key : { TEXT("source_node_id"), TEXT("source_pin"), TEXT("target_node_id"), TEXT("target_pin") })
			{
				if (!(*Item)->TryGetStringField(Key, Value) || Value.IsEmpty())
				{
					OutError = FString::Printf(TEXT("connections[%d] is missing required field '%s'"), i, Key);
					return false;
				}
			}
		}
		return ValidateGraph(Params, Context, OutError);
	}

	FString SourceNodeId, TargetNodeId, SourcePin, TargetPin;
	if (!GetRequiredString(Params, TEXT("source_node_id"), SourceNodeId, OutError)) return false;
	if (!GetRequiredString(Params, TEXT("target_node_id"), TargetNodeId, OutError)) return false;
	if (!GetRequiredString(Params, TEXT("source_pin"), SourcePin, OutError)) return false;
	if (!GetRequiredString(Params, TEXT("target_pin"), TargetPin, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FDisconnectBlueprintNodesAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	// Single wire
	const TArray<TSharedPtr<FJsonValue>>* Connections = GetOptionalArray(Params, TEXT("connections"));
	if (!Connections)
	{
		const FString SourceNodeId = Params->GetStringField(TEXT("source_node_id"));
		const FString TargetNodeId = Params->GetStringField(TEXT("target_node_id"));

		FString Error;
		if (!BreakPair(TargetGraph, SourceNodeId, Params->GetStringField(TEXT("source_pin")),
			TargetNodeId, Params->GetStringField(TEXT("target_pin")), Context, Error))
		{
			return CreateErrorResponse(Error);
		}

		MarkBlueprintModified(Blueprint, Context);
		Context.RequestSave();

		TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
		ResultData->SetStringField(TEXT("source_node_id"), SourceNodeId);
		ResultData->SetStringField(TEXT("target_node_id"), TargetNodeId);
		ResultData->SetNumberField(TEXT("disconnected"), 1);
		return CreateSuccessResponse(ResultData);
	}

	// Batch: break every wire, then mark/save the Blueprint once
	int32 Applied = 0;
	TArray<TSharedPtr<FJsonValue>> Failures;
	for (int32 i = 0; i < Connections->Num(); ++i)
	{
		const TSharedPtr<FJsonObject> Item = (*Connections)[i]->AsObject();
		FString Error;
		if (BreakPair(TargetGraph,
			Item->GetStringField(TEXT("source_node_id")), Item->GetStringField(TEXT("source_pin")),
			Item->GetStringField(TEXT("target_node_id")), Item->GetStringField(TEXT("target_pin")), Context, Error))
		{
			++Applied;
		}
		else
		{
			TSharedPtr<FJsonObject> Failure = MakeShared<FJsonObject>();
			Failure->SetNumberField(TEXT("index"), i);
			Failure->SetStringField(TEXT("error"), Error);
			Failures.Add(MakeShared<FJsonValueObject>(Failure));
		}
	}

	if (Applied > 0)
	{
		MarkBlueprintModified(Blueprint, Context);
		Context.RequestSave();
	}

	if (Failures.Num() > 0)
	{
		TArray<FString> Messages;
		for (const TSharedPtr<FJsonValue>& Failure : Failures)
		{
			const TSharedPtr<FJsonObject> Obj = Failure->AsObject();
			Messages.Add(FString::Printf(TEXT("connections[%d]: %s"), (int32)Obj->GetNumberField(TEXT("index")), *Obj->GetStringField(TEXT("error"))));
		}
		return CreateErrorResponse(FString::Printf(TEXT("%d of %d disconnects applied; %d failed: %s"),
			Applied, Connections->Num(), Failures.Num(), *FString::Join(Messages, TEXT(" | "))));
	}

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetNumberField(TEXT("disconnected"), Applied);
	return CreateSuccessResponse(ResultData);
}

bool FDisconnectBlueprintNodesAction::BreakPair(UEdGraph* TargetGraph, const FString& SourceNodeId, const FString& SourcePinName,
	const FString& TargetNodeId, const FString& TargetPinName, FMCPEditorContext& Context, FString& OutError) const
{
	UEdGraphNode* SourceNode = nullptr;
	UEdGraphNode* TargetNode = nullptr;
	for (UEdGraphNode* Node : TargetGraph->Nodes)
	{
		if (!Node) continue;
		const FString Guid = Node->NodeGuid.ToString();
		if (Guid == SourceNodeId)
		{
			SourceNode = Node;
		}
		if (Guid == TargetNodeId)
		{
			TargetNode = Node;
		}
	}

	if (!SourceNode || !TargetNode)
	{
		OutError = TEXT("Source or target node not found");
		return false;
	}

	UEdGraphPin* SourcePin = FMCPCommonUtils::FindPin(SourceNode, SourcePinName, EGPD_Output);
	UEdGraphPin* TargetPin = FMCPCommonUtils::FindPin(TargetNode, TargetPinName, EGPD_Input);

	if (!SourcePin)
	{
		OutError = FString::Printf(TEXT("Source pin '%s' not found as an OUTPUT pin on node"), *SourcePinName);
		return false;
	}

	if (!TargetPin)
	{
		OutError = FString::Printf(TEXT("Target pin '%s' not found as an INPUT pin on node"), *TargetPinName);
		return false;
	}

	if (!SourcePin->LinkedTo.Contains(TargetPin))
	{
		OutError = FString::Printf(TEXT("No wire between '%s' and '%s'; nothing to disconnect"),
			*SourcePinName, *TargetPinName);
		return false;
	}

	SourcePin->BreakLinkTo(TargetPin);
	SourceNode->PinConnectionListChanged(SourcePin);
	TargetNode->PinConnectionListChanged(TargetPin);
	return true;
}


bool FFindBlueprintNodesAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FFindBlueprintNodesAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString NodeType = GetOptionalString(Params, TEXT("node_type"));
	FString EventName = GetOptionalString(Params, TEXT("event_name"));
	const bool bFullDetail = GetOptionalString(Params, TEXT("detail"), TEXT("basic")).Equals(TEXT("full"), ESearchCase::IgnoreCase);
	const int32 Offset = FMath::Max(0, (int32)GetOptionalNumber(Params, TEXT("offset"), 0));
	const int32 Limit = FMath::Max(0, (int32)GetOptionalNumber(Params, TEXT("limit"), 0));

	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	TArray<TSharedPtr<FJsonValue>> NodesArray;
	int32 TotalMatches = 0;

	for (UEdGraphNode* Node : TargetGraph->Nodes)
	{
		if (!Node) continue;

		bool bMatch = false;

		if (NodeType.IsEmpty() || NodeType.Equals(TEXT("All"), ESearchCase::IgnoreCase))
		{
			// No filter - include all nodes
			bMatch = true;
		}
		else if (NodeType == TEXT("Event"))
		{
			UK2Node_Event* EventNode = Cast<UK2Node_Event>(Node);
			if (EventNode)
			{
				if (EventName.IsEmpty())
				{
					bMatch = true;
				}
				else if (EventNode->EventReference.GetMemberName() == FName(*EventName))
				{
					bMatch = true;
				}
			}
			UK2Node_CustomEvent* CustomNode = Cast<UK2Node_CustomEvent>(Node);
			if (CustomNode)
			{
				if (EventName.IsEmpty())
				{
					bMatch = true;
				}
				else if (CustomNode->CustomFunctionName == FName(*EventName))
				{
					bMatch = true;
				}
			}
		}
		else if (NodeType == TEXT("Function"))
		{
			if (Cast<UK2Node_CallFunction>(Node))
			{
				bMatch = true;
			}
		}
		else if (NodeType == TEXT("Variable"))
		{
			if (Cast<UK2Node_VariableGet>(Node) || Cast<UK2Node_VariableSet>(Node))
			{
				bMatch = true;
			}
		}
		else if (NodeType == TEXT("Macro"))
		{
			bMatch = Cast<UK2Node_MacroInstance>(Node) != nullptr;
		}
		else if (NodeType == TEXT("Cast"))
		{
			bMatch = Cast<UK2Node_DynamicCast>(Node) != nullptr;
		}
		else if (NodeType == TEXT("Comment"))
		{
			bMatch = Cast<UEdGraphNode_Comment>(Node) != nullptr;
		}

		if (bMatch)
		{
			if (TotalMatches++ < Offset || (Limit > 0 && NodesArray.Num() >= Limit))
			{
				continue;
			}
			NodesArray.Add(MakeShared<FJsonValueObject>(FMCPCommonUtils::NodeToJson(Node, bFullDetail)));
		}
	}

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("graph_name"), TargetGraph->GetName());
	ResultData->SetArrayField(TEXT("nodes"), NodesArray);
	ResultData->SetNumberField(TEXT("count"), NodesArray.Num());
	ResultData->SetNumberField(TEXT("total_matches"), TotalMatches);
	return CreateSuccessResponse(ResultData);
}


bool FDeleteBlueprintNodeAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString NodeId;
	if (!GetRequiredString(Params, TEXT("node_id"), NodeId, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FDeleteBlueprintNodeAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString NodeId = Params->GetStringField(TEXT("node_id"));

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	// Find the node
	UEdGraphNode* NodeToDelete = nullptr;
	for (UEdGraphNode* Node : TargetGraph->Nodes)
	{
		if (Node->NodeGuid.ToString() == NodeId)
		{
			NodeToDelete = Node;
			break;
		}
	}

	if (!NodeToDelete)
	{
		return CreateErrorResponse(FString::Printf(TEXT("Node not found with ID: %s"), *NodeId));
	}

	FString NodeClass = NodeToDelete->GetClass()->GetName();
	FString NodeTitle = NodeToDelete->GetNodeTitle(ENodeTitleType::FullTitle).ToString();

	// Break all pin connections
	for (UEdGraphPin* Pin : NodeToDelete->Pins)
	{
		Pin->BreakAllPinLinks();
	}

	// Remove from graph
	TargetGraph->RemoveNode(NodeToDelete);
	MarkBlueprintModified(Blueprint, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("deleted_node_id"), NodeId);
	ResultData->SetStringField(TEXT("deleted_node_class"), NodeClass);
	ResultData->SetStringField(TEXT("deleted_node_title"), NodeTitle);
	return CreateSuccessResponse(ResultData);
}


bool FGetNodePinsAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString NodeId;
	if (!GetRequiredString(Params, TEXT("node_id"), NodeId, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FGetNodePinsAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString NodeId = Params->GetStringField(TEXT("node_id"));
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	// Find the node
	UEdGraphNode* FoundNode = nullptr;
	for (UEdGraphNode* Node : TargetGraph->Nodes)
	{
		if (Node->NodeGuid.ToString() == NodeId)
		{
			FoundNode = Node;
			break;
		}
	}

	if (!FoundNode)
	{
		return CreateErrorResponse(FString::Printf(TEXT("Node not found with ID: %s"), *NodeId));
	}

	// Build array of pin info (includes defaults and linked_to connections)
	TArray<TSharedPtr<FJsonValue>> PinsArray;
	for (UEdGraphPin* Pin : FoundNode->Pins)
	{
		if (!Pin) continue;
		PinsArray.Add(MakeShared<FJsonValueObject>(FMCPCommonUtils::PinToJson(Pin, true)));
	}

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_class"), FoundNode->GetClass()->GetName());
	ResultData->SetStringField(TEXT("node_title"), FoundNode->GetNodeTitle(ENodeTitleType::FullTitle).ToString());
	ResultData->SetArrayField(TEXT("pins"), PinsArray);
	return CreateSuccessResponse(ResultData);
}


// ============================================================================
// Node Positioning
// ============================================================================

bool FSetNodePositionAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString NodeId;
	if (!GetRequiredString(Params, TEXT("node_id"), NodeId, OutError)) return false;

	const TArray<TSharedPtr<FJsonValue>>* PosArray;
	if (!Params->TryGetArrayField(TEXT("node_position"), PosArray) || PosArray->Num() < 2)
	{
		OutError = TEXT("node_position must be an [X, Y] array");
		return false;
	}

	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FSetNodePositionAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString NodeId = Params->GetStringField(TEXT("node_id"));
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	// Find the node by GUID
	UEdGraphNode* TargetNode = nullptr;
	for (UEdGraphNode* Node : TargetGraph->Nodes)
	{
		if (Node->NodeGuid.ToString() == NodeId)
		{
			TargetNode = Node;
			break;
		}
	}

	if (!TargetNode)
	{
		return CreateErrorResponse(FString::Printf(TEXT("Node not found with ID: %s"), *NodeId));
	}

	// Set position (a hand-placed node is no longer moved by the automatic layout)
	TargetNode->NodePosX = (int32)Position.X;
	TargetNode->NodePosY = (int32)Position.Y;
	FMCPNodeLayout::ForgetNode(TargetNode, Context);

	MarkBlueprintModified(Blueprint, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), NodeId);
	ResultData->SetNumberField(TEXT("node_x"), TargetNode->NodePosX);
	ResultData->SetNumberField(TEXT("node_y"), TargetNode->NodePosY);
	return CreateSuccessResponse(ResultData);
}


// ============================================================================
// Event Nodes
// ============================================================================

bool FAddBlueprintEventNodeAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString EventName;
	if (!GetRequiredString(Params, TEXT("event_name"), EventName, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddBlueprintEventNodeAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString EventName = Params->GetStringField(TEXT("event_name"));
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* EventGraph = GetTargetGraph(Params, Context);

	UK2Node_Event* EventNode = FMCPCommonUtils::CreateEventNode(EventGraph, EventName, Position);
	if (!EventNode)
	{
		return CreateErrorResponse(TEXT("Failed to create event node"));
	}

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(EventNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), EventNode->NodeGuid.ToString());
	return CreateSuccessResponse(ResultData);
}


bool FAddBlueprintInputActionNodeAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString ActionName;
	if (!GetRequiredString(Params, TEXT("action_name"), ActionName, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddBlueprintInputActionNodeAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString ActionName = Params->GetStringField(TEXT("action_name"));
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* EventGraph = FMCPCommonUtils::FindOrCreateEventGraph(Blueprint);

	UK2Node_InputAction* InputActionNode = FMCPCommonUtils::CreateInputActionNode(EventGraph, ActionName, Position);
	if (!InputActionNode)
	{
		return CreateErrorResponse(TEXT("Failed to create input action node"));
	}

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(InputActionNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), InputActionNode->NodeGuid.ToString());
	return CreateSuccessResponse(ResultData);
}


#if MCP_WITH_ENHANCED_INPUT
bool FAddEnhancedInputActionNodeAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString ActionName;
	if (!GetRequiredString(Params, TEXT("action_name"), ActionName, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddEnhancedInputActionNodeAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString ActionName = Params->GetStringField(TEXT("action_name"));
	FString ActionPath = GetOptionalString(Params, TEXT("action_path"), TEXT("/Game/Input"));
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* EventGraph = FMCPCommonUtils::FindOrCreateEventGraph(Blueprint);

	// Load the UInputAction asset
	FString AssetPath = FString::Printf(TEXT("%s/%s.%s"), *ActionPath, *ActionName, *ActionName);
	UInputAction* InputActionAsset = LoadObject<UInputAction>(nullptr, *AssetPath);
	if (!InputActionAsset)
	{
		return CreateErrorResponse(FString::Printf(TEXT("Input Action asset not found: %s"), *AssetPath));
	}

	// Create the Enhanced Input Action node using editor's spawn API
	UK2Node_EnhancedInputAction* ActionNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_EnhancedInputAction>(
		EventGraph, Position, EK2NewNodeFlags::None,
		[InputActionAsset](UK2Node_EnhancedInputAction* Node) { Node->InputAction = InputActionAsset; }
	);

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(ActionNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), ActionNode->NodeGuid.ToString());
	return CreateSuccessResponse(ResultData);
}
#endif // MCP_WITH_ENHANCED_INPUT


bool FAddBlueprintCustomEventAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString EventName;
	if (!GetRequiredString(Params, TEXT("event_name"), EventName, OutError)) return false;

	const FString Replication = GetOptionalString(Params, TEXT("replication"));
	if (!Replication.IsEmpty() &&
		!Replication.Equals(TEXT("none"), ESearchCase::IgnoreCase) &&
		!Replication.Equals(TEXT("server"), ESearchCase::IgnoreCase) &&
		!Replication.Equals(TEXT("client"), ESearchCase::IgnoreCase) &&
		!Replication.Equals(TEXT("multicast"), ESearchCase::IgnoreCase))
	{
		OutError = FString::Printf(TEXT("Invalid replication '%s'. Use none, server, client or multicast."), *Replication);
		return false;
	}
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddBlueprintCustomEventAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString EventName = Params->GetStringField(TEXT("event_name"));
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* EventGraph = GetTargetGraph(Params, Context);

	const FString Replication = GetOptionalString(Params, TEXT("replication"));
	const bool bHasReliable = Params->HasField(TEXT("reliable"));
	const bool bReliable = GetOptionalBool(Params, TEXT("reliable"), false);

	// Applies replication / reliable flags to a custom event (flags not given are left untouched)
	auto ApplyReplication = [&](UK2Node_CustomEvent* Node)
	{
		if (!Replication.IsEmpty())
		{
			Node->FunctionFlags &= ~(FUNC_Net | FUNC_NetServer | FUNC_NetClient | FUNC_NetMulticast | FUNC_NetReliable);
			if (Replication.Equals(TEXT("server"), ESearchCase::IgnoreCase))
			{
				Node->FunctionFlags |= (FUNC_Net | FUNC_NetServer);
			}
			else if (Replication.Equals(TEXT("client"), ESearchCase::IgnoreCase))
			{
				Node->FunctionFlags |= (FUNC_Net | FUNC_NetClient);
			}
			else if (Replication.Equals(TEXT("multicast"), ESearchCase::IgnoreCase))
			{
				Node->FunctionFlags |= (FUNC_Net | FUNC_NetMulticast);
			}
			// "none" leaves the event non-replicated (and drops reliable)
			if (bReliable && !Replication.Equals(TEXT("none"), ESearchCase::IgnoreCase))
			{
				Node->FunctionFlags |= FUNC_NetReliable;
			}
		}
		else if (bHasReliable && (Node->FunctionFlags & FUNC_Net))
		{
			if (bReliable) Node->FunctionFlags |= FUNC_NetReliable;
			else Node->FunctionFlags &= ~FUNC_NetReliable;
		}
	};

	// An event with this name already exists: update its replication flags instead of creating a duplicate
	if (!Replication.IsEmpty() || bHasReliable)
	{
		for (UEdGraphNode* GraphNode : EventGraph->Nodes)
		{
			UK2Node_CustomEvent* Existing = Cast<UK2Node_CustomEvent>(GraphNode);
			if (Existing && Existing->CustomFunctionName == FName(*EventName))
			{
				ApplyReplication(Existing);
				FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
				MarkBlueprintModified(Blueprint, Context);

				TSharedPtr<FJsonObject> UpdatedData = MakeShared<FJsonObject>();
				UpdatedData->SetStringField(TEXT("node_id"), Existing->NodeGuid.ToString());
				UpdatedData->SetStringField(TEXT("event_name"), EventName);
				UpdatedData->SetBoolField(TEXT("updated_existing"), true);
				UpdatedData->SetBoolField(TEXT("replicated"), (Existing->FunctionFlags & FUNC_Net) != 0);
				UpdatedData->SetBoolField(TEXT("reliable"), (Existing->FunctionFlags & FUNC_NetReliable) != 0);
				return CreateSuccessResponse(UpdatedData);
			}
		}
	}

	// Create Custom Event node using editor's spawn API
	UK2Node_CustomEvent* CustomEventNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_CustomEvent>(
		EventGraph, Position, EK2NewNodeFlags::None,
		[&EventName](UK2Node_CustomEvent* Node) { Node->CustomFunctionName = FName(*EventName); }
	);
	ApplyReplication(CustomEventNode);

	// Add parameters if provided
	const TArray<TSharedPtr<FJsonValue>>* ParametersArray = GetOptionalArray(Params, TEXT("parameters"));
	if (ParametersArray)
	{
		for (const TSharedPtr<FJsonValue>& ParamValue : *ParametersArray)
		{
			const TSharedPtr<FJsonObject>* ParamObj;
			if (ParamValue->TryGetObject(ParamObj) && ParamObj)
			{
				FString ParamName, ParamType;
				if ((*ParamObj)->TryGetStringField(TEXT("name"), ParamName) &&
					(*ParamObj)->TryGetStringField(TEXT("type"), ParamType))
				{
					FEdGraphPinType PinType;
					PinType.PinCategory = UEdGraphSchema_K2::PC_Float;

					if (ParamType.Equals(TEXT("Float"), ESearchCase::IgnoreCase) ||
						ParamType.Equals(TEXT("Double"), ESearchCase::IgnoreCase))
					{
						MCPCompat::SetRealPinType(PinType);
					}
					else if (ParamType.Equals(TEXT("Boolean"), ESearchCase::IgnoreCase) ||
							 ParamType.Equals(TEXT("Bool"), ESearchCase::IgnoreCase))
					{
						PinType.PinCategory = UEdGraphSchema_K2::PC_Boolean;
					}
					else if (ParamType.Equals(TEXT("Integer"), ESearchCase::IgnoreCase) ||
							 ParamType.Equals(TEXT("Int"), ESearchCase::IgnoreCase))
					{
						PinType.PinCategory = UEdGraphSchema_K2::PC_Int;
					}
					else if (ParamType.Equals(TEXT("Vector"), ESearchCase::IgnoreCase))
					{
						PinType.PinCategory = UEdGraphSchema_K2::PC_Struct;
						PinType.PinSubCategoryObject = TBaseStructure<FVector>::Get();
					}
					else if (ParamType.Equals(TEXT("String"), ESearchCase::IgnoreCase))
					{
						PinType.PinCategory = UEdGraphSchema_K2::PC_String;
					}

					TSharedPtr<FUserPinInfo> NewPinInfo = MakeShared<FUserPinInfo>();
					NewPinInfo->PinName = FName(*ParamName);
					NewPinInfo->PinType = PinType;
					NewPinInfo->DesiredPinDirection = EGPD_Output;
					CustomEventNode->UserDefinedPins.Add(NewPinInfo);
				}
			}
		}
		CustomEventNode->ReconstructNode();
	}

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(CustomEventNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), CustomEventNode->NodeGuid.ToString());
	ResultData->SetStringField(TEXT("event_name"), EventName);
	ResultData->SetBoolField(TEXT("replicated"), (CustomEventNode->FunctionFlags & FUNC_Net) != 0);
	ResultData->SetBoolField(TEXT("reliable"), (CustomEventNode->FunctionFlags & FUNC_NetReliable) != 0);
	return CreateSuccessResponse(ResultData);
}


// ============================================================================
// Variable Nodes
// ============================================================================

namespace
{
	UClass* ResolveOwnerClass(const FString& ClassName);

	/**
	 * Strip an array container from a variable type string. Accepts "Array of String", "Array<String>",
	 * "String[]" and "String Array". Returns the element type name and sets bOutIsArray.
	 */
	FString SplitVariableContainer(const FString& TypeName, bool& bOutIsArray)
	{
		const FString Trimmed = TypeName.TrimStartAndEnd();
		bOutIsArray = false;

		if (Trimmed.StartsWith(TEXT("Array of "), ESearchCase::IgnoreCase))
		{
			bOutIsArray = true;
			return Trimmed.Mid(9).TrimStartAndEnd();
		}
		if (Trimmed.StartsWith(TEXT("Array<"), ESearchCase::IgnoreCase) && Trimmed.EndsWith(TEXT(">")))
		{
			bOutIsArray = true;
			return Trimmed.Mid(6, Trimmed.Len() - 7).TrimStartAndEnd();
		}
		if (Trimmed.EndsWith(TEXT("[]")))
		{
			bOutIsArray = true;
			return Trimmed.LeftChop(2).TrimStartAndEnd();
		}
		if (Trimmed.EndsWith(TEXT(" Array"), ESearchCase::IgnoreCase))
		{
			bOutIsArray = true;
			return Trimmed.LeftChop(6).TrimStartAndEnd();
		}
		return Trimmed;
	}
}

bool FAddBlueprintVariableAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString VariableName, VariableType;
	if (!GetRequiredString(Params, TEXT("variable_name"), VariableName, OutError)) return false;
	if (!GetRequiredString(Params, TEXT("variable_type"), VariableType, OutError)) return false;
	return ValidateBlueprint(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddBlueprintVariableAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString VariableName = Params->GetStringField(TEXT("variable_name"));
	const FString VariableTypeArg = Params->GetStringField(TEXT("variable_type"));
	bool bIsArray = false;
	const FString VariableType = SplitVariableContainer(VariableTypeArg, bIsArray);
	bool IsExposed = GetOptionalBool(Params, TEXT("is_exposed"), false);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);

	// Create variable based on type
	FEdGraphPinType PinType;
	if (VariableType == TEXT("Boolean"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_Boolean;
	}
	else if (VariableType == TEXT("Integer") || VariableType == TEXT("Int"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_Int;
	}
	else if (VariableType == TEXT("Float"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_Float;
	}
	else if (VariableType == TEXT("String"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_String;
	}
	else if (VariableType == TEXT("Vector"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_Struct;
		PinType.PinSubCategoryObject = TBaseStructure<FVector>::Get();
	}
	else if (VariableType == TEXT("Vector2D"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_Struct;
		PinType.PinSubCategoryObject = TBaseStructure<FVector2D>::Get();
	}
	else if (VariableType == TEXT("EventDispatcher") || VariableType == TEXT("MulticastDelegate"))
	{
		PinType.PinCategory = UEdGraphSchema_K2::PC_MCDelegate;
	}
	else if (VariableType == TEXT("Texture") || VariableType == TEXT("Texture2D") || VariableType == TEXT("Texture Object Reference"))
	{
		// Texture Object Reference (UTexture2D)
		PinType.PinCategory = UEdGraphSchema_K2::PC_Object;
		PinType.PinSubCategoryObject = UTexture2D::StaticClass();
	}
	else if (VariableType.StartsWith(TEXT("Object:"), ESearchCase::IgnoreCase))
	{
		// Generic object reference: 'Object:StaticMesh', 'Object:/Script/Engine.Material', 'Object:BP_Objective'
		const FString ClassName = VariableType.Mid(7).TrimStartAndEnd();
		UClass* ObjectClass = ResolveOwnerClass(ClassName);
		if (!ObjectClass)
		{
			return CreateErrorResponse(FString::Printf(TEXT("Object class '%s' not found for variable type '%s'. Use a Blueprint name, a class path (/Script/Engine.StaticMesh) or a native class name (StaticMesh)."), *ClassName, *VariableTypeArg));
		}
		PinType.PinCategory = UEdGraphSchema_K2::PC_Object;
		PinType.PinSubCategoryObject = ObjectClass;
	}
	else
	{
		return CreateErrorResponse(FString::Printf(TEXT("Unsupported variable type: %s. Supported: Boolean, Integer, Float, String, Vector, Vector2D, EventDispatcher, Texture (Texture Object Reference), Object:<Class>. Add [] / 'Array of' for arrays."), *VariableTypeArg));
	}

	if (bIsArray)
	{
		PinType.ContainerType = EPinContainerType::Array;
	}

	// Resolve replication condition up front so we fail before modifying the Blueprint
	const FString ConditionName = GetOptionalString(Params, TEXT("replication_condition"));
	ELifetimeCondition Condition = COND_None;
	if (!ConditionName.IsEmpty())
	{
		const UEnum* ConditionEnum = StaticEnum<ELifetimeCondition>();
		int64 Value = ConditionEnum ? ConditionEnum->GetValueByNameString(ConditionName) : INDEX_NONE;
		if (Value == INDEX_NONE && ConditionEnum)
		{
			Value = ConditionEnum->GetValueByNameString(FString(TEXT("COND_")) + ConditionName);
		}
		if (Value == INDEX_NONE)
		{
			return CreateErrorResponse(FString::Printf(
				TEXT("Invalid replication_condition '%s'. Use e.g. None, InitialOnly, OwnerOnly, SkipOwner, SimulatedOnly, AutonomousOnly, SimulatedOrPhysics, InitialOrOwner, Custom, ReplayOrOwner, ReplayOnly, SimulatedOnlyNoReplay, SimulatedOrPhysicsNoReplay, SkipReplay, Never."),
				*ConditionName));
		}
		Condition = (ELifetimeCondition)Value;
	}

	const FName VarFName(*VariableName);
	const bool bAlreadyExists = FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, VarFName) != INDEX_NONE;
	if (!bAlreadyExists)
	{
		FBlueprintEditorUtils::AddMemberVariable(Blueprint, VarFName, PinType);
	}

	// Set variable properties (also applied to an existing variable so flags can be changed after creation)
	bool bReplicated = false;
	for (FBPVariableDescription& Variable : Blueprint->NewVariables)
	{
		if (Variable.VarName == VarFName)
		{
			if (IsExposed)
			{
				Variable.PropertyFlags |= CPF_Edit;
			}
			if (Params->HasField(TEXT("replicated")))
			{
				if (GetOptionalBool(Params, TEXT("replicated"), false))
				{
					Variable.PropertyFlags |= CPF_Net;
				}
				else
				{
					Variable.PropertyFlags &= ~CPF_Net;
					Variable.ReplicationCondition = COND_None;
				}
			}
			if (!ConditionName.IsEmpty())
			{
				Variable.PropertyFlags |= CPF_Net;
				Variable.ReplicationCondition = Condition;
			}
			bReplicated = (Variable.PropertyFlags & CPF_Net) != 0;
			break;
		}
	}

	MarkBlueprintModified(Blueprint, Context);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("variable_name"), VariableName);
	ResultData->SetStringField(TEXT("variable_type"), VariableTypeArg);
	ResultData->SetBoolField(TEXT("replicated"), bReplicated);
	ResultData->SetBoolField(TEXT("already_existed"), bAlreadyExists);
	return CreateSuccessResponse(ResultData);
}


bool FAddBlueprintVariableGetAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString VariableName;
	if (!GetRequiredString(Params, TEXT("variable_name"), VariableName, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

namespace
{
	/**
	 * Resolve a class from a Blueprint name/path (BP_Objective), a class path
	 * (/Script/Engine.Actor, /Game/X/BP_Y.BP_Y_C) or a native class name (Actor / AActor).
	 */
	UClass* ResolveOwnerClass(const FString& ClassName)
	{
		if (UBlueprint* OwnerBP = FMCPCommonUtils::FindBlueprint(ClassName))
		{
			return OwnerBP->GeneratedClass ? OwnerBP->GeneratedClass.Get() : OwnerBP->SkeletonGeneratedClass.Get();
		}

		if (ClassName.Contains(TEXT("/")) || ClassName.Contains(TEXT(".")))
		{
			if (UClass* ByPath = LoadClass<UObject>(nullptr, *ClassName))
			{
				return ByPath;
			}
		}

		if (UClass* Engine = LoadClass<UObject>(nullptr, *FString::Printf(TEXT("/Script/Engine.%s"), *ClassName)))
		{
			return Engine;
		}

		// Any loaded class by name, with or without the A/U prefix
		for (TObjectIterator<UClass> It; It; ++It)
		{
			const FString Name = It->GetName();
			if (Name == ClassName || (Name.Len() > 1 && Name.RightChop(1) == ClassName && (Name[0] == TEXT('A') || Name[0] == TEXT('U'))))
			{
				return *It;
			}
		}
		return nullptr;
	}

	/**
	 * Resolve the optional `owner_class` (alias `target`) param of the variable get/set actions and
	 * check the variable exists on it. OutClass stays null when no owner was given (self variable).
	 * Returns false and fills OutError when the class or variable cannot be found.
	 */
	bool ResolveVariableOwner(const TSharedPtr<FJsonObject>& Params, const FString& VariableName, UClass*& OutClass, FString& OutError)
	{
		OutClass = nullptr;
		FString OwnerClassName;
		if (!Params->TryGetStringField(TEXT("owner_class"), OwnerClassName) || OwnerClassName.IsEmpty())
		{
			Params->TryGetStringField(TEXT("target"), OwnerClassName);
		}
		if (OwnerClassName.IsEmpty())
		{
			return true;
		}

		UClass* OwnerClass = ResolveOwnerClass(OwnerClassName);
		if (!OwnerClass)
		{
			OutError = FString::Printf(
				TEXT("owner_class '%s' not found. Use a Blueprint name (BP_Objective), a class path or a native class name."), *OwnerClassName);
			return false;
		}

		FProperty* Property = OwnerClass->FindPropertyByName(FName(*VariableName));
		if (!Property)
		{
			// Variables added to a Blueprint but not yet compiled only exist on the skeleton class
			if (UBlueprint* OwnerBP = Cast<UBlueprint>(OwnerClass->ClassGeneratedBy))
			{
				if (OwnerBP->SkeletonGeneratedClass)
				{
					Property = OwnerBP->SkeletonGeneratedClass->FindPropertyByName(FName(*VariableName));
				}
			}
		}
		if (!Property)
		{
			OutError = FString::Printf(
				TEXT("Variable '%s' not found on class '%s'. Compile the owner Blueprint if the variable was just added."),
				*VariableName, *OwnerClass->GetName());
			return false;
		}

		OutClass = OwnerClass;
		return true;
	}
}

TSharedPtr<FJsonObject> FAddBlueprintVariableGetAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString VariableName = Params->GetStringField(TEXT("variable_name"));
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	// Optional: read a variable that lives on another object (node gets a Target pin)
	UClass* OwnerClass = nullptr;
	FString OwnerError;
	if (!ResolveVariableOwner(Params, VariableName, OwnerClass, OwnerError))
	{
		return CreateErrorResponse(OwnerError, TEXT("not_found"));
	}

	UK2Node_VariableGet* VarGetNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_VariableGet>(
		TargetGraph, Position, EK2NewNodeFlags::None,
		[&VariableName, OwnerClass](UK2Node_VariableGet* Node)
		{
			if (OwnerClass)
			{
				Node->VariableReference.SetExternalMember(FName(*VariableName), OwnerClass);
			}
			else
			{
				Node->VariableReference.SetSelfMember(FName(*VariableName));
			}
		}
	);
	VarGetNode->ReconstructNode();

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(VarGetNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), VarGetNode->NodeGuid.ToString());
	if (OwnerClass)
	{
		ResultData->SetStringField(TEXT("owner_class"), OwnerClass->GetName());
		ResultData->SetStringField(TEXT("target_pin"), UEdGraphSchema_K2::PN_Self.ToString());
	}
	return CreateSuccessResponse(ResultData);
}


bool FAddBlueprintVariableSetAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString VariableName;
	if (!GetRequiredString(Params, TEXT("variable_name"), VariableName, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddBlueprintVariableSetAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString VariableName = Params->GetStringField(TEXT("variable_name"));
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	// Optional: write a variable that lives on another object (node gets a Target pin)
	UClass* OwnerClass = nullptr;
	FString OwnerError;
	if (!ResolveVariableOwner(Params, VariableName, OwnerClass, OwnerError))
	{
		return CreateErrorResponse(OwnerError, TEXT("not_found"));
	}

	UK2Node_VariableSet* VarSetNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_VariableSet>(
		TargetGraph, Position, EK2NewNodeFlags::None,
		[&VariableName, OwnerClass](UK2Node_VariableSet* Node)
		{
			if (OwnerClass)
			{
				Node->VariableReference.SetExternalMember(FName(*VariableName), OwnerClass);
			}
			else
			{
				Node->VariableReference.SetSelfMember(FName(*VariableName));
			}
		}
	);
	VarSetNode->ReconstructNode();

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(VarSetNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), VarSetNode->NodeGuid.ToString());
	if (OwnerClass)
	{
		ResultData->SetStringField(TEXT("owner_class"), OwnerClass->GetName());
		ResultData->SetStringField(TEXT("target_pin"), UEdGraphSchema_K2::PN_Self.ToString());
	}
	return CreateSuccessResponse(ResultData);
}


bool FSetNodePinDefaultAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString NodeId, PinName, DefaultValue;
	if (!GetRequiredString(Params, TEXT("node_id"), NodeId, OutError)) return false;
	if (!GetRequiredString(Params, TEXT("pin_name"), PinName, OutError)) return false;
	if (!GetRequiredString(Params, TEXT("default_value"), DefaultValue, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FSetNodePinDefaultAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString NodeId = Params->GetStringField(TEXT("node_id"));
	FString PinName = Params->GetStringField(TEXT("pin_name"));
	FString DefaultValue = Params->GetStringField(TEXT("default_value"));

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	// Find the node
	UEdGraphNode* TargetNode = nullptr;
	for (UEdGraphNode* Node : TargetGraph->Nodes)
	{
		if (Node->NodeGuid.ToString() == NodeId)
		{
			TargetNode = Node;
			break;
		}
	}

	if (!TargetNode)
	{
		return CreateErrorResponse(FString::Printf(TEXT("Node not found: %s"), *NodeId));
	}

	// Find the pin
	UEdGraphPin* TargetPin = FMCPCommonUtils::FindPin(TargetNode, PinName, EGPD_Input);
	if (!TargetPin)
	{
		return CreateErrorResponse(FString::Printf(TEXT("Pin not found: %s"), *PinName));
	}

	// Set the default value - handle object pins differently
	if (TargetPin->PinType.PinCategory == UEdGraphSchema_K2::PC_Object ||
		TargetPin->PinType.PinCategory == UEdGraphSchema_K2::PC_Class ||
		TargetPin->PinType.PinCategory == UEdGraphSchema_K2::PC_SoftObject ||
		TargetPin->PinType.PinCategory == UEdGraphSchema_K2::PC_SoftClass)
	{
		UObject* LoadedObject = StaticLoadObject(UObject::StaticClass(), nullptr, *DefaultValue);
		if (LoadedObject)
		{
			TargetPin->DefaultObject = LoadedObject;
			TargetPin->DefaultValue.Empty();
		}
		else
		{
			return CreateErrorResponse(FString::Printf(TEXT("Failed to load object: %s"), *DefaultValue));
		}
	}
	else
	{
		TargetPin->DefaultValue = DefaultValue;
	}

	MarkBlueprintModified(Blueprint, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("pin_name"), PinName);
	ResultData->SetStringField(TEXT("default_value"), DefaultValue);
	return CreateSuccessResponse(ResultData);
}


// ============================================================================
// Function Nodes
// ============================================================================

// Resolves a class from a full path (/Script/Module.Class) or from its name in any loaded module, plugins included.
// Accepts the name with or without the U prefix (UVaRestJsonObject or VaRestJsonObject).
static UClass* Node_FindLoadedClass(const FString& ClassName)
{
	if (ClassName.StartsWith(TEXT("/Script/")))
	{
		return LoadClass<UObject>(nullptr, *ClassName);
	}

	const bool bHasUPrefix = ClassName.Len() > 1 && ClassName[0] == TEXT('U') && FChar::IsUpper(ClassName[1]);
	const FString UnprefixedName = bHasUPrefix ? ClassName.Mid(1) : ClassName;
	for (TObjectIterator<UClass> ClassIt; ClassIt; ++ClassIt)
	{
		const FString ObjectName = ClassIt->GetName();
		if (ObjectName.Equals(ClassName, ESearchCase::IgnoreCase) || ObjectName.Equals(UnprefixedName, ESearchCase::IgnoreCase))
		{
			return *ClassIt;
		}
	}
	return nullptr;
}

bool FAddBlueprintFunctionNodeAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString Target, FunctionName;
	if (!GetRequiredString(Params, TEXT("target"), Target, OutError)) return false;
	if (!GetRequiredString(Params, TEXT("function_name"), FunctionName, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddBlueprintFunctionNodeAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString Target = Params->GetStringField(TEXT("target"));
	FString FunctionName = Params->GetStringField(TEXT("function_name"));
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	// Find the function
	UFunction* Function = nullptr;
	UClass* TargetClass = nullptr;

	// Direct mapping for known library classes
	FString TargetLower = Target.ToLower();
	if (TargetLower.Contains(TEXT("kismetmathlibrary")) || TargetLower.Contains(TEXT("math")))
	{
		TargetClass = UKismetMathLibrary::StaticClass();
	}
	else if (TargetLower.Contains(TEXT("kismetsystemlibrary")) || TargetLower.Contains(TEXT("systemlibrary")))
	{
		TargetClass = UKismetSystemLibrary::StaticClass();
	}
	else if (TargetLower.Contains(TEXT("gameplaystatics")))
	{
		TargetClass = UGameplayStatics::StaticClass();
	}
	else if (TargetLower.Contains(TEXT("enhancedinputlocalplayersubsystem")) || TargetLower.Contains(TEXT("inputsubsystem")))
	{
		// Resolved by name so it works whether or not the EnhancedInput module is linked.
		TargetClass = LoadClass<UObject>(nullptr, TEXT("/Script/EnhancedInput.EnhancedInputLocalPlayerSubsystem"));
	}

	// If not a known class, try module paths
	if (!TargetClass)
	{
		TArray<FString> CandidateNames;
		CandidateNames.Add(Target);
		if (!Target.StartsWith(TEXT("U")))
		{
			CandidateNames.Add(TEXT("U") + Target);
		}

		static const FString ModulePaths[] = {
			TEXT("/Script/Engine"),
			TEXT("/Script/CoreUObject"),
			TEXT("/Script/UMG"),
		};

		for (const FString& Candidate : CandidateNames)
		{
			if (TargetClass) break;
			for (const FString& ModulePath : ModulePaths)
			{
				FString FullPath = FString::Printf(TEXT("%s.%s"), *ModulePath, *Candidate);
				TargetClass = LoadClass<UObject>(nullptr, *FullPath);
				if (TargetClass) break;
			}
		}
	}

	// Full class path or a class name from any loaded module (plugins included)
	if (!TargetClass && !Target.Equals(TEXT("self"), ESearchCase::IgnoreCase))
	{
		TargetClass = Node_FindLoadedClass(Target);
	}

	// Look for function in target class
	if (TargetClass)
	{
		Function = TargetClass->FindFunctionByName(*FunctionName);
		// Try case-insensitive match
		if (!Function)
		{
			for (TFieldIterator<UFunction> FuncIt(TargetClass); FuncIt; ++FuncIt)
			{
				if ((*FuncIt)->GetName().Equals(FunctionName, ESearchCase::IgnoreCase))
				{
					Function = *FuncIt;
					break;
				}
			}
		}
	}

	// Fallback to blueprint class
	if (!Function)
	{
		Function = Blueprint->GeneratedClass->FindFunctionByName(*FunctionName);
	}

	if (!Function)
	{
		return CreateErrorResponse(FString::Printf(TEXT("Function not found: %s in target %s"), *FunctionName, *Target));
	}

	UK2Node_CallFunction* FunctionNode = FMCPCommonUtils::CreateFunctionCallNode(TargetGraph, Function, Position);
	if (!FunctionNode)
	{
		return CreateErrorResponse(TEXT("Failed to create function call node"));
	}

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(FunctionNode, Context);

	// Static functions with a WorldContext pin (e.g. Get Game Instance) resolve the world from an object: wire self.
	FString WorldContextPinName;
	if (Function->HasAnyFunctionFlags(FUNC_Static) && Function->GetStringMetaDataHierarchical(TEXT("WorldContext"), &WorldContextPinName))
	{
		UEdGraphPin* WorldContextPin = FunctionNode->FindPin(FName(*WorldContextPinName));
		if (WorldContextPin && WorldContextPin->LinkedTo.Num() == 0)
		{
			UK2Node_Self* SelfNode = FMCPCommonUtils::CreateSelfReferenceNode(TargetGraph, FVector2D(FunctionNode->NodePosX - 250.0f, FunctionNode->NodePosY));
			UEdGraphPin* SelfPin = SelfNode ? SelfNode->FindPin(UEdGraphSchema_K2::PN_Self) : nullptr;
			if (SelfPin && TargetGraph->GetSchema()->TryCreateConnection(SelfPin, WorldContextPin))
			{
				SelfNode->PinConnectionListChanged(SelfPin);
				FunctionNode->PinConnectionListChanged(WorldContextPin);
			}
		}
	}

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), FunctionNode->NodeGuid.ToString());
	return CreateSuccessResponse(ResultData);
}


bool FAddBlueprintSelfReferenceAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddBlueprintSelfReferenceAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	UK2Node_Self* SelfNode = FMCPCommonUtils::CreateSelfReferenceNode(TargetGraph, Position);
	if (!SelfNode)
	{
		return CreateErrorResponse(TEXT("Failed to create self node"));
	}

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(SelfNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), SelfNode->NodeGuid.ToString());
	return CreateSuccessResponse(ResultData);
}


bool FAddBlueprintGetSelfComponentReferenceAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString ComponentName;
	if (!GetRequiredString(Params, TEXT("component_name"), ComponentName, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddBlueprintGetSelfComponentReferenceAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString ComponentName = Params->GetStringField(TEXT("component_name"));
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	UK2Node_VariableGet* GetComponentNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_VariableGet>(
		TargetGraph, Position, EK2NewNodeFlags::None,
		[&ComponentName](UK2Node_VariableGet* Node) { Node->VariableReference.SetSelfMember(FName(*ComponentName)); }
	);
	GetComponentNode->ReconstructNode();

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(GetComponentNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), GetComponentNode->NodeGuid.ToString());
	return CreateSuccessResponse(ResultData);
}


bool FAddBlueprintBranchNodeAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddBlueprintBranchNodeAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	UK2Node_IfThenElse* BranchNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_IfThenElse>(
		TargetGraph, Position, EK2NewNodeFlags::None
	);

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(BranchNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), BranchNode->NodeGuid.ToString());
	return CreateSuccessResponse(ResultData);
}


bool FAddArrayGetNodeAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddArrayGetNodeAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	// Wildcard pins; the element type is propagated when TargetArray is connected.
	UK2Node_GetArrayItem* GetNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_GetArrayItem>(
		TargetGraph, GetNodePosition(Params), EK2NewNodeFlags::None
	);

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(GetNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), GetNode->NodeGuid.ToString());
	ResultData->SetStringField(TEXT("array_pin"), TEXT("TargetArray"));
	ResultData->SetStringField(TEXT("index_pin"), TEXT("Dimension"));
	ResultData->SetStringField(TEXT("output_pin"), TEXT("Output"));
	return CreateSuccessResponse(ResultData);
}


bool FAddBlueprintCastNodeAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString TargetClass;
	if (!GetRequiredString(Params, TEXT("target_class"), TargetClass, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddBlueprintCastNodeAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString TargetClassName = Params->GetStringField(TEXT("target_class"));
	bool bPureCast = GetOptionalBool(Params, TEXT("pure_cast"), false);
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	// Find the target class
	UClass* TargetClass = nullptr;

	// Check if it's a content path
	if (TargetClassName.StartsWith(TEXT("/Game/")))
	{
		FString BPPath = TargetClassName;
		if (!BPPath.EndsWith(TEXT("_C")))
		{
			BPPath += TEXT("_C");
		}
		TargetClass = LoadClass<UObject>(nullptr, *BPPath);
		if (!TargetClass)
		{
			TargetClass = LoadClass<UObject>(nullptr, *TargetClassName);
		}
	}

	// Try to find as a blueprint name
	if (!TargetClass)
	{
		UBlueprint* TargetBP = FMCPCommonUtils::FindBlueprint(TargetClassName);
		if (TargetBP && TargetBP->GeneratedClass)
		{
			TargetClass = TargetBP->GeneratedClass;
		}
	}

	// Try engine classes
	if (!TargetClass)
	{
		static const FString ModulePaths[] = {
			TEXT("/Script/Engine"),
			TEXT("/Script/CoreUObject"),
		};
		for (const FString& ModulePath : ModulePaths)
		{
			FString FullPath = FString::Printf(TEXT("%s.%s"), *ModulePath, *TargetClassName);
			TargetClass = LoadClass<UObject>(nullptr, *FullPath);
			if (TargetClass) break;
		}
	}

	if (!TargetClass)
	{
		return CreateErrorResponse(FString::Printf(TEXT("Target class not found: %s"), *TargetClassName));
	}

	UK2Node_DynamicCast* CastNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_DynamicCast>(
		TargetGraph, Position, EK2NewNodeFlags::None,
		[TargetClass, bPureCast](UK2Node_DynamicCast* Node) {
			Node->TargetType = TargetClass;
			Node->SetPurity(bPureCast);
		}
	);

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(CastNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), CastNode->NodeGuid.ToString());
	ResultData->SetStringField(TEXT("target_class"), TargetClass->GetName());
	ResultData->SetBoolField(TEXT("pure_cast"), bPureCast);
	return CreateSuccessResponse(ResultData);
}


// =============================================================================
// Subsystem Nodes
// =============================================================================

bool FAddBlueprintGetSubsystemNodeAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString SubsystemClass;
	if (!GetRequiredString(Params, TEXT("subsystem_class"), SubsystemClass, OutError)) return false;
	return ValidateBlueprint(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddBlueprintGetSubsystemNodeAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString SubsystemClassName = Params->GetStringField(TEXT("subsystem_class"));
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* EventGraph = FMCPCommonUtils::FindOrCreateEventGraph(Blueprint);

	// Find the subsystem class. Full paths and short names from any loaded module (plugins included) are accepted.
	UClass* FoundClass = nullptr;
	if (SubsystemClassName.StartsWith(TEXT("/Script/")))
	{
		FoundClass = LoadClass<USubsystem>(nullptr, *SubsystemClassName);
	}
	else
	{
		// Try common subsystem class names first
		static const FString ModulePaths[] = {
			TEXT("/Script/EnhancedInput"),
			TEXT("/Script/Engine"),
			TEXT("/Script/GameplayAbilities"),
		};

		for (const FString& ModulePath : ModulePaths)
		{
			FString FullPath = FString::Printf(TEXT("%s.%s"), *ModulePath, *SubsystemClassName);
			FoundClass = LoadClass<USubsystem>(nullptr, *FullPath);
			if (FoundClass) break;
		}

		if (!FoundClass)
		{
			UClass* Candidate = Node_FindLoadedClass(SubsystemClassName);
			if (Candidate && Candidate->IsChildOf(USubsystem::StaticClass()))
			{
				FoundClass = Candidate;
			}
		}
	}

	if (!FoundClass)
	{
		return CreateErrorResponse(FString::Printf(TEXT("Subsystem class not found: %s. Try full path like /Script/EnhancedInput.EnhancedInputLocalPlayerSubsystem"), *SubsystemClassName));
	}

	// Engine subsystems (UEngineSubsystem, e.g. VaRestSubsystem) use K2Node_GetEngineSubsystem.
	// Everything else uses K2Node_GetSubsystemFromPC, which reads the subsystem from a PlayerController.
	// These node classes are not exported from BlueprintGraph on UE4, so they are looked up by name and
	// initialised through their exported base class UK2Node_GetSubsystem.
	const bool bIsEngineSubsystem = FoundClass->IsChildOf(UEngineSubsystem::StaticClass());
	const TCHAR* NodeClassPath = bIsEngineSubsystem
		? TEXT("/Script/BlueprintGraph.K2Node_GetEngineSubsystem")
		: TEXT("/Script/BlueprintGraph.K2Node_GetSubsystemFromPC");
	UClass* SubsystemNodeClass = FindObject<UClass>(nullptr, NodeClassPath);
	if (!SubsystemNodeClass)
	{
		return CreateErrorResponse(FString::Printf(TEXT("%s class not found in this engine version"), NodeClassPath), TEXT("not_found"));
	}

	UK2Node_GetSubsystem* SubsystemNode = Cast<UK2Node_GetSubsystem>(FEdGraphSchemaAction_K2NewNode::CreateNode(
		EventGraph, TArrayView<UEdGraphPin*>(), Position,
		[SubsystemNodeClass](UEdGraph* InGraph) -> UK2Node* { return NewObject<UK2Node>(InGraph, SubsystemNodeClass); },
		[FoundClass](UK2Node* Node) { CastChecked<UK2Node_GetSubsystem>(Node)->Initialize(FoundClass); },
		EK2NewNodeFlags::None
	));
	if (!SubsystemNode)
	{
		return CreateErrorResponse(TEXT("Failed to create subsystem node"), TEXT("execution_failed"));
	}

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(SubsystemNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), SubsystemNode->NodeGuid.ToString());
	ResultData->SetStringField(TEXT("subsystem_class"), FoundClass->GetName());
	return CreateSuccessResponse(ResultData);
}


// ============================================================================
// Blueprint Function Graph
// ============================================================================

namespace
{
	struct FFunctionParamSpec
	{
		FName Name;
		FEdGraphPinType Type;
	};

	/** Enum pin (byte pin whose sub-category object is the enum). */
	bool SetEnumPinType(const FString& NameOrPath, FEdGraphPinType& OutType)
	{
		UEnum* Enum = FMCPInspectionUtils::FindEnum(NameOrPath);
		if (!Enum) return false;
		OutType.PinCategory = UEdGraphSchema_K2::PC_Byte;
		OutType.PinSubCategoryObject = Enum;
		return true;
	}

	bool SetStructPinType(const FString& NameOrPath, FEdGraphPinType& OutType)
	{
		UScriptStruct* Struct = FMCPInspectionUtils::FindStruct(NameOrPath);
		if (!Struct) return false;
		OutType.PinCategory = UEdGraphSchema_K2::PC_Struct;
		OutType.PinSubCategoryObject = Struct;
		return true;
	}

	/**
	 * Map a parameter type string to a pin type. Primitive names (Float, Boolean, Integer, String, Name, Text,
	 * Vector, Rotator, Transform), `Object` / `Class` (with ClassName, default Object), `Enum` / `Struct` (with
	 * ClassName = enum / struct name), or any class name / Blueprint name / class path (object reference of that
	 * class), User Defined Enum (E_Rarity) or struct (S_Item) / native enum or struct name.
	 */
	bool ParseFunctionPinType(const FString& TypeName, const FString& ClassName, FEdGraphPinType& OutType, FString& OutError)
	{
		auto Is = [&TypeName](const TCHAR* Value) { return TypeName.Equals(Value, ESearchCase::IgnoreCase); };

		if (Is(TEXT("Float")) || Is(TEXT("Double")) || Is(TEXT("Real"))) { MCPCompat::SetRealPinType(OutType); return true; }
		if (Is(TEXT("Boolean")) || Is(TEXT("Bool"))) { OutType.PinCategory = UEdGraphSchema_K2::PC_Boolean; return true; }
		if (Is(TEXT("Integer")) || Is(TEXT("Int"))) { OutType.PinCategory = UEdGraphSchema_K2::PC_Int; return true; }
		if (Is(TEXT("String"))) { OutType.PinCategory = UEdGraphSchema_K2::PC_String; return true; }
		if (Is(TEXT("Name"))) { OutType.PinCategory = UEdGraphSchema_K2::PC_Name; return true; }
		if (Is(TEXT("Text"))) { OutType.PinCategory = UEdGraphSchema_K2::PC_Text; return true; }
		if (Is(TEXT("Vector")))
		{
			OutType.PinCategory = UEdGraphSchema_K2::PC_Struct;
			OutType.PinSubCategoryObject = TBaseStructure<FVector>::Get();
			return true;
		}
		if (Is(TEXT("Rotator")))
		{
			OutType.PinCategory = UEdGraphSchema_K2::PC_Struct;
			OutType.PinSubCategoryObject = TBaseStructure<FRotator>::Get();
			return true;
		}
		if (Is(TEXT("Transform")))
		{
			OutType.PinCategory = UEdGraphSchema_K2::PC_Struct;
			OutType.PinSubCategoryObject = TBaseStructure<FTransform>::Get();
			return true;
		}

		const bool bIsObjectKeyword = Is(TEXT("Object"));
		const bool bIsClassKeyword = Is(TEXT("Class"));

		if (Is(TEXT("Enum")) || Is(TEXT("Struct")))
		{
			const bool bEnum = Is(TEXT("Enum"));
			if (ClassName.IsEmpty())
			{
				OutError = FString::Printf(TEXT("Type '%s' needs a 'class' field with the %s name, e.g. {\"type\": \"%s\", \"class\": \"%s\"}."),
					*TypeName, bEnum ? TEXT("enum") : TEXT("struct"), *TypeName, bEnum ? TEXT("E_Rarity") : TEXT("S_Item"));
				return false;
			}
			if (bEnum ? SetEnumPinType(ClassName, OutType) : SetStructPinType(ClassName, OutType)) return true;
			OutError = FString::Printf(TEXT("%s '%s' not found. Pass a User Defined %s name/path or a native one."),
				bEnum ? TEXT("Enum") : TEXT("Struct"), *ClassName, bEnum ? TEXT("Enum") : TEXT("Struct"));
			return false;
		}

		const FString& ClassToResolve = (bIsObjectKeyword || bIsClassKeyword) ? ClassName : TypeName;

		UClass* Class = nullptr;
		if (ClassToResolve.IsEmpty())
		{
			Class = UObject::StaticClass();
		}
		else
		{
			Class = ResolveOwnerClass(ClassToResolve);
			if (!Class && !bIsObjectKeyword && !bIsClassKeyword)
			{
				// Not a class: try a User Defined / native enum, then struct.
				if (SetEnumPinType(ClassToResolve, OutType) || SetStructPinType(ClassToResolve, OutType)) return true;
			}
			if (!Class)
			{
				OutError = FString::Printf(
					TEXT("Unknown type '%s'. Use Float, Boolean, Integer, String, Name, Text, Vector, Rotator, Transform, ")
					TEXT("Object / Class with a 'class' field, a class / Blueprint name (e.g. Actor, Character), ")
					TEXT("or an enum / struct name (E_Rarity, S_Item; or Enum / Struct with a 'class' field)."),
					*ClassToResolve);
				return false;
			}
		}

		OutType.PinCategory = bIsClassKeyword ? UEdGraphSchema_K2::PC_Class : UEdGraphSchema_K2::PC_Object;
		OutType.PinSubCategoryObject = Class;
		return true;
	}

	/** Parse an `inputs` / `outputs` array of {name, type, class?} objects. */
	bool ParseFunctionParams(const TArray<TSharedPtr<FJsonValue>>* Array, const TCHAR* Kind, TArray<FFunctionParamSpec>& Out, FString& OutError)
	{
		if (!Array) return true;

		for (const TSharedPtr<FJsonValue>& Value : *Array)
		{
			const TSharedPtr<FJsonObject> Obj = Value.IsValid() ? Value->AsObject() : nullptr;
			FString ParamName, ParamType, ClassName;
			if (!Obj || !Obj->TryGetStringField(TEXT("name"), ParamName) || !Obj->TryGetStringField(TEXT("type"), ParamType))
			{
				OutError = FString::Printf(TEXT("Each %s must be an object with 'name' and 'type' fields"), Kind);
				return false;
			}
			if (!Obj->TryGetStringField(TEXT("class"), ClassName))
			{
				Obj->TryGetStringField(TEXT("class_name"), ClassName);
			}

			FFunctionParamSpec Spec;
			Spec.Name = FName(*ParamName);
			FString TypeError;
			if (!ParseFunctionPinType(ParamType, ClassName, Spec.Type, TypeError))
			{
				OutError = FString::Printf(TEXT("%s '%s': %s"), Kind, *ParamName, *TypeError);
				return false;
			}
			Out.Add(Spec);
		}
		return true;
	}
}

bool FCreateBlueprintFunctionAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString FunctionName;
	if (!GetRequiredString(Params, TEXT("function_name"), FunctionName, OutError)) return false;

	// Reject unknown parameter types up front (nothing is created yet)
	TArray<FFunctionParamSpec> Unused;
	if (!ParseFunctionParams(GetOptionalArray(Params, TEXT("inputs")), TEXT("input"), Unused, OutError)) return false;
	if (!ParseFunctionParams(GetOptionalArray(Params, TEXT("outputs")), TEXT("output"), Unused, OutError)) return false;

	return ValidateBlueprint(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FCreateBlueprintFunctionAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString FunctionName = Params->GetStringField(TEXT("function_name"));
	bool bIsPure = GetOptionalBool(Params, TEXT("is_pure"), false);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);

	// Check if function already exists
	for (UEdGraph* Graph : Blueprint->FunctionGraphs)
	{
		if (Graph->GetFName() == FName(*FunctionName))
		{
			// Find entry node
			FString EntryNodeId;
			for (UEdGraphNode* Node : Graph->Nodes)
			{
				UK2Node_FunctionEntry* EntryNode = Cast<UK2Node_FunctionEntry>(Node);
				if (EntryNode)
				{
					EntryNodeId = EntryNode->NodeGuid.ToString();
					break;
				}
			}

			TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
			ResultData->SetBoolField(TEXT("already_exists"), true);
			ResultData->SetStringField(TEXT("function_name"), FunctionName);
			ResultData->SetStringField(TEXT("graph_name"), Graph->GetName());
			ResultData->SetStringField(TEXT("entry_node_id"), EntryNodeId);
			return CreateSuccessResponse(ResultData);
		}
	}

	// Create the function graph
	UEdGraph* NewGraph = FBlueprintEditorUtils::CreateNewGraph(
		Blueprint, FName(*FunctionName),
		UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());

	if (!NewGraph)
	{
		return CreateErrorResponse(TEXT("Failed to create function graph"));
	}

	FBlueprintEditorUtils::AddFunctionGraph<UClass>(Blueprint, NewGraph, true, nullptr);

	const UEdGraphSchema_K2* K2Schema = GetDefault<UEdGraphSchema_K2>();
	K2Schema->CreateDefaultNodesForGraph(*NewGraph);

	// Find entry and result nodes
	UK2Node_FunctionEntry* EntryNode = nullptr;
	UK2Node_FunctionResult* ResultNode = nullptr;
	for (UEdGraphNode* Node : NewGraph->Nodes)
	{
		if (!EntryNode) EntryNode = Cast<UK2Node_FunctionEntry>(Node);
		if (!ResultNode) ResultNode = Cast<UK2Node_FunctionResult>(Node);
	}

	// Add input parameters (types were checked in Validate)
	FString ParamError;
	TArray<FFunctionParamSpec> InputSpecs;
	ParseFunctionParams(GetOptionalArray(Params, TEXT("inputs")), TEXT("input"), InputSpecs, ParamError);
	if (InputSpecs.Num() > 0 && EntryNode)
	{
		for (const FFunctionParamSpec& Spec : InputSpecs)
		{
			EntryNode->CreateUserDefinedPin(Spec.Name, Spec.Type, EGPD_Output);
		}
		EntryNode->ReconstructNode();
	}

	// Add output parameters
	TArray<FFunctionParamSpec> OutputSpecs;
	ParseFunctionParams(GetOptionalArray(Params, TEXT("outputs")), TEXT("output"), OutputSpecs, ParamError);
	if (OutputSpecs.Num() > 0)
	{
		if (!ResultNode)
		{
			ResultNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_FunctionResult>(
				NewGraph, FVector2D(400, 0), EK2NewNodeFlags::None
			);
		}

		for (const FFunctionParamSpec& Spec : OutputSpecs)
		{
			ResultNode->CreateUserDefinedPin(Spec.Name, Spec.Type, EGPD_Input);
		}
		ResultNode->ReconstructNode();
	}

	if (bIsPure && EntryNode)
	{
		K2Schema->AddExtraFunctionFlags(NewGraph, FUNC_BlueprintPure);
	}

	MarkBlueprintModified(Blueprint, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("function_name"), FunctionName);
	ResultData->SetStringField(TEXT("graph_name"), NewGraph->GetName());
	if (EntryNode) ResultData->SetStringField(TEXT("entry_node_id"), EntryNode->NodeGuid.ToString());
	if (ResultNode) ResultData->SetStringField(TEXT("result_node_id"), ResultNode->NodeGuid.ToString());
	return CreateSuccessResponse(ResultData);
}


bool FDeleteBlueprintFunctionAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString FunctionName;
	if (!GetRequiredString(Params, TEXT("function_name"), FunctionName, OutError)) return false;
	return ValidateBlueprint(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FDeleteBlueprintFunctionAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	const FString FunctionName = Params->GetStringField(TEXT("function_name"));
	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);

	UEdGraph* FunctionGraph = nullptr;
	for (UEdGraph* Graph : Blueprint->FunctionGraphs)
	{
		if (Graph && Graph->GetFName() == FName(*FunctionName))
		{
			FunctionGraph = Graph;
			break;
		}
	}

	if (!FunctionGraph)
	{
		TArray<FString> Existing;
		for (UEdGraph* Graph : Blueprint->FunctionGraphs)
		{
			if (Graph) Existing.Add(Graph->GetName());
		}
		return CreateErrorResponse(FString::Printf(
			TEXT("Function '%s' not found in Blueprint '%s'. Existing functions: %s"),
			*FunctionName, *Blueprint->GetName(), *FString::Join(Existing, TEXT(", "))), TEXT("not_found"));
	}

	// Removes the graph and recompiles; call nodes referencing it elsewhere turn into compile errors
	FBlueprintEditorUtils::RemoveGraph(Blueprint, FunctionGraph, EGraphRemoveFlags::Recompile);
	MarkBlueprintModified(Blueprint, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("function_name"), FunctionName);
	ResultData->SetBoolField(TEXT("deleted"), true);
	return CreateSuccessResponse(ResultData);
}


// ============================================================================
// Event Dispatchers
// ============================================================================

bool FAddEventDispatcherAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString DispatcherName;
	if (!GetRequiredString(Params, TEXT("dispatcher_name"), DispatcherName, OutError)) return false;
	return ValidateBlueprint(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddEventDispatcherAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString DispatcherName = Params->GetStringField(TEXT("dispatcher_name"));

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);

	// Add the delegate variable
	FEdGraphPinType DelegateType;
	DelegateType.PinCategory = UEdGraphSchema_K2::PC_MCDelegate;
	FBlueprintEditorUtils::AddMemberVariable(Blueprint, FName(*DispatcherName), DelegateType);

	// Create the delegate signature graph
	FName GraphName = FName(*DispatcherName);
	UEdGraph* SignatureGraph = nullptr;

	for (UEdGraph* Graph : Blueprint->DelegateSignatureGraphs)
	{
		if (Graph->GetFName() == GraphName)
		{
			SignatureGraph = Graph;
			break;
		}
	}

	if (!SignatureGraph)
	{
		SignatureGraph = FBlueprintEditorUtils::CreateNewGraph(Blueprint, GraphName,
			UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());

		if (!SignatureGraph)
		{
			return CreateErrorResponse(TEXT("Failed to create delegate signature graph"));
		}

		SignatureGraph->bEditable = false;

		const UEdGraphSchema_K2* K2Schema = GetDefault<UEdGraphSchema_K2>();
		K2Schema->CreateDefaultNodesForGraph(*SignatureGraph);
		K2Schema->CreateFunctionGraphTerminators(*SignatureGraph, (UClass*)nullptr);
		K2Schema->AddExtraFunctionFlags(SignatureGraph, (FUNC_BlueprintCallable | FUNC_BlueprintEvent | FUNC_Public));
		K2Schema->MarkFunctionEntryAsEditable(SignatureGraph, true);

		Blueprint->DelegateSignatureGraphs.Add(SignatureGraph);
	}

	// Find entry node and add parameters
	UK2Node_FunctionEntry* EntryNode = nullptr;
	for (UEdGraphNode* Node : SignatureGraph->Nodes)
	{
		EntryNode = Cast<UK2Node_FunctionEntry>(Node);
		if (EntryNode) break;
	}

	const TArray<TSharedPtr<FJsonValue>>* ParamsArray = GetOptionalArray(Params, TEXT("parameters"));
	if (EntryNode && ParamsArray)
	{
		for (const TSharedPtr<FJsonValue>& ParamValue : *ParamsArray)
		{
			const TSharedPtr<FJsonObject>& ParamObj = ParamValue->AsObject();
			if (!ParamObj) continue;

			FString ParamName, ParamType;
			if (!ParamObj->TryGetStringField(TEXT("name"), ParamName)) continue;
			if (!ParamObj->TryGetStringField(TEXT("type"), ParamType)) continue;

			FEdGraphPinType PinType;
			if (ParamType == TEXT("Float"))
			{
				PinType.PinCategory = UEdGraphSchema_K2::PC_Float;
			}
			else if (ParamType == TEXT("Boolean"))
			{
				PinType.PinCategory = UEdGraphSchema_K2::PC_Boolean;
			}
			else if (ParamType == TEXT("Integer") || ParamType == TEXT("Int"))
			{
				PinType.PinCategory = UEdGraphSchema_K2::PC_Int;
			}
			else if (ParamType == TEXT("Vector"))
			{
				PinType.PinCategory = UEdGraphSchema_K2::PC_Struct;
				PinType.PinSubCategoryObject = TBaseStructure<FVector>::Get();
			}
			else
			{
				continue;
			}

			EntryNode->CreateUserDefinedPin(FName(*ParamName), PinType, EGPD_Output);
		}
		EntryNode->ReconstructNode();
	}

	MarkBlueprintModified(Blueprint, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("dispatcher_name"), DispatcherName);
	return CreateSuccessResponse(ResultData);
}


bool FCallEventDispatcherAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString DispatcherName;
	if (!GetRequiredString(Params, TEXT("dispatcher_name"), DispatcherName, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FCallEventDispatcherAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString DispatcherName = Params->GetStringField(TEXT("dispatcher_name"));
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* EventGraph = GetTargetGraph(Params, Context);

	// Find the delegate property
	FMulticastDelegateProperty* DelegateProp = FindFProperty<FMulticastDelegateProperty>(
		Blueprint->GeneratedClass, FName(*DispatcherName));
	if (!DelegateProp)
	{
		return CreateErrorResponse(FString::Printf(
			TEXT("Delegate property '%s' not found. Compile the blueprint first."), *DispatcherName));
	}

	// Create CallDelegate node
	UClass* GenClass = Blueprint->GeneratedClass;
	UK2Node_CallDelegate* CallNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_CallDelegate>(
		EventGraph, Position, EK2NewNodeFlags::None,
		[DelegateProp, GenClass](UK2Node_CallDelegate* Node) { Node->SetFromProperty(DelegateProp, false, GenClass); }
	);

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(CallNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), CallNode->NodeGuid.ToString());
	return CreateSuccessResponse(ResultData);
}


bool FBindEventDispatcherAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString DispatcherName;
	if (!GetRequiredString(Params, TEXT("dispatcher_name"), DispatcherName, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FBindEventDispatcherAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString DispatcherName = Params->GetStringField(TEXT("dispatcher_name"));
	FString TargetBlueprintName = GetOptionalString(Params, TEXT("target_blueprint"));
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);

	// Get target blueprint (defaults to self)
	UBlueprint* TargetBlueprint = Blueprint;
	if (!TargetBlueprintName.IsEmpty())
	{
		TargetBlueprint = FMCPCommonUtils::FindBlueprint(TargetBlueprintName);
		if (!TargetBlueprint)
		{
			return CreateErrorResponse(FString::Printf(TEXT("Target blueprint not found: %s"), *TargetBlueprintName));
		}
	}

	UEdGraph* EventGraph = GetTargetGraph(Params, Context);

	// Find the delegate property
	FMulticastDelegateProperty* DelegateProp = FindFProperty<FMulticastDelegateProperty>(
		TargetBlueprint->GeneratedClass, FName(*DispatcherName));
	if (!DelegateProp)
	{
		TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
		ResultData->SetStringField(TEXT("message"), TEXT("Dispatcher not found. Compile the target blueprint first."));
		return CreateErrorResponse(TEXT("Dispatcher not found in compiled class. Compile the target blueprint first."));
	}

	UFunction* SignatureFunc = DelegateProp->SignatureFunction;

	// Create UK2Node_AddDelegate
	UClass* TargetGenClass = TargetBlueprint->GeneratedClass;
	UK2Node_AddDelegate* BindNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_AddDelegate>(
		EventGraph, Position, EK2NewNodeFlags::None,
		[DelegateProp, TargetGenClass](UK2Node_AddDelegate* Node) { Node->SetFromProperty(DelegateProp, false, TargetGenClass); }
	);

	// Create matching Custom Event
	FString EventName = FString::Printf(TEXT("On%s"), *DispatcherName);
	FVector2D EventPosition(Position.X + 300, Position.Y);
	UK2Node_CustomEvent* CustomEventNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_CustomEvent>(
		EventGraph, EventPosition, EK2NewNodeFlags::None,
		[&EventName](UK2Node_CustomEvent* Node) { Node->CustomFunctionName = FName(*EventName); }
	);

	// Add parameters matching dispatcher signature
	if (SignatureFunc)
	{
		for (TFieldIterator<FProperty> PropIt(SignatureFunc); PropIt && (PropIt->PropertyFlags & CPF_Parm); ++PropIt)
		{
			FProperty* Param = *PropIt;
			if (!(Param->PropertyFlags & CPF_ReturnParm))
			{
				FEdGraphPinType PinType;
				const UEdGraphSchema_K2* K2Schema = GetDefault<UEdGraphSchema_K2>();
				if (K2Schema->ConvertPropertyToPinType(Param, PinType))
				{
					TSharedPtr<FUserPinInfo> NewPinInfo = MakeShared<FUserPinInfo>();
					NewPinInfo->PinName = Param->GetFName();
					NewPinInfo->PinType = PinType;
					NewPinInfo->DesiredPinDirection = EGPD_Output;
					CustomEventNode->UserDefinedPins.Add(NewPinInfo);
				}
			}
		}
		CustomEventNode->ReconstructNode();
	}

	// Connect custom event to bind node
	UEdGraphPin* EventDelegatePin = nullptr;
	for (UEdGraphPin* Pin : CustomEventNode->Pins)
	{
		if (Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Delegate && Pin->Direction == EGPD_Output)
		{
			EventDelegatePin = Pin;
			break;
		}
	}

	UEdGraphPin* BindDelegatePin = BindNode->GetDelegatePin();
	if (EventDelegatePin && BindDelegatePin)
	{
		EventDelegatePin->MakeLinkTo(BindDelegatePin);
	}

	// Layout: the bind node first, its matching event to the right of it
	FMCPNodeLayout::PlaceNewNode(BindNode, Context, bNodePositionExplicit);
	CustomEventNode->NodePosX = BindNode->NodePosX + (int32)FMCPNodeLayout::EstimateNodeSize(BindNode).X + 48;
	CustomEventNode->NodePosY = BindNode->NodePosY;
	FMCPNodeLayout::PlaceNewNode(CustomEventNode, Context, true);
	bNodePositionExplicit = true;

	MarkBlueprintModified(Blueprint, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("bind_node_id"), BindNode->NodeGuid.ToString());
	ResultData->SetStringField(TEXT("event_node_id"), CustomEventNode->NodeGuid.ToString());
	ResultData->SetStringField(TEXT("event_name"), EventName);
	return CreateSuccessResponse(ResultData);
}


// ============================================================================
// Spawn Actor Nodes
// ============================================================================

bool FAddSpawnActorFromClassNodeAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString ClassToSpawn;
	if (!GetRequiredString(Params, TEXT("class_to_spawn"), ClassToSpawn, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddSpawnActorFromClassNodeAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString ClassToSpawn = Params->GetStringField(TEXT("class_to_spawn"));
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	// Find the class to spawn
	UClass* SpawnClass = nullptr;

	// First, try to find as a blueprint
	UBlueprint* SpawnBP = FMCPCommonUtils::FindBlueprint(ClassToSpawn);
	if (SpawnBP && SpawnBP->GeneratedClass)
	{
		SpawnClass = SpawnBP->GeneratedClass;
	}

	// Try content path
	if (!SpawnClass && ClassToSpawn.StartsWith(TEXT("/Game/")))
	{
		FString BPPath = ClassToSpawn;
		if (!BPPath.EndsWith(TEXT("_C")))
		{
			BPPath += TEXT("_C");
		}
		SpawnClass = LoadClass<AActor>(nullptr, *BPPath);
		if (!SpawnClass)
		{
			SpawnClass = LoadClass<AActor>(nullptr, *ClassToSpawn);
		}
	}

	// Try engine classes
	if (!SpawnClass)
	{
		static const FString ModulePaths[] = {
			TEXT("/Script/Engine"),
			TEXT("/Script/CoreUObject")
		};
		for (const FString& ModulePath : ModulePaths)
		{
			FString FullPath = FString::Printf(TEXT("%s.%s"), *ModulePath, *ClassToSpawn);
			SpawnClass = LoadClass<AActor>(nullptr, *FullPath);
			if (SpawnClass) break;
		}
	}

	if (!SpawnClass)
	{
		return CreateErrorResponse(FString::Printf(TEXT("Class to spawn not found: %s"), *ClassToSpawn));
	}

	// Pre-allocate pins in lambda so PostPlacedNewNode() doesn't crash.
	// UE's SpawnNode calls PostPlacedNewNode BEFORE AllocateDefaultPins, but
	// UK2Node_SpawnActorFromClass::PostPlacedNewNode uses FindPinChecked which
	// crashes if pins don't exist. This is an Epic bug we work around here.
	UK2Node_SpawnActorFromClass* SpawnNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_SpawnActorFromClass>(
		TargetGraph, Position, EK2NewNodeFlags::None,
		[](UK2Node_SpawnActorFromClass* Node)
		{
			Node->AllocateDefaultPins();
		}
	);

	// Set the class to spawn via the class pin
	UEdGraphPin* ClassPin = SpawnNode->GetClassPin();
	if (ClassPin)
	{
		const UEdGraphSchema_K2* K2Schema = Cast<const UEdGraphSchema_K2>(TargetGraph->GetSchema());
		if (K2Schema)
		{
			K2Schema->TrySetDefaultObject(*ClassPin, SpawnClass);
		}
	}
	SpawnNode->ReconstructNode();

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(SpawnNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), SpawnNode->NodeGuid.ToString());
	ResultData->SetStringField(TEXT("class_to_spawn"), SpawnClass->GetName());
	return CreateSuccessResponse(ResultData);
}


bool FCallBlueprintFunctionAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString TargetBlueprint, FunctionName;
	if (!GetRequiredString(Params, TEXT("target_blueprint"), TargetBlueprint, OutError)) return false;
	if (!GetRequiredString(Params, TEXT("function_name"), FunctionName, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FCallBlueprintFunctionAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString TargetBlueprintName = Params->GetStringField(TEXT("target_blueprint"));
	FString FunctionName = Params->GetStringField(TEXT("function_name"));
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	// Find the target blueprint
	UBlueprint* TargetBlueprint = FMCPCommonUtils::FindBlueprint(TargetBlueprintName);
	if (!TargetBlueprint)
	{
		return CreateErrorResponse(FString::Printf(TEXT("Target blueprint not found: %s"), *TargetBlueprintName));
	}

	// Ensure target is compiled
	if (!TargetBlueprint->GeneratedClass)
	{
		return CreateErrorResponse(FString::Printf(TEXT("Target blueprint not compiled: %s"), *TargetBlueprintName));
	}

	// Find the function
	UFunction* Function = TargetBlueprint->GeneratedClass->FindFunctionByName(*FunctionName);
	if (!Function)
	{
		// Check if graph exists
		bool bFoundGraph = false;
		for (UEdGraph* Graph : TargetBlueprint->FunctionGraphs)
		{
			if (Graph && Graph->GetFName() == FName(*FunctionName))
			{
				bFoundGraph = true;
				break;
			}
		}

		if (bFoundGraph)
		{
			return CreateErrorResponse(FString::Printf(
				TEXT("Function '%s' exists but is not compiled. Compile '%s' first."),
				*FunctionName, *TargetBlueprintName));
		}
		else
		{
			// List available functions
			TArray<FString> AvailableFunctions;
			for (TFieldIterator<UFunction> FuncIt(TargetBlueprint->GeneratedClass); FuncIt; ++FuncIt)
			{
				if ((*FuncIt)->HasAnyFunctionFlags(FUNC_BlueprintCallable))
				{
					AvailableFunctions.Add((*FuncIt)->GetName());
				}
			}
			FString AvailableStr = FString::Join(AvailableFunctions, TEXT(", "));
			return CreateErrorResponse(FString::Printf(
				TEXT("Function '%s' not found in '%s'. Available: %s"),
				*FunctionName, *TargetBlueprintName, *AvailableStr));
		}
	}

	UClass* TargetGenClass = TargetBlueprint->GeneratedClass;
	UK2Node_CallFunction* FunctionNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_CallFunction>(
		TargetGraph, Position, EK2NewNodeFlags::None,
		[Function, TargetGenClass](UK2Node_CallFunction* Node) {
			Node->FunctionReference.SetExternalMember(Function->GetFName(), TargetGenClass);
		}
	);

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(FunctionNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), FunctionNode->NodeGuid.ToString());
	ResultData->SetStringField(TEXT("function_name"), FunctionName);
	ResultData->SetStringField(TEXT("target_blueprint"), TargetBlueprintName);
	return CreateSuccessResponse(ResultData);
}


// ============================================================================
// External Object Property Nodes
// ============================================================================

bool FSetObjectPropertyAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString PropertyName, OwnerClass;
	if (!GetRequiredString(Params, TEXT("property_name"), PropertyName, OutError)) return false;
	if (!GetRequiredString(Params, TEXT("owner_class"), OwnerClass, OutError)) return false;
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FSetObjectPropertyAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString PropertyName = Params->GetStringField(TEXT("property_name"));
	FString OwnerClassName = Params->GetStringField(TEXT("owner_class"));
	FVector2D Position = GetNodePosition(Params);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	// Find the owner class - try /Script/Engine first (most common), then blueprint
	UClass* OwnerClass = LoadClass<UObject>(nullptr, *FString::Printf(TEXT("/Script/Engine.%s"), *OwnerClassName));
	if (!OwnerClass)
	{
		UBlueprint* OwnerBP = FMCPCommonUtils::FindBlueprint(OwnerClassName);
		if (OwnerBP) OwnerClass = OwnerBP->GeneratedClass;
	}

	if (!OwnerClass)
	{
		return CreateErrorResponse(FString::Printf(TEXT("Class not found: %s"), *OwnerClassName));
	}

	// Verify property exists
	FProperty* Property = OwnerClass->FindPropertyByName(FName(*PropertyName));
	if (!Property)
	{
		return CreateErrorResponse(FString::Printf(TEXT("Property '%s' not found on '%s'"), *PropertyName, *OwnerClassName));
	}

	// Create Set node with external member reference
	UK2Node_VariableSet* VarSetNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_VariableSet>(
		TargetGraph, Position, EK2NewNodeFlags::None,
		[&PropertyName, OwnerClass](UK2Node_VariableSet* Node) {
			Node->VariableReference.SetExternalMember(FName(*PropertyName), OwnerClass);
		}
	);
	VarSetNode->ReconstructNode();

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(VarSetNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), VarSetNode->NodeGuid.ToString());
	ResultData->SetStringField(TEXT("property_name"), PropertyName);
	ResultData->SetStringField(TEXT("owner_class"), OwnerClass->GetName());
	return CreateSuccessResponse(ResultData);
}


// ============================================================================
// Macro Instance Nodes
// ============================================================================

UEdGraph* FAddMacroInstanceNodeAction::FindMacroGraph(const FString& MacroName) const
{
	UBlueprint* MacroBP = LoadObject<UBlueprint>(nullptr,
		TEXT("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros"));
	if (!MacroBP) return nullptr;

	for (UEdGraph* Graph : MacroBP->MacroGraphs)
	{
		if (Graph && Graph->GetFName().ToString().Equals(MacroName, ESearchCase::IgnoreCase))
			return Graph;
	}
	return nullptr;
}

bool FAddMacroInstanceNodeAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	FString MacroName;
	if (!GetRequiredString(Params, TEXT("macro_name"), MacroName, OutError)) return false;
	if (!FindMacroGraph(MacroName))
	{
		OutError = FString::Printf(TEXT("Macro '%s' not found in StandardMacros"), *MacroName);
		return false;
	}
	return ValidateGraph(Params, Context, OutError);
}

TSharedPtr<FJsonObject> FAddMacroInstanceNodeAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString MacroName = Params->GetStringField(TEXT("macro_name"));
	UEdGraph* MacroGraph = FindMacroGraph(MacroName);

	UBlueprint* Blueprint = GetTargetBlueprint(Params, Context);
	UEdGraph* TargetGraph = GetTargetGraph(Params, Context);

	UK2Node_MacroInstance* MacroNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_MacroInstance>(
		TargetGraph, GetNodePosition(Params), EK2NewNodeFlags::None,
		[MacroGraph](UK2Node_MacroInstance* Node) { Node->SetMacroGraph(MacroGraph); }
	);

	MarkBlueprintModified(Blueprint, Context);
	RegisterCreatedNode(MacroNode, Context);

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("node_id"), MacroNode->NodeGuid.ToString());
	return CreateSuccessResponse(ResultData);
}
