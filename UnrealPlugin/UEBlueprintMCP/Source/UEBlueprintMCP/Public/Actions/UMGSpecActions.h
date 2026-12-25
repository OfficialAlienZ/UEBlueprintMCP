// Copyright (c) 2025 zolnoor. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Actions/EditorAction.h"

/**
 * Build a widget subtree from a declarative spec (ordered list of widgets with parent, type and style).
 * All-or-nothing: the whole spec is validated before any widget is created.
 */
class UEBLUEPRINTMCP_API FBuildWidgetFromSpecAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("BuildWidgetFromSpec"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};
