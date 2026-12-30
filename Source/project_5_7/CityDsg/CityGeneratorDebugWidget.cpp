#include "CityGeneratorDebugWidget.h"
#include "CityGenerator.h"
#include "Templates/Function.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

void SCityGeneratorDebugWidget::Construct(const FArguments& InArgs)
{
	TWeakObjectPtr<ACityGenerator> WeakGen = InArgs._CityGenerator;

	auto MakeToggle = [WeakGen](
		const FString& Label,
		TFunction<bool(const ACityGenerator*)> Getter,
		TFunction<void(ACityGenerator*, bool)> Setter) -> TSharedRef<SWidget>
	{
		return SNew(SCheckBox)
			.Padding(FMargin(6.0f, 1.0f, 0.0f, 1.0f))
			.IsChecked_Lambda([WeakGen, Getter]() -> ECheckBoxState
			{
				if (const ACityGenerator* Gen = WeakGen.Get())
				{
					return Getter(Gen) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
				}
				return ECheckBoxState::Unchecked;
			})
			.OnCheckStateChanged_Lambda([WeakGen, Setter](ECheckBoxState NewState)
			{
				if (ACityGenerator* Gen = WeakGen.Get())
				{
					Setter(Gen, NewState == ECheckBoxState::Checked);
				}
			})
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.ColorAndOpacity(FLinearColor::White)
			];
	};

	auto MakeButton = [WeakGen](
		const FString& Label,
		TFunction<void(ACityGenerator*)> Action) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.HAlign(HAlign_Center)
			.ContentPadding(FMargin(8.0f, 4.0f))
			.Text(FText::FromString(Label))
			.OnClicked_Lambda([WeakGen, Action]() -> FReply
			{
				if (ACityGenerator* Gen = WeakGen.Get())
				{
					Action(Gen);
				}
				return FReply::Handled();
			});
	};

	ChildSlot
	[
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(16.0f)
		[
			SNew(SBox)
			.WidthOverride(230.0f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.06f, 0.06f, 0.07f, 0.85f))
				.Padding(FMargin(12.0f))
				[
					SNew(SVerticalBox)

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("Spark DSG Controls")))
						.ColorAndOpacity(FLinearColor::White)
					]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
					[ MakeToggle(TEXT("Export Binary (.sparkdsg)"),
						[](const ACityGenerator* G) { return G->bExportBinaryFormat; },
						[](ACityGenerator* G, bool V) { G->bExportBinaryFormat = V; }) ]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
					[ MakeToggle(TEXT("Draw Debug After Export"),
						[](const ACityGenerator* G) { return G->DebugOptions.bDrawDebugAfterExport; },
						[](ACityGenerator* G, bool V) { G->DebugOptions.bDrawDebugAfterExport = V; }) ]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
					[ MakeToggle(TEXT("Show Bounding Boxes"),
						[](const ACityGenerator* G) { return G->DebugOptions.bShowBoundingBoxes; },
						[](ACityGenerator* G, bool V) { G->DebugOptions.bShowBoundingBoxes = V; }) ]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
					[ MakeToggle(TEXT("Show Next To"),
						[](const ACityGenerator* G) { return G->DebugOptions.bShowNextTo; },
						[](ACityGenerator* G, bool V) { G->DebugOptions.bShowNextTo = V; }) ]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
					[ MakeToggle(TEXT("Show Between"),
						[](const ACityGenerator* G) { return G->DebugOptions.bShowBetween; },
						[](ACityGenerator* G, bool V) { G->DebugOptions.bShowBetween = V; }) ]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 10.0f)
					[ MakeToggle(TEXT("Show Inside"),
						[](const ACityGenerator* G) { return G->DebugOptions.bShowInside; },
						[](ACityGenerator* G, bool V) { G->DebugOptions.bShowInside = V; }) ]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
					[ MakeButton(TEXT("Export Ground Truth"), [](ACityGenerator* G) { G->ExportGroundTruth(); }) ]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
					[ MakeButton(TEXT("Visualize Relations"), [](ACityGenerator* G) { G->VisualizeRelations(); }) ]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
					[ MakeButton(TEXT("Clear Debug"), [](ACityGenerator* G) { G->ClearDebugVisualization(); }) ]
				]
			]
		]
	];
}