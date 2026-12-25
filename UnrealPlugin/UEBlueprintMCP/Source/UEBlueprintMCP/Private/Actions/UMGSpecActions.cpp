// Copyright (c) 2025 zolnoor. All rights reserved.

#include "Actions/UMGSpecActions.h"
#include "Actions/UMGActions.h"
#include "MCPCommonUtils.h"
#include "EditorAssetLibrary.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelWidget.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"

namespace
{
	const int32 Spec_MaxWidgets = 200;
	const TCHAR* Spec_SupportedTypes = TEXT("VerticalBox, HorizontalBox, Overlay, CanvasPanel, Border, Button, TextBlock, Image");

	enum class ESpecKind : uint8
	{
		VerticalBox,
		HorizontalBox,
		Overlay,
		Canvas,
		Border,
		Button,
		TextBlock,
		Image
	};

	struct Spec_State
	{
		UWidgetTree* Tree = nullptr;
		/** Kinds of nodes declared earlier in this spec, keyed by name */
		TMap<FString, ESpecKind> SpecKinds;
		/** Names claimed by the spec (widgets and Button labels) */
		TSet<FString> Reserved;
		/** Border/Button containers whose single child slot is taken */
		TSet<FString> FullContainers;
	};

	bool Spec_ParseKind(const FString& TypeName, ESpecKind& Out)
	{
		if (TypeName == TEXT("VerticalBox")) { Out = ESpecKind::VerticalBox; return true; }
		if (TypeName == TEXT("HorizontalBox")) { Out = ESpecKind::HorizontalBox; return true; }
		if (TypeName == TEXT("Overlay")) { Out = ESpecKind::Overlay; return true; }
		if (TypeName == TEXT("CanvasPanel")) { Out = ESpecKind::Canvas; return true; }
		if (TypeName == TEXT("Border")) { Out = ESpecKind::Border; return true; }
		if (TypeName == TEXT("Button")) { Out = ESpecKind::Button; return true; }
		if (TypeName == TEXT("TextBlock")) { Out = ESpecKind::TextBlock; return true; }
		if (TypeName == TEXT("Image")) { Out = ESpecKind::Image; return true; }
		return false;
	}

	bool Spec_KindOfExisting(const UWidget* Widget, ESpecKind& Out)
	{
		if (Widget->IsA<UVerticalBox>()) { Out = ESpecKind::VerticalBox; return true; }
		if (Widget->IsA<UHorizontalBox>()) { Out = ESpecKind::HorizontalBox; return true; }
		if (Widget->IsA<UOverlay>()) { Out = ESpecKind::Overlay; return true; }
		if (Widget->IsA<UCanvasPanel>()) { Out = ESpecKind::Canvas; return true; }
		if (Widget->IsA<UBorder>()) { Out = ESpecKind::Border; return true; }
		if (Widget->IsA<UButton>()) { Out = ESpecKind::Button; return true; }
		return false;
	}

	bool Spec_IsSingleChild(ESpecKind Kind)
	{
		return Kind == ESpecKind::Border || Kind == ESpecKind::Button;
	}

	bool Spec_IsBoxOrOverlay(ESpecKind Kind)
	{
		return Kind == ESpecKind::VerticalBox || Kind == ESpecKind::HorizontalBox || Kind == ESpecKind::Overlay;
	}

	bool Spec_IsLeaf(ESpecKind Kind)
	{
		return Kind == ESpecKind::TextBlock || Kind == ESpecKind::Image;
	}

	bool Spec_JsonNumber(const TSharedPtr<FJsonValue>& Value, double& Out)
	{
		return Value.IsValid() && Value->TryGetNumber(Out);
	}

	bool Spec_ReadVector2(const TSharedPtr<FJsonObject>& Node, const TCHAR* Field, FVector2D& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		double X = 0.0, Y = 0.0;
		if (!Node->TryGetArrayField(Field, Arr) || Arr->Num() != 2
			|| !Spec_JsonNumber((*Arr)[0], X) || !Spec_JsonNumber((*Arr)[1], Y))
		{
			return false;
		}
		Out = FVector2D((float)X, (float)Y);
		return true;
	}

	bool Spec_ReadColor(const TSharedPtr<FJsonObject>& Node, FLinearColor& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!Node->TryGetArrayField(TEXT("color"), Arr) || (Arr->Num() != 3 && Arr->Num() != 4))
		{
			return false;
		}
		float Channels[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
		for (int32 i = 0; i < Arr->Num(); ++i)
		{
			double Number = 0.0;
			if (!Spec_JsonNumber((*Arr)[i], Number))
			{
				return false;
			}
			Channels[i] = (float)Number;
		}
		Out = FLinearColor(Channels[0], Channels[1], Channels[2], Channels[3]);
		return true;
	}

	/** Number (uniform) or [left, top, right, bottom] */
	bool Spec_ReadMargin(const TSharedPtr<FJsonObject>& Node, const TCHAR* Field, FMargin& Out)
	{
		double Uniform = 0.0;
		if (Node->TryGetNumberField(Field, Uniform))
		{
			Out = FMargin((float)Uniform);
			return true;
		}
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!Node->TryGetArrayField(Field, Arr) || Arr->Num() != 4)
		{
			return false;
		}
		double V[4] = { 0.0, 0.0, 0.0, 0.0 };
		for (int32 i = 0; i < 4; ++i)
		{
			if (!Spec_JsonNumber((*Arr)[i], V[i]))
			{
				return false;
			}
		}
		Out = FMargin((float)V[0], (float)V[1], (float)V[2], (float)V[3]);
		return true;
	}

	bool Spec_ParseHAlign(const TSharedPtr<FJsonObject>& Node, EHorizontalAlignment& Out)
	{
		FString Value;
		if (!Node->TryGetStringField(TEXT("horizontal_align"), Value))
		{
			return false;
		}
		if (Value == TEXT("fill")) { Out = HAlign_Fill; return true; }
		if (Value == TEXT("left")) { Out = HAlign_Left; return true; }
		if (Value == TEXT("center")) { Out = HAlign_Center; return true; }
		if (Value == TEXT("right")) { Out = HAlign_Right; return true; }
		return false;
	}

	bool Spec_ParseVAlign(const TSharedPtr<FJsonObject>& Node, EVerticalAlignment& Out)
	{
		FString Value;
		if (!Node->TryGetStringField(TEXT("vertical_align"), Value))
		{
			return false;
		}
		if (Value == TEXT("fill")) { Out = VAlign_Fill; return true; }
		if (Value == TEXT("top")) { Out = VAlign_Top; return true; }
		if (Value == TEXT("center")) { Out = VAlign_Center; return true; }
		if (Value == TEXT("bottom")) { Out = VAlign_Bottom; return true; }
		return false;
	}

	bool Spec_ParseJustify(const TSharedPtr<FJsonObject>& Node, ETextJustify::Type& Out)
	{
		FString Value;
		if (!Node->TryGetStringField(TEXT("justify"), Value))
		{
			return false;
		}
		if (Value == TEXT("left")) { Out = ETextJustify::Left; return true; }
		if (Value == TEXT("center")) { Out = ETextJustify::Center; return true; }
		if (Value == TEXT("right")) { Out = ETextJustify::Right; return true; }
		return false;
	}

	bool Spec_IsBrushAsset(UObject* Asset)
	{
		return Cast<UMaterialInterface>(Asset) != nullptr || Cast<UTexture2D>(Asset) != nullptr;
	}

	/** Checks every option present on the node; returns false with a message for the first invalid one. */
	bool Spec_CheckOptionValues(const TSharedPtr<FJsonObject>& Node, const FString& Where, FString& OutError)
	{
		auto Invalid = [&OutError, &Where](const TCHAR* Field, const TCHAR* Expected)
		{
			OutError = FString::Printf(TEXT("%s: '%s' must be %s"), *Where, Field, Expected);
			return false;
		};

		if (Node->HasField(TEXT("text")) && !Node->HasTypedField<EJson::String>(TEXT("text")))
		{
			return Invalid(TEXT("text"), TEXT("a string"));
		}
		if (Node->HasField(TEXT("font_size")))
		{
			double FontSize = 0.0;
			if (!Node->TryGetNumberField(TEXT("font_size"), FontSize) || FontSize <= 0.0)
			{
				return Invalid(TEXT("font_size"), TEXT("a positive number"));
			}
		}
		if (Node->HasField(TEXT("justify")))
		{
			ETextJustify::Type Justify;
			if (!Spec_ParseJustify(Node, Justify))
			{
				return Invalid(TEXT("justify"), TEXT("one of: left, center, right"));
			}
		}
		FLinearColor Color;
		if (Node->HasField(TEXT("color")) && !Spec_ReadColor(Node, Color))
		{
			return Invalid(TEXT("color"), TEXT("[r, g, b] or [r, g, b, a] with numbers"));
		}
		if (Node->HasField(TEXT("position")))
		{
			FVector2D Position;
			if (!Spec_ReadVector2(Node, TEXT("position"), Position))
			{
				return Invalid(TEXT("position"), TEXT("[x, y]"));
			}
		}
		if (Node->HasField(TEXT("size")))
		{
			FVector2D Size;
			if (!Spec_ReadVector2(Node, TEXT("size"), Size))
			{
				return Invalid(TEXT("size"), TEXT("[width, height]"));
			}
		}
		if (Node->HasField(TEXT("padding")))
		{
			FMargin Padding;
			if (!Spec_ReadMargin(Node, TEXT("padding"), Padding))
			{
				return Invalid(TEXT("padding"), TEXT("a number or [left, top, right, bottom]"));
			}
		}
		if (Node->HasField(TEXT("content_padding")))
		{
			FMargin Padding;
			if (!Spec_ReadMargin(Node, TEXT("content_padding"), Padding))
			{
				return Invalid(TEXT("content_padding"), TEXT("a number or [left, top, right, bottom]"));
			}
		}
		if (Node->HasField(TEXT("horizontal_align")))
		{
			EHorizontalAlignment Align;
			if (!Spec_ParseHAlign(Node, Align))
			{
				return Invalid(TEXT("horizontal_align"), TEXT("one of: fill, left, center, right"));
			}
		}
		if (Node->HasField(TEXT("vertical_align")))
		{
			EVerticalAlignment Align;
			if (!Spec_ParseVAlign(Node, Align))
			{
				return Invalid(TEXT("vertical_align"), TEXT("one of: fill, top, center, bottom"));
			}
		}
		return true;
	}

	bool Spec_ValidateNode(const TSharedPtr<FJsonObject>& Node, int32 Index, Spec_State& State, FString& OutError)
	{
		FString Name;
		if (!Node->TryGetStringField(TEXT("name"), Name) || Name.IsEmpty())
		{
			OutError = FString::Printf(TEXT("widgets[%d]: 'name' must be a non-empty string"), Index);
			return false;
		}
		const FString Where = FString::Printf(TEXT("widgets[%d] ('%s')"), Index, *Name);

		FString TypeName;
		ESpecKind Kind;
		if (!Node->TryGetStringField(TEXT("type"), TypeName) || !Spec_ParseKind(TypeName, Kind))
		{
			OutError = FString::Printf(TEXT("%s: unknown 'type' '%s'. Supported: %s"), *Where, *TypeName, Spec_SupportedTypes);
			return false;
		}
		if (State.Reserved.Contains(Name) || State.Tree->FindWidget(FName(*Name)))
		{
			OutError = FString::Printf(TEXT("%s: name '%s' is already used in this Widget Blueprint"), *Where, *Name);
			return false;
		}

		// Parent: an existing widget, or a node declared earlier in this spec. Omitted means the root.
		FString ParentName;
		Node->TryGetStringField(TEXT("parent"), ParentName);
		ESpecKind ParentKind = ESpecKind::Canvas;
		FString ParentKey;
		if (const ESpecKind* SpecParentKind = State.SpecKinds.Find(ParentName))
		{
			ParentKind = *SpecParentKind;
			ParentKey = ParentName;
		}
		else
		{
			UWidget* ParentWidget = ParentName.IsEmpty() ? State.Tree->RootWidget : State.Tree->FindWidget(FName(*ParentName));
			if (!ParentWidget)
			{
				OutError = ParentName.IsEmpty()
					? FString::Printf(TEXT("%s: Widget Blueprint has no root widget"), *Where)
					: FString::Printf(TEXT("%s: parent '%s' not found (use an existing widget or a node listed earlier)"), *Where, *ParentName);
				return false;
			}
			if (!Spec_KindOfExisting(ParentWidget, ParentKind))
			{
				OutError = FString::Printf(TEXT("%s: parent '%s' is a %s and cannot contain children (supported containers: VerticalBox, HorizontalBox, Overlay, CanvasPanel, Border, Button)"),
					*Where, *ParentWidget->GetName(), *ParentWidget->GetClass()->GetName());
				return false;
			}
			ParentKey = ParentWidget->GetName();
			UPanelWidget* ExistingPanel = Cast<UPanelWidget>(ParentWidget);
			if (!ExistingPanel || !ExistingPanel->CanAddMoreChildren())
			{
				OutError = FString::Printf(TEXT("%s: parent '%s' cannot accept more children"), *Where, *ParentKey);
				return false;
			}
		}
		if (Spec_IsLeaf(ParentKind))
		{
			OutError = FString::Printf(TEXT("%s: parent '%s' is a leaf widget and cannot contain children"), *Where, *ParentKey);
			return false;
		}
		if (Spec_IsSingleChild(ParentKind) && State.FullContainers.Contains(ParentKey))
		{
			OutError = FString::Printf(TEXT("%s: parent '%s' already has content (Border and Button hold one child)"), *Where, *ParentKey);
			return false;
		}

		// Placement options must match the parent's panel type
		if ((Node->HasField(TEXT("position")) || Node->HasField(TEXT("size"))) && ParentKind != ESpecKind::Canvas)
		{
			OutError = FString::Printf(TEXT("%s: 'position' and 'size' only apply to children of a CanvasPanel"), *Where);
			return false;
		}
		if ((Node->HasField(TEXT("padding")) || Node->HasField(TEXT("horizontal_align")) || Node->HasField(TEXT("vertical_align")))
			&& !Spec_IsBoxOrOverlay(ParentKind))
		{
			OutError = FString::Printf(TEXT("%s: 'padding' and alignment only apply to children of a VerticalBox, HorizontalBox or Overlay"), *Where);
			return false;
		}
		if (Kind == ESpecKind::Image && Node->HasField(TEXT("brush_path")))
		{
			FString BrushPath;
			if (!Node->TryGetStringField(TEXT("brush_path"), BrushPath) || BrushPath.IsEmpty())
			{
				OutError = FString::Printf(TEXT("%s: 'brush_path' must be a non-empty string"), *Where);
				return false;
			}
			if (!Spec_IsBrushAsset(UEditorAssetLibrary::LoadAsset(BrushPath)))
			{
				OutError = FString::Printf(TEXT("%s: brush_path '%s' is not a Texture2D or Material asset"), *Where, *BrushPath);
				return false;
			}
		}
		if (!Spec_CheckOptionValues(Node, Where, OutError))
		{
			return false;
		}

		// A Button with text reserves its single content slot for a generated label
		FString Text;
		const bool bHasText = Node->TryGetStringField(TEXT("text"), Text) && !Text.IsEmpty();
		const FString LabelName = Name + TEXT("_Label");
		if (Kind == ESpecKind::Button && bHasText && (State.Reserved.Contains(LabelName) || State.Tree->FindWidget(FName(*LabelName))))
		{
			OutError = FString::Printf(TEXT("%s: label name '%s' is already used in this Widget Blueprint"), *Where, *LabelName);
			return false;
		}

		State.SpecKinds.Add(Name, Kind);
		State.Reserved.Add(Name);
		if (Kind == ESpecKind::Button && bHasText)
		{
			State.Reserved.Add(LabelName);
			State.FullContainers.Add(Name);
		}
		if (Spec_IsSingleChild(ParentKind))
		{
			State.FullContainers.Add(ParentKey);
		}
		return true;
	}

	UWidget* Spec_CreateWidget(UWidgetTree* Tree, ESpecKind Kind, const FString& Name)
	{
		const FName WidgetName(*Name);
		switch (Kind)
		{
		case ESpecKind::VerticalBox: return Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), WidgetName);
		case ESpecKind::HorizontalBox: return Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), WidgetName);
		case ESpecKind::Overlay: return Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), WidgetName);
		case ESpecKind::Canvas: return Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), WidgetName);
		case ESpecKind::Border: return Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), WidgetName);
		case ESpecKind::Button: return Tree->ConstructWidget<UButton>(UButton::StaticClass(), WidgetName);
		case ESpecKind::TextBlock: return Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), WidgetName);
		case ESpecKind::Image: return Tree->ConstructWidget<UImage>(UImage::StaticClass(), WidgetName);
		}
		return nullptr;
	}

	/** Text, font size and justification (not color: Button color is the background, not the label text color) */
	void Spec_ApplyTextStyle(UTextBlock* TextBlock, const TSharedPtr<FJsonObject>& Node)
	{
		FString Text;
		if (Node->TryGetStringField(TEXT("text"), Text))
		{
			TextBlock->SetText(FText::FromString(Text));
		}
		double FontSize = 0.0;
		if (Node->TryGetNumberField(TEXT("font_size"), FontSize))
		{
			FSlateFontInfo Font = TextBlock->Font;
			Font.Size = (int32)FontSize;
			TextBlock->SetFont(Font);
		}
		ETextJustify::Type Justify;
		if (Spec_ParseJustify(Node, Justify))
		{
			TextBlock->SetJustification(Justify);
		}
	}

	void Spec_ApplyNodeStyle(UWidgetTree* Tree, UWidget* Widget, ESpecKind Kind, const TSharedPtr<FJsonObject>& Node, const FString& Name)
	{
		FLinearColor Color;
		const bool bHasColor = Spec_ReadColor(Node, Color);

		switch (Kind)
		{
		case ESpecKind::TextBlock:
		{
			UTextBlock* TextBlock = Cast<UTextBlock>(Widget);
			Spec_ApplyTextStyle(TextBlock, Node);
			if (bHasColor)
			{
				TextBlock->SetColorAndOpacity(FSlateColor(Color));
			}
			break;
		}
		case ESpecKind::Image:
		{
			UImage* Image = Cast<UImage>(Widget);
			FString BrushPath;
			if (Node->TryGetStringField(TEXT("brush_path"), BrushPath) && !BrushPath.IsEmpty())
			{
				UObject* Asset = UEditorAssetLibrary::LoadAsset(BrushPath);
				if (UMaterialInterface* Material = Cast<UMaterialInterface>(Asset))
				{
					Image->SetBrushFromMaterial(Material);
				}
				else if (UTexture2D* Texture = Cast<UTexture2D>(Asset))
				{
					Image->SetBrushFromTexture(Texture, false);
				}
			}
			if (bHasColor)
			{
				Image->SetColorAndOpacity(Color);
			}
			break;
		}
		case ESpecKind::Border:
		{
			UBorder* Border = Cast<UBorder>(Widget);
			if (bHasColor)
			{
				Border->SetBrushColor(Color);
			}
			FMargin ContentPadding;
			if (Spec_ReadMargin(Node, TEXT("content_padding"), ContentPadding))
			{
				Border->SetPadding(ContentPadding);
			}
			break;
		}
		case ESpecKind::Button:
		{
			UButton* Button = Cast<UButton>(Widget);
			if (bHasColor)
			{
				Button->SetBackgroundColor(Color);
			}
			FString Text;
			if (Node->TryGetStringField(TEXT("text"), Text) && !Text.IsEmpty())
			{
				UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(*(Name + TEXT("_Label"))));
				Spec_ApplyTextStyle(Label, Node);
				Button->AddChild(Label);
			}
			break;
		}
		default:
			break;
		}
	}

	template <typename SlotT>
	void Spec_ApplyAlignedSlotStyle(SlotT* Slot, const TSharedPtr<FJsonObject>& Node)
	{
		FMargin Padding;
		if (Spec_ReadMargin(Node, TEXT("padding"), Padding))
		{
			Slot->SetPadding(Padding);
		}
		EHorizontalAlignment HAlign;
		if (Spec_ParseHAlign(Node, HAlign))
		{
			Slot->SetHorizontalAlignment(HAlign);
		}
		EVerticalAlignment VAlign;
		if (Spec_ParseVAlign(Node, VAlign))
		{
			Slot->SetVerticalAlignment(VAlign);
		}
	}

	void Spec_ApplyPanelSlotStyle(UPanelSlot* Slot, const TSharedPtr<FJsonObject>& Node)
	{
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Slot))
		{
			ApplyCanvasSlotLayout(CanvasSlot, Node);
		}
		else if (UVerticalBoxSlot* VBoxSlot = Cast<UVerticalBoxSlot>(Slot))
		{
			Spec_ApplyAlignedSlotStyle(VBoxSlot, Node);
		}
		else if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(Slot))
		{
			Spec_ApplyAlignedSlotStyle(HBoxSlot, Node);
		}
		else if (UOverlaySlot* OverlaySlot = Cast<UOverlaySlot>(Slot))
		{
			Spec_ApplyAlignedSlotStyle(OverlaySlot, Node);
		}
	}
}

bool FBuildWidgetFromSpecAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError)
{
	if (!Params->HasField(TEXT("widget_name")))
	{
		OutError = TEXT("Missing 'widget_name' parameter");
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Widgets = GetOptionalArray(Params, TEXT("widgets"));
	if (!Widgets || Widgets->Num() == 0 || Widgets->Num() > Spec_MaxWidgets)
	{
		OutError = FString::Printf(TEXT("'widgets' must be an array of 1 to %d widget nodes"), Spec_MaxWidgets);
		return false;
	}
	return true;
}

TSharedPtr<FJsonObject> FBuildWidgetFromSpecAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context)
{
	const FString BlueprintName = Params->GetStringField(TEXT("widget_name"));
	UWidgetBlueprint* WidgetBlueprint = FindWidgetBlueprintByName(BlueprintName);
	if (!WidgetBlueprint)
	{
		return FMCPCommonUtils::CreateErrorResponse(FString::Printf(
			TEXT("Widget Blueprint '%s' not found in /Game/UI, /Game/Widgets, or /Game"), *BlueprintName));
	}
	UWidgetTree* Tree = WidgetBlueprint->WidgetTree;
	const TArray<TSharedPtr<FJsonValue>>* Widgets = nullptr;
	Params->TryGetArrayField(TEXT("widgets"), Widgets);

	// Validate everything first so a bad node never leaves a half-built tree behind
	Spec_State State;
	State.Tree = Tree;
	for (int32 i = 0; i < Widgets->Num(); ++i)
	{
		const TSharedPtr<FJsonObject>* NodePtr = nullptr;
		if (!(*Widgets)[i].IsValid() || !(*Widgets)[i]->TryGetObject(NodePtr))
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(TEXT("widgets[%d] must be an object"), i));
		}
		FString Error;
		if (!Spec_ValidateNode(*NodePtr, i, State, Error))
		{
			return FMCPCommonUtils::CreateErrorResponse(Error);
		}
	}

	TArray<TSharedPtr<FJsonValue>> CreatedNames;
	for (const TSharedPtr<FJsonValue>& Value : *Widgets)
	{
		const TSharedPtr<FJsonObject>& Node = Value->AsObject();
		FString Name, TypeName;
		Node->TryGetStringField(TEXT("name"), Name);
		Node->TryGetStringField(TEXT("type"), TypeName);
		ESpecKind Kind;
		Spec_ParseKind(TypeName, Kind);

		UWidget* Widget = Spec_CreateWidget(Tree, Kind, Name);
		if (!Widget)
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(TEXT("Failed to create %s '%s'"), *TypeName, *Name));
		}
		Spec_ApplyNodeStyle(Tree, Widget, Kind, Node, Name);

		FString ParentName;
		Node->TryGetStringField(TEXT("parent"), ParentName);
		UWidget* ParentWidget = ParentName.IsEmpty() ? Tree->RootWidget : Tree->FindWidget(FName(*ParentName));
		UPanelWidget* Parent = Cast<UPanelWidget>(ParentWidget);
		if (!Parent)
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(TEXT("Parent for '%s' is not a panel"), *Name));
		}
		UPanelSlot* Slot = Parent->AddChild(Widget);
		if (!Slot)
		{
			return FMCPCommonUtils::CreateErrorResponse(FString::Printf(TEXT("Failed to add '%s' to its parent"), *Name));
		}
		Spec_ApplyPanelSlotStyle(Slot, Node);

		CreatedNames.Add(MakeShared<FJsonValueString>(Name));
	}

	CompileAndSaveWidgetBlueprint(WidgetBlueprint);

	TSharedPtr<FJsonObject> ResultObj = MakeShared<FJsonObject>();
	ResultObj->SetBoolField(TEXT("success"), true);
	ResultObj->SetStringField(TEXT("widget_name"), BlueprintName);
	ResultObj->SetArrayField(TEXT("created"), CreatedNames);
	return ResultObj;
}
