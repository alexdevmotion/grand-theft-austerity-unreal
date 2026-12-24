#include "StoryPlaces.h"

#include "AusterityAxes.h"
#include "AusterityData.h"
#include "AusterityLog.h"
#include "StoryJson.h"

const FStoryPlaces& FStoryPlaces::Get()
{
	static const FStoryPlaces Places;
	return Places;
}

FStoryPlaces::FStoryPlaces()
{
	Root = AusterityData::Load(TEXT("world/anchors.json"));
	if (!Root)
	{
		Root = MakeShared<FJsonObject>();
		return;
	}
	for (const TSharedPtr<FJsonObject>& Contact : StoryJson::Children(*Root, TEXT("contacts")))
		Contacts.Emplace(FName(StoryJson::String(*Contact, TEXT("id"))), Pose(*Contact));
}

FStoryPose FStoryPlaces::Pose(const FJsonObject& Json)
{
	FStoryPose Out;
	Out.At = AusterityAxes::FromRef(StoryJson::Number(Json, TEXT("x")), StoryJson::Number(Json, TEXT("y")), StoryJson::Number(Json, TEXT("z")));
	Out.Yaw = AusterityAxes::YawFromRef(StoryJson::Number(Json, TEXT("yaw")));
	return Out;
}

FStoryPose FStoryPlaces::Read(const TCHAR* Group, const TCHAR* Name) const
{
	if (const TSharedPtr<FJsonObject> Found = StoryJson::Child(*Root, Group))
		if (const TSharedPtr<FJsonObject> Place = StoryJson::Child(*Found, Name)) return Pose(*Place);
	UE_LOG(LogAusterity, Error, TEXT("anchors.json has no %s.%s"), Group, Name);
	return {};
}

TArray<FStoryPose> FStoryPlaces::List(const TCHAR* Group) const
{
	TArray<FStoryPose> Out;
	for (const TSharedPtr<FJsonObject>& Item : StoryJson::Children(*Root, Group)) Out.Add(Pose(*Item));
	return Out;
}
