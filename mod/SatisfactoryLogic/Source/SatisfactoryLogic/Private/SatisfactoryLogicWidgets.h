// Small pieces shared by the windows of the mod. Everything is drawn with flat colours and the engine's own font, so no
// texture or style of the game is needed.

#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateColorBrush.h"
#include "Input/Reply.h"
#include "Styling/CoreStyle.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace SlgWidgets
{
	inline const FLinearColor TextColor(0.92f, 0.92f, 0.92f);
	inline const FLinearColor DimColor(0.6f, 0.6f, 0.62f);
	inline const FLinearColor HeadingColor(1.0f, 0.62f, 0.2f);
	inline const FLinearColor OnColor(0.35f, 0.95f, 0.4f);
	inline const FLinearColor WarningColor(1.0f, 0.78f, 0.3f);
	inline const FLinearColor ChosenColor(1.0f, 0.55f, 0.1f);
	inline const FLinearColor BackColor(0.03f, 0.03f, 0.04f, 0.96f);

	inline const FSlateBrush* FlatBrush()
	{
		static const FSlateColorBrush Brush(FLinearColor::White);
		return &Brush;
	}

	inline FSlateFontInfo Font(const ANSICHAR* Typeface, int32 Size)
	{
		return FCoreStyle::GetDefaultFontStyle(Typeface, Size);
	}

	inline TSharedRef<STextBlock> Text(const FString& Words, const FLinearColor& Color = TextColor, int32 Size = 11,
		const ANSICHAR* Typeface = "Regular")
	{
		return SNew(STextBlock)
			.Text(FText::FromString(Words))
			.Font(Font(Typeface, Size))
			.ColorAndOpacity(FSlateColor(Color))
			.AutoWrapText(true);
	}

	inline TSharedRef<STextBlock> Heading(const FString& Words)
	{
		return Text(Words, HeadingColor, 11, "Bold");
	}

	/** A button; the chosen one of a row of choices is coloured. */
	inline TSharedRef<SButton> Button(const FString& Words, TFunction<void()> OnClick, bool bChosen = false, bool bEnabled = true)
	{
		return SNew(SButton)
			.Text(FText::FromString(Words))
			.IsEnabled(bEnabled)
			.ButtonColorAndOpacity(FSlateColor(bChosen ? ChosenColor : FLinearColor::White))
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); });
	}

	/** What the window frame needs from its content. */
	class SSlgPage : public SCompoundWidget
	{
	public:
		/** 4 times a second. */
		virtual void Refresh() {}
		/** False: what the page is about is gone, so the window closes. */
		virtual bool IsStillThere() const { return true; }
		/** Where the keyboard goes when the page opens; null: the window itself. */
		virtual TSharedPtr<SWidget> GetFocusTarget() const { return nullptr; }
	};
}
