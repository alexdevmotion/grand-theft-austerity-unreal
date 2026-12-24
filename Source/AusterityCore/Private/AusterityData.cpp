#include "AusterityData.h"

#include "AusterityLog.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY(LogAusterity);

namespace AusterityData
{
	FString Path(const FString& Relative)
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data") / Relative);
	}

	static TSharedPtr<FJsonValue> Read(const FString& Relative)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path(Relative)))
		{
			UE_LOG(LogAusterity, Error, TEXT("Missing data file %s"), *Relative);
			return nullptr;
		}
		TSharedPtr<FJsonValue> Value;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Value))
		{
			UE_LOG(LogAusterity, Error, TEXT("Malformed data file %s: %s"), *Relative, *Reader->GetErrorMessage());
			return nullptr;
		}
		return Value;
	}

	TSharedPtr<FJsonObject> Load(const FString& Relative)
	{
		const TSharedPtr<FJsonValue> Value = Read(Relative);
		const TSharedPtr<FJsonObject>* Object = nullptr;
		return Value && Value->TryGetObject(Object) ? *Object : nullptr;
	}

	TArray<TSharedPtr<FJsonValue>> LoadArray(const FString& Relative)
	{
		const TSharedPtr<FJsonValue> Value = Read(Relative);
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		return Value && Value->TryGetArray(Items) ? *Items : TArray<TSharedPtr<FJsonValue>>();
	}
}
