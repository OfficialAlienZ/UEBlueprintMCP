// Copyright (c) 2025 zolnoor. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Actions/EditorAction.h"

/**
 * Report overlapping sibling widgets in Canvas Panels (read-only)
 */
class UEBLUEPRINTMCP_API FCheckWidgetOverlapAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("CheckWidgetOverlap"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};

/**
 * Move a widget (keeping its children) into another panel of the same Widget Blueprint
 */
class UEBLUEPRINTMCP_API FReparentWidgetAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("ReparentWidget"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};

/**
 * Change the child order of a widget among its siblings (index, or before/after a sibling)
 */
class UEBLUEPRINTMCP_API FReorderWidgetChildrenAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("ReorderWidgetChildren"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};

/**
 * Set position and/or size of several Canvas Panel children in one call (all-or-nothing validation)
 */
class UEBLUEPRINTMCP_API FApplyWidgetLayoutAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("ApplyWidgetLayout"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};
