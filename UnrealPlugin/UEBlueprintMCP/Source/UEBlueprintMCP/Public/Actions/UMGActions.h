// Copyright (c) 2025 zolnoor. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Actions/EditorAction.h"

class UWidgetBlueprint;

/** Resolve a Widget Blueprint by name or path (/Game/UI, /Game/Widgets, /Game, or a full /Game/... path). */
UEBLUEPRINTMCP_API UWidgetBlueprint* FindWidgetBlueprintByName(const FString& BlueprintName);

class UPanelWidget;
class UPanelSlot;

UPanelWidget* ResolveParentPanel(UWidgetBlueprint* WidgetBlueprint, const FString& ParentName, FString& OutError);
void ApplyCanvasSlotLayout(UPanelSlot* Slot, const TSharedPtr<FJsonObject>& Params);
void CompileAndSaveWidgetBlueprint(UWidgetBlueprint* WidgetBlueprint);

/**
 * Create a UMG Widget Blueprint
 */
class UEBLUEPRINTMCP_API FCreateUMGWidgetBlueprintAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("CreateUMGWidgetBlueprint"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};

/**
 * Add a Text Block to a Widget Blueprint
 */
class UEBLUEPRINTMCP_API FAddTextBlockToWidgetAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("AddTextBlockToWidget"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};

/**
 * Add an Editable Text Box (text input) to a Widget Blueprint (optionally inside a given panel)
 */
class UEBLUEPRINTMCP_API FAddEditableTextBoxToWidgetAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("AddEditableTextBoxToWidget"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};

/**
 * Add a Button to a Widget Blueprint
 */
class UEBLUEPRINTMCP_API FAddButtonToWidgetAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("AddButtonToWidget"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};

/**
 * Add an Image to a Widget Blueprint (optionally inside a given panel)
 */
class UEBLUEPRINTMCP_API FAddImageToWidgetAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("AddImageToWidget"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};

/**
 * Duplicate a leaf widget inside a Widget Blueprint (copies properties and slot settings)
 */
class UEBLUEPRINTMCP_API FDuplicateWidgetAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("DuplicateWidget"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};

/**
 * Rename a widget inside a Widget Blueprint (FName and designer display label)
 */
class UEBLUEPRINTMCP_API FRenameWidgetAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("RenameWidget"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};

/**
 * Remove a widget (and its children) from a Widget Blueprint
 */
class UEBLUEPRINTMCP_API FRemoveWidgetAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("RemoveWidget"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};

/**
 * Bind a widget event to a function
 */
class UEBLUEPRINTMCP_API FBindWidgetEventAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("BindWidgetEvent"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};

/**
 * Add widget to viewport (returns class path for Blueprint use)
 */
class UEBLUEPRINTMCP_API FAddWidgetToViewportAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("AddWidgetToViewport"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};

/**
 * Bind a widget property (Text, Visibility, ColorAndOpacity...) using the Designer binding mechanism:
 * to a pure function, or directly to a Widget Blueprint variable (source_property).
 * Implemented in UMGBindingActions.cpp.
 */
class UEBLUEPRINTMCP_API FSetTextBlockBindingAction : public FEditorAction
{
public:
	virtual FString GetActionName() const override { return TEXT("SetTextBlockBinding"); }

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;
};
