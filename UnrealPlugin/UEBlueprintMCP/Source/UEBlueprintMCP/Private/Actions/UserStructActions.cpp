// Copyright (c) 2025 zolnoor. All rights reserved.

#include "Actions/UserStructActions.h"
#include "MCPCompat.h"
#include "MCPInspectionUtils.h"
#include "EdGraphSchema_K2.h"
#include "Engine/UserDefinedStruct.h"
#include "Kismet2/StructureEditorUtils.h"
#include "UserDefinedStructure/UserDefinedStructEditorData.h"

namespace
{
	/** Operation kinds accepted in the operations array. */
	enum class UserStruct_OpKind : uint8
	{
		Add,
		Rename,
		Remove,
		SetType,
		SetDefault,
		Invalid
	};

	/** One parsed entry of the operations array. */
	struct UserStruct_Operation
	{
		UserStruct_OpKind Kind = UserStruct_OpKind::Invalid;
		int32 Index = 0;
		FString OpName;
		FString Member;
		FString Name;
		FString TypeArg;
		FString DefaultValue;
		bool bHasDefault = false;
		/** Index of the member this operation acts on, in struct order. Set by UserStruct_Simulate. */
		int32 ResolvedIndex = INDEX_NONE;
		FEdGraphPinType PinType;
	};

	/** A member as the checks see it: the current state plus the operations applied so far. */
	struct UserStruct_Member
	{
		FString Name;
		FEdGraphPinType PinType;
		FString DefaultValue;
	};

	UserStruct_OpKind UserStruct_ParseKind(const FString& OpName)
	{
		if (OpName.Equals(TEXT("add"), ESearchCase::IgnoreCase))
		{
			return UserStruct_OpKind::Add;
		}
		if (OpName.Equals(TEXT("rename"), ESearchCase::IgnoreCase))
		{
			return UserStruct_OpKind::Rename;
		}
		if (OpName.Equals(TEXT("remove"), ESearchCase::IgnoreCase))
		{
			return UserStruct_OpKind::Remove;
		}
		if (OpName.Equals(TEXT("set_type"), ESearchCase::IgnoreCase))
		{
			return UserStruct_OpKind::SetType;
		}
		if (OpName.Equals(TEXT("set_default"), ESearchCase::IgnoreCase))
		{
			return UserStruct_OpKind::SetDefault;
		}
		return UserStruct_OpKind::Invalid;
	}

	/** Display name of a member: the authored name, or the internal name when there is none. */
	FString UserStruct_DisplayName(const FStructVariableDescription& Desc)
	{
		return Desc.FriendlyName.IsEmpty() ? Desc.VarName.ToString() : Desc.FriendlyName;
	}

	/** Member names for messages, e.g. "Weight, Mass". */
	FString UserStruct_MemberNames(const TArray<UserStruct_Member>& Members)
	{
		FString Names;
		for (const UserStruct_Member& Member : Members)
		{
			if (!Names.IsEmpty())
			{
				Names += TEXT(", ");
			}
			Names += Member.Name;
		}
		return Names.IsEmpty() ? FString(TEXT("(none)")) : Names;
	}

	/** Message for an operation that names a member which does not exist. */
	FString UserStruct_NotFound(const FString& Member, const TArray<UserStruct_Member>& Members)
	{
		return FString::Printf(TEXT("member '%s' not found. Members: %s."), *Member, *UserStruct_MemberNames(Members));
	}

	/** Index of the member called Name (case-insensitive), or INDEX_NONE. */
	int32 UserStruct_FindMember(const TArray<UserStruct_Member>& Members, const FString& Name)
	{
		for (int32 Index = 0; Index < Members.Num(); ++Index)
		{
			if (Members[Index].Name.Equals(Name, ESearchCase::IgnoreCase))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	/** GUID of the member at Index (struct order), or an invalid GUID. */
	FGuid UserStruct_GuidAt(const UUserDefinedStruct* Struct, int32 Index)
	{
		const TArray<FStructVariableDescription>& Descs = FStructureEditorUtils::GetVarDesc(Struct);
		return Descs.IsValidIndex(Index) ? Descs[Index].VarGuid : FGuid();
	}

	/** Default value of the member at Index (struct order), or an empty string. */
	FString UserStruct_DefaultAt(const UUserDefinedStruct* Struct, int32 Index)
	{
		const TArray<FStructVariableDescription>& Descs = FStructureEditorUtils::GetVarDesc(Struct);
		return Descs.IsValidIndex(Index) ? Descs[Index].DefaultValue : FString();
	}

	/** Member list of the struct as it is now. */
	TArray<UserStruct_Member> UserStruct_CurrentMembers(const UUserDefinedStruct* Struct)
	{
		TArray<UserStruct_Member> Members;
		for (const FStructVariableDescription& Desc : FStructureEditorUtils::GetVarDesc(Struct))
		{
			UserStruct_Member Member;
			Member.Name = UserStruct_DisplayName(Desc);
			Member.PinType = Desc.ToPinType();
			Member.DefaultValue = Desc.DefaultValue;
			Members.Add(Member);
		}
		return Members;
	}

	/** Reads default_value from a JSON string, number or bool. False if the field is missing or has another type. */
	bool UserStruct_ReadDefault(const TSharedPtr<FJsonObject>& Item, FString& OutValue)
	{
		const TSharedPtr<FJsonValue> Field = Item->TryGetField(TEXT("default_value"));
		if (!Field.IsValid())
		{
			return false;
		}

		FString Text;
		if (Field->TryGetString(Text))
		{
			OutValue = Text;
			return true;
		}

		double Number = 0.0;
		if (Field->TryGetNumber(Number))
		{
			const bool bWhole = static_cast<double>(static_cast<int64>(Number)) == Number;
			OutValue = bWhole ? FString::Printf(TEXT("%lld"), static_cast<int64>(Number)) : FString::SanitizeFloat(Number);
			return true;
		}

		bool bFlag = false;
		if (Field->TryGetBool(bFlag))
		{
			OutValue = bFlag ? TEXT("true") : TEXT("false");
			return true;
		}
		return false;
	}

	/** Member name rule: letters, digits and underscores, not starting with a digit. */
	bool UserStruct_CheckName(const FString& Name, FString& OutReason)
	{
		bool bValid = !Name.IsEmpty() && !FChar::IsDigit(Name[0]);
		for (int32 Index = 0; bValid && Index < Name.Len(); ++Index)
		{
			bValid = FChar::IsAlnum(Name[Index]) || Name[Index] == TEXT('_');
		}
		if (!bValid)
		{
			OutReason = FString::Printf(TEXT("invalid member name '%s'. Use letters, digits and underscores, not starting with a digit."), *Name);
		}
		return bValid;
	}

	/** Engine check: false (with a reason) for a type that cannot be a member of Struct, such as the struct itself. */
	bool UserStruct_CanHold(const UUserDefinedStruct* Struct, const FEdGraphPinType& PinType, FString& OutReason)
	{
		if (FStructureEditorUtils::CanHaveAMemberVariableOfType(Struct, PinType, &OutReason))
		{
			return true;
		}
		if (OutReason.IsEmpty())
		{
			OutReason = TEXT("this type cannot be a member of the struct.");
		}
		return false;
	}

	/** Light check of a default value (booleans and numbers). Other types are checked when the struct compiles. */
	bool UserStruct_CheckDefault(const FEdGraphPinType& PinType, const FString& Value, FString& OutReason)
	{
		if (Value.IsEmpty() || PinType.ContainerType != EPinContainerType::None)
		{
			return true;
		}

		if (PinType.PinCategory == UEdGraphSchema_K2::PC_Boolean)
		{
			const bool bValid = Value.Equals(TEXT("true"), ESearchCase::IgnoreCase)
				|| Value.Equals(TEXT("false"), ESearchCase::IgnoreCase)
				|| Value == TEXT("1") || Value == TEXT("0");
			if (!bValid)
			{
				OutReason = FString::Printf(TEXT("default '%s' is not a Boolean. Use true or false."), *Value);
			}
			return bValid;
		}

		const bool bIsInteger = PinType.PinCategory == UEdGraphSchema_K2::PC_Int || PinType.PinCategory == UEdGraphSchema_K2::PC_Int64;
		if (bIsInteger || MCPCompat::IsRealPinType(PinType))
		{
			const bool bValid = Value.IsNumeric() && !(bIsInteger && Value.Contains(TEXT(".")));
			if (!bValid)
			{
				OutReason = FString::Printf(TEXT("default '%s' is not a valid %s value."), *Value, bIsInteger ? TEXT("integer") : TEXT("float"));
			}
			return bValid;
		}
		return true;
	}

	/** Parses and field-checks the operations array. Member existence and name rules are checked in UserStruct_Simulate. */
	bool UserStruct_ParseOperations(const TSharedPtr<FJsonObject>& Params, TArray<UserStruct_Operation>& OutOps, FString& OutError)
	{
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if (!Params->TryGetArrayField(TEXT("operations"), Items) || Items == nullptr || Items->Num() == 0)
		{
			OutError = TEXT("'operations' must be a non-empty array, e.g. [{\"op\": \"add\", \"name\": \"Weight\", \"type\": \"Float\"}].");
			return false;
		}

		for (int32 Index = 0; Index < Items->Num(); ++Index)
		{
			const TSharedPtr<FJsonObject> Item = (*Items)[Index].IsValid() ? (*Items)[Index]->AsObject() : TSharedPtr<FJsonObject>();
			if (!Item.IsValid())
			{
				OutError = FString::Printf(TEXT("Operation %d is not a JSON object."), Index + 1);
				return false;
			}

			UserStruct_Operation Op;
			Op.Index = Index + 1;
			Item->TryGetStringField(TEXT("op"), Op.OpName);
			Op.Kind = UserStruct_ParseKind(Op.OpName);
			if (Op.Kind == UserStruct_OpKind::Invalid)
			{
				OutError = FString::Printf(TEXT("Operation %d has unknown op '%s'. Use add, rename, remove, set_type or set_default."), Op.Index, *Op.OpName);
				return false;
			}

			Item->TryGetStringField(TEXT("member"), Op.Member);
			Item->TryGetStringField(TEXT("name"), Op.Name);
			Item->TryGetStringField(TEXT("type"), Op.TypeArg);
			Op.bHasDefault = UserStruct_ReadDefault(Item, Op.DefaultValue);

			const bool bNeedsMember = Op.Kind != UserStruct_OpKind::Add;
			const bool bNeedsName = Op.Kind == UserStruct_OpKind::Add || Op.Kind == UserStruct_OpKind::Rename;
			const bool bNeedsType = Op.Kind == UserStruct_OpKind::Add || Op.Kind == UserStruct_OpKind::SetType;
			const bool bNeedsDefault = Op.Kind == UserStruct_OpKind::SetDefault;
			if ((bNeedsMember && Op.Member.IsEmpty()) || (bNeedsName && Op.Name.IsEmpty())
				|| (bNeedsType && Op.TypeArg.IsEmpty()) || (bNeedsDefault && !Op.bHasDefault))
			{
				OutError = FString::Printf(TEXT("Operation %d (%s) is missing a required field. Fields: add {name, type, default_value?}, rename {member, name}, remove {member}, set_type {member, type}, set_default {member, default_value}."), Op.Index, *Op.OpName);
				return false;
			}

			if (bNeedsType)
			{
				FString TypeError;
				if (!FMCPInspectionUtils::ParseMemberType(Op.TypeArg, Op.PinType, TypeError))
				{
					OutError = FString::Printf(TEXT("Operation %d: %s"), Op.Index, *TypeError);
					return false;
				}
			}

			OutOps.Add(Op);
		}
		return true;
	}

	/** Checks every operation against a copy of the member list, in order. Nothing is changed here; sets ResolvedIndex. */
	bool UserStruct_Simulate(const UUserDefinedStruct* Struct, TArray<UserStruct_Operation>& Ops, FString& OutError)
	{
		TArray<UserStruct_Member> Members = UserStruct_CurrentMembers(Struct);
		for (UserStruct_Operation& Op : Ops)
		{
			const int32 MemberIndex = UserStruct_FindMember(Members, Op.Member);
			Op.ResolvedIndex = MemberIndex;
			FString Reason;
			const auto Fail = [&OutError, &Op](const FString& Message)
			{
				OutError = FString::Printf(TEXT("Operation %d (%s): %s"), Op.Index, *Op.OpName, *Message);
				return false;
			};

			switch (Op.Kind)
			{
			case UserStruct_OpKind::Add:
			{
				if (!UserStruct_CheckName(Op.Name, Reason))
				{
					return Fail(Reason);
				}
				if (UserStruct_FindMember(Members, Op.Name) != INDEX_NONE)
				{
					return Fail(FString::Printf(TEXT("member '%s' already exists."), *Op.Name));
				}
				if (!UserStruct_CanHold(Struct, Op.PinType, Reason))
				{
					return Fail(Reason);
				}
				if (!UserStruct_CheckDefault(Op.PinType, Op.DefaultValue, Reason))
				{
					return Fail(Reason);
				}
				UserStruct_Member Member;
				Member.Name = Op.Name;
				Member.PinType = Op.PinType;
				Member.DefaultValue = Op.DefaultValue;
				Members.Add(Member);
				break;
			}
			case UserStruct_OpKind::Rename:
			{
				if (MemberIndex == INDEX_NONE)
				{
					return Fail(UserStruct_NotFound(Op.Member, Members));
				}
				if (!UserStruct_CheckName(Op.Name, Reason))
				{
					return Fail(Reason);
				}
				const int32 Clash = UserStruct_FindMember(Members, Op.Name);
				if (Clash != INDEX_NONE && Clash != MemberIndex)
				{
					return Fail(FString::Printf(TEXT("member '%s' already exists."), *Op.Name));
				}
				Members[MemberIndex].Name = Op.Name;
				break;
			}
			case UserStruct_OpKind::Remove:
			{
				if (MemberIndex == INDEX_NONE)
				{
					return Fail(UserStruct_NotFound(Op.Member, Members));
				}
				Members.RemoveAt(MemberIndex);
				break;
			}
			case UserStruct_OpKind::SetType:
			{
				if (MemberIndex == INDEX_NONE)
				{
					return Fail(UserStruct_NotFound(Op.Member, Members));
				}
				if (!UserStruct_CanHold(Struct, Op.PinType, Reason))
				{
					return Fail(Reason);
				}
				Members[MemberIndex].PinType = Op.PinType;
				Members[MemberIndex].DefaultValue = FString();
				break;
			}
			case UserStruct_OpKind::SetDefault:
			{
				if (MemberIndex == INDEX_NONE)
				{
					return Fail(UserStruct_NotFound(Op.Member, Members));
				}
				if (!UserStruct_CheckDefault(Members[MemberIndex].PinType, Op.DefaultValue, Reason))
				{
					return Fail(Reason);
				}
				Members[MemberIndex].DefaultValue = Op.DefaultValue;
				break;
			}
			default:
				return Fail(TEXT("unknown operation."));
			}
		}
		return true;
	}

	/** Applies one checked operation to the struct. False if the struct editor refuses it. */
	bool UserStruct_ApplyOne(UUserDefinedStruct* Struct, const UserStruct_Operation& Op)
	{
		if (Op.Kind == UserStruct_OpKind::Add)
		{
			if (!FStructureEditorUtils::AddVariable(Struct, Op.PinType))
			{
				return false;
			}
			const FGuid NewGuid = FStructureEditorUtils::GetVarDesc(Struct).Last().VarGuid;
			if (!FStructureEditorUtils::RenameVariable(Struct, NewGuid, Op.Name))
			{
				// Do not leave the placeholder member behind under its generated name.
				FStructureEditorUtils::RemoveVariable(Struct, NewGuid);
				return false;
			}
			return Op.DefaultValue.IsEmpty() || FStructureEditorUtils::ChangeVariableDefaultValue(Struct, NewGuid, Op.DefaultValue);
		}

		// Simulate resolved the member against the same struct order, so the index identifies it.
		const FGuid Guid = UserStruct_GuidAt(Struct, Op.ResolvedIndex);
		if (!Guid.IsValid())
		{
			return false;
		}

		switch (Op.Kind)
		{
		case UserStruct_OpKind::Rename:
			return FStructureEditorUtils::RenameVariable(Struct, Guid, Op.Name);
		case UserStruct_OpKind::Remove:
			return FStructureEditorUtils::RemoveVariable(Struct, Guid);
		case UserStruct_OpKind::SetType:
			if (!FStructureEditorUtils::ChangeVariableType(Struct, Guid, Op.PinType))
			{
				return false;
			}
			// The type change may keep the old default; clear it when one is left.
			return UserStruct_DefaultAt(Struct, Op.ResolvedIndex).IsEmpty()
				|| FStructureEditorUtils::ChangeVariableDefaultValue(Struct, Guid, FString());
		case UserStruct_OpKind::SetDefault:
			// An unchanged value is a success, not a refusal.
			return UserStruct_DefaultAt(Struct, Op.ResolvedIndex) == Op.DefaultValue
				|| FStructureEditorUtils::ChangeVariableDefaultValue(Struct, Guid, Op.DefaultValue);
		default:
			return false;
		}
	}

	/** Applies the operations in order. Returns how many succeeded; OutError describes the first refusal. */
	int32 UserStruct_Apply(UUserDefinedStruct* Struct, const TArray<UserStruct_Operation>& Ops, FString& OutError)
	{
		int32 Applied = 0;
		for (const UserStruct_Operation& Op : Ops)
		{
			if (!UserStruct_ApplyOne(Struct, Op))
			{
				OutError = FString::Printf(TEXT("Operation %d (%s) was refused by the struct editor."), Op.Index, *Op.OpName);
				break;
			}
			++Applied;
		}
		return Applied;
	}
}

bool FEditUserStructMembersAction::Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& /*Context*/, FString& OutError)
{
	FString StructName;
	if (!GetRequiredString(Params, TEXT("struct_name"), StructName, OutError))
	{
		return false;
	}

	UScriptStruct* Found = FMCPInspectionUtils::FindStruct(StructName);
	if (!Found)
	{
		OutError = FString::Printf(TEXT("User Defined Struct '%s' not found. Use the short name (S_Item) or the path (/Game/Data/S_Item)."), *StructName);
		return false;
	}

	const UUserDefinedStruct* Struct = Cast<UUserDefinedStruct>(Found);
	if (!Struct)
	{
		OutError = FString::Printf(TEXT("'%s' is a native struct. Only User Defined Structs can be edited."), *StructName);
		return false;
	}

	TArray<UserStruct_Operation> Ops;
	if (!UserStruct_ParseOperations(Params, Ops, OutError))
	{
		return false;
	}
	return UserStruct_Simulate(Struct, Ops, OutError);
}

TSharedPtr<FJsonObject> FEditUserStructMembersAction::ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& /*Context*/)
{
	FString StructName;
	FString Error;
	if (!GetRequiredString(Params, TEXT("struct_name"), StructName, Error))
	{
		return CreateErrorResponse(Error, TEXT("validation_failed"));
	}

	UUserDefinedStruct* Struct = Cast<UUserDefinedStruct>(FMCPInspectionUtils::FindStruct(StructName));
	if (!Struct)
	{
		return CreateErrorResponse(FString::Printf(TEXT("User Defined Struct '%s' not found."), *StructName), TEXT("not_found"));
	}

	TArray<UserStruct_Operation> Ops;
	if (!UserStruct_ParseOperations(Params, Ops, Error))
	{
		return CreateErrorResponse(Error, TEXT("validation_failed"));
	}
	// Resolves each member against the current struct (the same check Validate ran) before anything changes.
	if (!UserStruct_Simulate(Struct, Ops, Error))
	{
		return CreateErrorResponse(Error, TEXT("validation_failed"));
	}

	const int32 Applied = UserStruct_Apply(Struct, Ops, Error);
	FStructureEditorUtils::CompileStructure(Struct);
	Struct->MarkPackageDirty();

	if (Applied < Ops.Num())
	{
		return CreateErrorResponse(FString::Printf(TEXT("%s Applied %d of %d operations; the struct was compiled with the applied ones."), *Error, Applied, Ops.Num()), TEXT("execution_failed"));
	}
	if (Struct->Status == UDSS_Error)
	{
		return CreateErrorResponse(FString::Printf(TEXT("'%s' applied all %d operations but does not compile: %s Fix it with another edit (set_default, set_type or remove)."), *StructName, Applied, *Struct->ErrorMessage), TEXT("execution_failed"));
	}

	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetStringField(TEXT("struct_name"), Struct->GetOutermost()->GetName());
	ResultData->SetNumberField(TEXT("applied_operations"), Applied);

	TArray<TSharedPtr<FJsonValue>> MembersJson;
	for (const FStructVariableDescription& Desc : FStructureEditorUtils::GetVarDesc(Struct))
	{
		TSharedPtr<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetStringField(TEXT("name"), UserStruct_DisplayName(Desc));
		Entry->SetStringField(TEXT("type"), FMCPInspectionUtils::MemberTypeToString(Desc.ToPinType()));
		Entry->SetStringField(TEXT("default_value"), Desc.DefaultValue);
		MembersJson.Add(MakeShared<FJsonValueObject>(Entry));
	}
	ResultData->SetArrayField(TEXT("members"), MembersJson);

	return CreateSuccessResponse(ResultData);
}
