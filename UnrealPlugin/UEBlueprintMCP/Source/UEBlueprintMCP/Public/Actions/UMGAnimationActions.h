// Copyright (c) 2025 zolnoor. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Actions/EditorAction.h"

/**
 * Create a Widget Blueprint animation with float property tracks and keyframes
 */
class UEBLUEPRINTMCP_API FCreateWidgetAnimationAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("CreateWidgetAnimation"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};
