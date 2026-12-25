// Copyright (c) 2025 zolnoor. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Actions/EditorAction.h"

/**
 * Give every literal TextBlock in a Widget Blueprint a localization namespace and key,
 * so the text can be gathered, exported and translated.
 */
class UEBLUEPRINTMCP_API FLocalizeWidgetTextAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("LocalizeWidgetText"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};
