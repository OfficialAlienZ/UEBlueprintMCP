// Copyright (c) 2025 zolnoor. All rights reserved.

#include "Actions/MaterialInspectionActions.h"
#include "MCPCompat.h"
#include "MCPContext.h"
#include "MCPInspectionUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "UObject/UnrealType.h"

namespace
{
	/** Property with the given name on a struct or on one of its base structs. */
	FProperty* MatGraph_FindProperty(const UStruct* Struct, const TCHAR* Name)
	{
		for (TFieldIterator<FProperty> It(Struct); It; ++It)
		{
			if (It->GetFName() == FName(Name))
			{
				return *It;
			}
		}
		return nullptr;
	}

	/** Material output pins (FMaterialInput and its typed variants) hold an Expression and an OutputIndex. */
	bool MatGraph_IsMaterialInputStruct(const UStruct* Struct)
	{
		FProperty* ExprProp = MatGraph_FindProperty(Struct, TEXT("Expression"));
		FProperty* OutProp = MatGraph_FindProperty(Struct, TEXT("OutputIndex"));
		return ExprProp && OutProp && ExprProp->IsA<FObjectProperty>() && OutProp->IsA<FIntProperty>();
	}
}

bool FGetMaterialGraphAction::Validate(const TSharedPtr<FJsonObject>&, FMCPEditorContext&, FString&)
{
	return true;
}

TSharedPtr<FJsonObject> FGetMaterialGraphAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	FString Error;
	UMaterial* Material = GetMaterialByNameOrCurrent(Params, Context, Error);
	if (!Material)
	{
		return CreateErrorResponse(Error, TEXT("material_not_found"));
	}

	// Node names live only in the editor context (not in the asset), so map them back to expressions.
	TMap<const UMaterialExpression*, FString> NodeNames;
	for (const TPair<FString, TWeakObjectPtr<UMaterialExpression>>& Pair : Context.MaterialNodeMap)
	{
		if (const UMaterialExpression* Expr = Pair.Value.Get())
		{
			NodeNames.Add(Expr, Pair.Key);
		}
	}

	TArray<TSharedPtr<FJsonValue>> ExpressionValues;
	TArray<TSharedPtr<FJsonValue>> ConnectionValues;

	for (UMaterialExpression* Expr : MCPCompat::GetMaterialExpressions(Material))
	{
		if (!Expr)
		{
			continue;
		}

		const FString* NodeName = NodeNames.Find(Expr);

		TSharedPtr<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetStringField(TEXT("name"), Expr->GetName());
		if (NodeName)
		{
			Entry->SetStringField(TEXT("node_name"), *NodeName);
		}
		Entry->SetStringField(TEXT("class"), Expr->GetClass()->GetName());

		TArray<TSharedPtr<FJsonValue>> Position;
		Position.Add(MakeShared<FJsonValueNumber>(Expr->MaterialExpressionEditorX));
		Position.Add(MakeShared<FJsonValueNumber>(Expr->MaterialExpressionEditorY));
		Entry->SetArrayField(TEXT("position"), Position);

		Entry->SetObjectField(TEXT("properties"),
			FMCPInspectionUtils::ExportAllProperties(Expr, TArray<FString>(), false));
		ExpressionValues.Add(MakeShared<FJsonValueObject>(Entry));

		const TArray<FExpressionInput*> Inputs = Expr->GetInputs();
		for (int32 InputIndex = 0; InputIndex < Inputs.Num(); ++InputIndex)
		{
			const FExpressionInput* Input = Inputs[InputIndex];
			if (!Input || !Input->Expression)
			{
				continue;
			}

			const UMaterialExpression* Source = Input->Expression;
			TSharedPtr<FJsonObject> Connection = MakeShared<FJsonObject>();
			Connection->SetStringField(TEXT("from"), Source->GetName());
			if (const FString* SourceNode = NodeNames.Find(Source))
			{
				Connection->SetStringField(TEXT("from_node"), *SourceNode);
			}
			Connection->SetNumberField(TEXT("output_index"), Input->OutputIndex);
			Connection->SetStringField(TEXT("to"), Expr->GetName());
			if (NodeName)
			{
				Connection->SetStringField(TEXT("to_node"), *NodeName);
			}
			Connection->SetStringField(TEXT("input"), Expr->GetInputName(InputIndex).ToString());
			Connection->SetNumberField(TEXT("input_index"), InputIndex);
			ConnectionValues.Add(MakeShared<FJsonValueObject>(Connection));
		}
	}

	TArray<TSharedPtr<FJsonValue>> OutputValues;
	UObject* Owner = MCPCompat::GetMaterialInputs(Material);
	for (TFieldIterator<FProperty> It(Owner->GetClass()); It; ++It)
	{
		FStructProperty* StructProp = CastField<FStructProperty>(*It);
		if (!StructProp || !MatGraph_IsMaterialInputStruct(StructProp->Struct))
		{
			continue;
		}

		void* PinData = StructProp->ContainerPtrToValuePtr<void>(Owner);
		UMaterialExpression* Source = *MatGraph_FindProperty(StructProp->Struct, TEXT("Expression"))
			->ContainerPtrToValuePtr<UMaterialExpression*>(PinData);
		if (!Source)
		{
			continue;
		}
		const int32 OutputIndex = *MatGraph_FindProperty(StructProp->Struct, TEXT("OutputIndex"))
			->ContainerPtrToValuePtr<int32>(PinData);

		TSharedPtr<FJsonObject> Output = MakeShared<FJsonObject>();
		Output->SetStringField(TEXT("property"), StructProp->GetName());
		Output->SetStringField(TEXT("from"), Source->GetName());
		if (const FString* SourceNode = NodeNames.Find(Source))
		{
			Output->SetStringField(TEXT("from_node"), *SourceNode);
		}
		Output->SetNumberField(TEXT("output_index"), OutputIndex);
		OutputValues.Add(MakeShared<FJsonValueObject>(Output));
	}

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("material"), Material->GetName());
	Result->SetStringField(TEXT("path"), Material->GetPathName());
	Result->SetNumberField(TEXT("expression_count"), ExpressionValues.Num());
	Result->SetArrayField(TEXT("expressions"), ExpressionValues);
	Result->SetArrayField(TEXT("connections"), ConnectionValues);
	Result->SetArrayField(TEXT("material_outputs"), OutputValues);
	return CreateSuccessResponse(Result);
}
