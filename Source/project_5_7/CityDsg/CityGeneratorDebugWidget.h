#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class ACityGenerator;

class SCityGeneratorDebugWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SCityGeneratorDebugWidget) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ACityGenerator>, CityGenerator)
	SLATE_END_ARGS()

void Construct(const FArguments& InArgs);
};