// Copyright (c) 2025 zolnoor. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Actions/EditorAction.h"

/**
 * Embed another Widget Blueprint (user widget) as a child of a Widget Blueprint's widget tree
 */
class UEBLUEPRINTMCP_API FAddUserWidgetToWidgetAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("AddUserWidgetToWidget"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};

/**
 * Add a Create Widget node for a Widget Blueprint class, optionally chained into a Set node for a variable
 */
class UEBLUEPRINTMCP_API FAddCreateWidgetNodeAction : public FBlueprintNodeAction
{
public:
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual FString GetActionName() const override { return TEXT("add_create_widget_node"); }
};
