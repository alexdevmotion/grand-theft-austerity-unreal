#pragma once

#include "UiPrint.h"
#include "UiStage.h"

/** What every paper and console shares. The rules are in docs/panels.md: Story decides, this draws and reports. */
class FUiPanel : public FUiScreen
{
public:
	FUiPanel(FName InPanel, const FString& InModel);
	virtual FName Name() const override { return TEXT("panel"); }
	virtual void Open() override;
	virtual void Tick(float Seconds) override;
	virtual void Paint(FUi& Ui) final;
	virtual void Activate(FName Id) override;
	virtual void Back() override;
	virtual bool Key(const FKey& Key, bool bRepeat) override;
	/** Story locks the player for as long as the panel is open. */
	virtual bool Locks() const override { return false; }
	virtual bool AutoFocus() const override { return !bArm; }

protected:
	struct FChoice
	{
		FName Item;
		FString Id, Title, TitleEnglish, Detail, Badge;
		bool bEnabled = true;
		/** Tried on, not paid. */
		bool bSelected = false;
	};

	FName Panel;
	UiJson::FObject Model;
	UiJson::FObject Print;
	FString Issuer, Title, TitleEnglish, Speaker, Text, English, Struck, Balance, Message, MessageEnglish, Tone;
	TArray<FChoice> Choices;
	int32 Rev = 0;
	bool bCancel = true;
	bool bArm = false;
	/** Seconds since the last model. */
	float ModelAge = 0;
	float ModelBefore = 0;
	bool bEnglish = true;
	bool bStampHeard = false;

	virtual void Read() {}
	/** The world is already dimmed. */
	virtual void Draw(FUi& Ui) = 0;
	/** How much of the city shows through, 0 to 1. */
	virtual float Dim() const { return 0.5f; }

	void Send(const FString& Act, const FString& Id = FString(), int32 Side = -1);
	/** One with fields of its own. */
	void Send(const FString& Act, std::initializer_list<TPair<FString, TSharedPtr<FJsonValue>>> Fields);

	// Pieces of a form. Each returns its height.
	float PaintChoices(FUi& Ui, float X, float Y, float Width, bool bDraw = true);
	/** Letterhead and heading. */
	float PaintHead(FUi& Ui, float X, float Y, float Width, float Size = 70, bool bDraw = true);
	/** Who is speaking and what they say. */
	float PaintSpeech(FUi& Ui, float X, float Y, float Width, float Size = 22, bool bDraw = true);
	/** The reply to the last answer. */
	float PaintMessage(FUi& Ui, float X, float Y, float Width, bool bDraw = true);
	void PaintKeys(FUi& Ui, float X, float Y, EUiAlign Align = EUiAlign::Left, const FString& AcceptLabel = TEXT("Choose"));
	/** Sideways shake after a wrong answer. */
	float Shake() const;
	/** 0 to 1 while the paper lands. */
	float Drop(float Delay = 0) const;

private:
	void Load(const FString& Json);
	void OnUpdated(FName Which, const FString& Json);
	void OnClosed(FName Which, const FString& Json);
};
