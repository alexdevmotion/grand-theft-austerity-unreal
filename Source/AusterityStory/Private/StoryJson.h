#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

/** Short notation for the JSON models the panels and saves are made of. */
namespace StoryJson
{
	using FObject = TSharedRef<FJsonObject>;

	struct FValue
	{
		TSharedPtr<FJsonValue> Json;
		FValue(const TCHAR* Text) : Json(MakeShared<FJsonValueString>(Text)) {}
		FValue(const FString& Text) : Json(MakeShared<FJsonValueString>(Text)) {}
		FValue(FName Text) : Json(MakeShared<FJsonValueString>(Text.ToString())) {}
		FValue(bool bFlag) : Json(MakeShared<FJsonValueBoolean>(bFlag)) {}
		FValue(int32 Number) : Json(MakeShared<FJsonValueNumber>(Number)) {}
		FValue(uint32 Number) : Json(MakeShared<FJsonValueNumber>(Number)) {}
		FValue(float Number) : Json(MakeShared<FJsonValueNumber>(Number)) {}
		FValue(double Number) : Json(MakeShared<FJsonValueNumber>(Number)) {}
		FValue(const FObject& Object) : Json(MakeShared<FJsonValueObject>(Object)) {}
		FValue(const TArray<FValue>& Items)
		{
			TArray<TSharedPtr<FJsonValue>> Values;
			for (const FValue& Item : Items) Values.Add(Item.Json);
			Json = MakeShared<FJsonValueArray>(Values);
		}
		FValue(const TSharedPtr<FJsonValue>& Existing) : Json(Existing) {}
	};
	using FList = TArray<FValue>;

	struct FField
	{
		const TCHAR* Key;
		FValue Value;
	};

	inline FObject Make(std::initializer_list<FField> Fields)
	{
		FObject Object = MakeShared<FJsonObject>();
		for (const FField& Field : Fields) Object->SetField(Field.Key, Field.Value.Json);
		return Object;
	}

	inline FString Text(const FObject& Object)
	{
		FString Out;
		FJsonSerializer::Serialize(Object, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out));
		return Out;
	}

	inline TSharedPtr<FJsonObject> Parse(const FString& Source)
	{
		TSharedPtr<FJsonObject> Object;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source), Object);
		return Object;
	}

	inline FString String(const FJsonObject& Object, const TCHAR* Field, const FString& Otherwise = FString())
	{
		FString Out;
		return Object.TryGetStringField(Field, Out) ? Out : Otherwise;
	}
	/** Anything that is not a finite number counts as missing, so a damaged save cannot spread. */
	inline double Number(const FJsonObject& Object, const TCHAR* Field, double Otherwise = 0)
	{
		double Out = 0;
		return Object.TryGetNumberField(Field, Out) && FMath::IsFinite(Out) ? Out : Otherwise;
	}
	inline bool Flag(const FJsonObject& Object, const TCHAR* Field, bool bOtherwise = false)
	{
		bool bOut = false;
		return Object.TryGetBoolField(Field, bOut) ? bOut : bOtherwise;
	}
	inline TSharedPtr<FJsonObject> Child(const FJsonObject& Object, const TCHAR* Field)
	{
		const TSharedPtr<FJsonObject>* Out = nullptr;
		return Object.TryGetObjectField(Field, Out) ? *Out : nullptr;
	}
	inline TArray<TSharedPtr<FJsonObject>> Children(const FJsonObject& Object, const TCHAR* Field)
	{
		TArray<TSharedPtr<FJsonObject>> Out;
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Object.TryGetArrayField(Field, Values))
			for (const TSharedPtr<FJsonValue>& Value : *Values)
				if (const TSharedPtr<FJsonObject>* Item = nullptr; Value && Value->TryGetObject(Item)) Out.Add(*Item);
		return Out;
	}
}
