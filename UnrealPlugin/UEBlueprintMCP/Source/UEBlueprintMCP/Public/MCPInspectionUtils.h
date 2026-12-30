// Copyright (c) 2025 zolnoor. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

class AActor;
class UObject;
class UClass;
class UEnum;
class UScriptStruct;
class UStruct;
class UWidgetBlueprint;
class FProperty;
struct FRichCurve;
struct FSimpleCurve;
struct FEdGraphPinType;

/**
 * Shared helpers for the read-only introspection actions
 * (get_blueprint_info, get_actor_properties, get_curve_info, get_data_table_info, ...).
 */
class UEBLUEPRINTMCP_API FMCPInspectionUtils
{
public:
	/** Editable properties of Object whose value differs from Baseline (name -> exported text). */
	static TSharedPtr<FJsonObject> ChangedProperties(UObject* Object, UObject* Baseline, const UClass* ExcludeOwner = nullptr);

	/**
	 * Every reflected property (UPROPERTY) of Object as name -> exported text, like the editor's Export Text
	 * (nothing is skipped because it equals the default). Deprecated properties and multicast delegates are omitted;
	 * fixed-size arrays are exported as a JSON array.
	 *
	 * @param NameFilter   If not empty, only these properties (case-insensitive)
	 * @param bEditableOnly Only properties exposed to the editor (CPF_Edit)
	 * @param OutUnknown   Receives the NameFilter entries that match no property of the class
	 */
	static TSharedPtr<FJsonObject> ExportAllProperties(UObject* Object, const TArray<FString>& NameFilter, bool bEditableOnly, TArray<FString>* OutUnknown = nullptr);

	/** Curve as JSON: keys (time/value/interp/tangents) plus pre/post extrapolation. */
	static TSharedPtr<FJsonObject> RichCurveToJson(const FRichCurve& Curve);
	static TSharedPtr<FJsonObject> SimpleCurveToJson(const FSimpleCurve& Curve);

	/**
	 * Find an asset by short name (Asset Registry) or full path (/Game/Folder/Name).
	 * Short-name lookup only matches assets whose class is exactly one of Classes.
	 */
	static UObject* FindAsset(const FString& NameOrPath, const TArray<UClass*>& Classes);

	/** Enum by User Defined Enum asset name/path (E_Rarity, /Game/Data/E_Rarity) or native name/path (ECollisionChannel, /Script/Engine.ECollisionChannel). Null if not found. */
	static UEnum* FindEnum(const FString& NameOrPath);

	/** Struct by User Defined Struct asset name/path (S_Item) or native name/path (Vector, FVector, /Script/Engine.HitResult). Null if not found. */
	static UScriptStruct* FindStruct(const FString& NameOrPath);

	/**
	 * Type name -> pin type for Data Table columns and User Defined Struct members. Accepts Boolean, Integer, Int64,
	 * Float, String, Name, Text, Vector, Vector2D, Rotator, Transform, an enum or a struct (short name or path).
	 * "Array of X" or "X[]" makes an array. Set and Map are not accepted.
	 */
	static bool ParseMemberType(const FString& TypeArg, FEdGraphPinType& OutType, FString& OutError);

	/** Pin type -> type name, the inverse of ParseMemberType for the supported types (e.g. "Array of Float"). */
	static FString MemberTypeToString(const FEdGraphPinType& PinType);

	/**
	 * Value of a reflected property as JSON. Unlike the stock JSON converter this uses the names
	 * authored in the editor for User Defined Structs and the display names of User Defined Enums.
	 */
	static TSharedPtr<FJsonValue> PropertyValueToJson(FProperty* Property, const void* ValuePtr);

	/** Struct instance as JSON keyed by authored field names (see PropertyValueToJson). */
	static TSharedPtr<FJsonObject> StructValueToJson(const UStruct* Struct, const void* StructPtr);

	/** Level placement details of an actor: label, level, folder, tags, attachment, components, overrides. */
	static TSharedPtr<FJsonObject> ActorDetailsToJson(AActor* Actor, bool bIncludeProperties);

	/**
	 * Designer data of a Widget Blueprint: widget tree (hierarchy order, slot settings, changed
	 * properties), property bindings and animations.
	 */
	static TSharedPtr<FJsonObject> WidgetBlueprintToJson(const UWidgetBlueprint* WidgetBlueprint, bool bIncludeProperties);
};
