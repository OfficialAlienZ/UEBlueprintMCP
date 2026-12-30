// Copyright (c) 2025 zolnoor. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "EditorAction.h"

/**
 * FEditUserStructMembersAction
 *
 * Edit the members of an existing User Defined Struct (e.g. the row struct of a Data Table, S_Item).
 *
 * Parameters:
 *   - struct_name: User Defined Struct, short name (S_Item) or path (/Game/Data/S_Item)
 *   - operations: Applied in order. Each item has an "op" and these fields:
 *       add:         name, type, default_value (optional)   appends a member
 *       rename:      member, name                           renames a member
 *       remove:      member                                 deletes a member
 *       set_type:    member, type                           changes the type (clears the default)
 *       set_default: member, default_value                  sets the default ("" resets it)
 *     Member names are case-insensitive. Types are the same as create_data_table (Boolean, Integer, Int64,
 *     Float, String, Name, Text, Vector, Vector2D, Rotator, Transform, enum or struct name; "Array of X" or
 *     "X[]" for arrays).
 *
 * Every operation is checked against a copy of the member list before anything changes. The struct is
 * compiled once at the end. If an operation is refused while applying, the list stops there: the error
 * reports how many operations were applied, and the struct is still compiled.
 */
class UEBLUEPRINTMCP_API FEditUserStructMembersAction : public FEditorAction
{
public:
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual FString GetActionName() const override { return TEXT("edit_user_struct_members"); }
};
