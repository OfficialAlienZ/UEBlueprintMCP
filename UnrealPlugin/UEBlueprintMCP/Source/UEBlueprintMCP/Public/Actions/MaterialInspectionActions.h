// Copyright (c) 2025 zolnoor. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Actions/MaterialActions.h"

/**
 * FGetMaterialGraphAction
 *
 * Read-only export of a Material's node graph: every expression with its full UPROPERTY dump,
 * every expression-to-expression connection, and every connection to a material output pin.
 * Counterpart of the material add/connect/set commands, which can only write.
 *
 * Parameters:
 *   - material_name (optional): Material to read. Omitted = the current material in context
 *
 * Returns:
 *   - material, path, expression_count
 *   - expressions[]: name, node_name (only for expressions created in this editor session),
 *       class, position [x, y], properties (all UPROPERTYs)
 *   - connections[]: from, from_node, output_index, to, to_node, input, input_index
 *   - material_outputs[]: property (BaseColor, Metallic, ...), from, from_node, output_index
 */
class UEBLUEPRINTMCP_API FGetMaterialGraphAction : public FMaterialAction
{
public:
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual FString GetActionName() const override { return TEXT("get_material_graph"); }
	virtual bool RequiresSave() const override { return false; }
};
