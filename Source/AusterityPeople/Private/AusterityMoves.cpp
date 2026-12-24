#include "AusterityMoves.h"

#include "AusterityData.h"
#include "AusterityLog.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

const FAusterityMoves& FAusterityMoves::Get()
{
	static const FAusterityMoves Library;
	return Library;
}

FAusterityMoves::FAusterityMoves()
{
	const FString Path = AusterityData::Path(TEXT("people/moves.bin"));
	if (!FFileHelper::LoadFileToArray(File, *Path) || File.Num() < 8 || FMemory::Memcmp(File.GetData(), "AMOV", 4) != 0)
	{
		UE_LOG(LogAusterity, Error, TEXT("No moves in %s"), *Path);
		return;
	}
	uint32 Size = 0;
	FMemory::Memcpy(&Size, File.GetData() + 4, 4);
	if (8 + int64(Size) > File.Num())
	{
		UE_LOG(LogAusterity, Error, TEXT("%s is cut short"), *Path);
		return;
	}
	const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(File.GetData() + 8), Size);
	TSharedPtr<FJsonObject> Head;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FString(Text.Length(), Text.Get())), Head) || !Head)
	{
		UE_LOG(LogAusterity, Error, TEXT("The header of %s is not JSON"), *Path);
		return;
	}
	for (const TSharedPtr<FJsonValue>& Bone : Head->GetArrayField(TEXT("bones"))) BoneNames.Add(FName(*Bone->AsString()));
	const int64 Stride = 3 + 4 * BoneNames.Num();
	const int16* Data = reinterpret_cast<const int16*>(File.GetData() + 8 + Size);
	const int64 Room = (File.Num() - 8 - Size) / 2;
	for (const TSharedPtr<FJsonValue>& Value : Head->GetArrayField(TEXT("clips")))
	{
		const TSharedPtr<FJsonObject> Clip = Value->AsObject();
		FAusterityMove Move;
		Move.Name = FName(*Clip->GetStringField(TEXT("name")));
		Move.Frames = Clip->GetIntegerField(TEXT("frames"));
		Move.Duration = Clip->GetNumberField(TEXT("duration"));
		Move.bLoop = Clip->GetBoolField(TEXT("loop"));
		const int64 Offset = int64(Clip->GetNumberField(TEXT("offset")));
		if (Offset + Move.Frames * Stride > Room || Move.Frames < 2)
		{
			UE_LOG(LogAusterity, Error, TEXT("Move %s runs past the end of the file"), *Move.Name.ToString());
			continue;
		}
		Move.Data = Data + Offset;
		const TArray<TSharedPtr<FJsonValue>>* Travel;
		if (Clip->TryGetArrayField(TEXT("travel"), Travel) && Travel->Num() == 3)
			Move.Travel = FVector((*Travel)[0]->AsNumber(), (*Travel)[1]->AsNumber(), (*Travel)[2]->AsNumber());
		Sets[Clip->GetStringField(TEXT("set")) == TEXT("f") ? 1 : 0].Add(Move.Name, Move);
	}
	UE_LOG(LogAusterity, Log, TEXT("%d moves, %d bones"), Sets[0].Num(), BoneNames.Num());
}

const FAusterityMove* FAusterityMoves::Find(FName Name, bool bWoman) const
{
	const FAusterityMove* Own = Sets[bWoman ? 1 : 0].Find(Name);
	return Own ? Own : Sets[0].Find(Name);
}

void FAusterityMoves::Sample(const FAusterityMove& Move, float Time, FAusterityPose& Out) const
{
	const int32 Bones = BoneNames.Num(), Stride = 3 + 4 * Bones;
	Out.Turns.SetNumUninitialized(Bones);
	float At = Move.bLoop ? FMath::Fmod(Time, Move.Duration) : FMath::Clamp(Time, 0.f, Move.Duration);
	if (At < 0) At += Move.Duration;
	const float Frame = At / Move.Duration * (Move.Frames - 1);
	const int32 First = FMath::Clamp(FMath::FloorToInt32(Frame), 0, Move.Frames - 2);
	const float Mix = Frame - First;
	const int16* A = Move.Data + First * Stride;
	const int16* B = A + Stride;
	for (int32 I = 0; I < 3; ++I) Out.Hips[I] = FMath::Lerp(float(A[I]), float(B[I]), Mix) * 0.01f;
	A += 3;
	B += 3;
	for (int32 I = 0; I < Bones; ++I, A += 4, B += 4)
	{
		// Baked with continuous signs, so a straight mix is safe.
		FQuat4f Turn(FMath::Lerp(float(A[0]), float(B[0]), Mix), FMath::Lerp(float(A[1]), float(B[1]), Mix),
			FMath::Lerp(float(A[2]), float(B[2]), Mix), FMath::Lerp(float(A[3]), float(B[3]), Mix));
		Turn.Normalize();
		Out.Turns[I] = Turn;
	}
}

void FAusterityMoves::Blend(FAusterityPose& Into, const FAusterityPose& From, float Weight, const float* Mask)
{
	if (Into.Turns.Num() != From.Turns.Num()) { Into = From; return; }
	if (Weight <= 0) return;
	Into.Hips = FMath::Lerp(Into.Hips, From.Hips, Mask ? Weight * Mask[0] : Weight);
	for (int32 I = 0; I < Into.Turns.Num(); ++I)
	{
		const float W = Mask ? Weight * Mask[I] : Weight;
		if (W > 0.001f) Into.Turns[I] = W >= 0.999f ? From.Turns[I] : FQuat4f::FastLerp(Into.Turns[I], From.Turns[I], W).GetNormalized();
	}
}
