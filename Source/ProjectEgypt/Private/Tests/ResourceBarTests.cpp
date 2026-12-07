#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Components/ProgressBar.h"
#include "ResourceBarWidget.h"
#include "ResourceComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FResourceBarTrailTest, "ProjectEgypt.UI.ResourceTrail",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FResourceBarTrailTest::RunTest(const FString& Parameters)
{
	UResourceBarWidget* Bar = NewObject<UResourceBarWidget>();
	Bar->ResourceProgressBar = NewObject<UProgressBar>(Bar);
	Bar->ResourceTrailBar = NewObject<UProgressBar>(Bar);
	UResourceComponent* Resource = NewObject<UResourceComponent>();
	Resource->UpdateResourceValue(100.f);
	Bar->SetTargetResourceComponent(Resource);
	const auto Tick = [&](float Seconds) { Bar->AdvanceTrail(Seconds); };
	const auto CheckPercent = [&](const TCHAR* Message, UProgressBar* Progress, float Expected)
	{
		TestTrue(Message, FMath::IsNearlyEqual(Progress->GetPercent(), Expected, 0.0001f));
	};

	CheckPercent(TEXT("Binding starts at the real value"), Bar->ResourceTrailBar, 1.f);
	Resource->UpdateResourceValue(-30.f);
	CheckPercent(TEXT("The colored fill loses health immediately"), Bar->ResourceProgressBar, 0.7f);
	CheckPercent(TEXT("White keeps the previous value"), Bar->ResourceTrailBar, 1.f);
	Tick(0.25f);
	Resource->UpdateResourceValue(-10.f);
	Bar->SetTargetResourceComponent(Resource);
	Tick(0.25f);
	CheckPercent(TEXT("Repeated losses retain the original half-second hold"), Bar->ResourceTrailBar, 1.f);
	Tick(0.1f);
	CheckPercent(TEXT("The trail drains after the hold"), Bar->ResourceTrailBar, 0.94f);
	Resource->UpdateResourceValue(-20.f);
	CheckPercent(TEXT("A mid-drain hit instantly changes the colored fill"), Bar->ResourceProgressBar, 0.4f);
	CheckPercent(TEXT("A mid-drain hit never jumps the trail backward"), Bar->ResourceTrailBar, 0.94f);
	Tick(0.1f);
	CheckPercent(TEXT("A mid-drain hit neither pauses nor restarts the drain"), Bar->ResourceTrailBar, 0.88f);
	Resource->UpdateResourceValue(0.f);
	Tick(1.f);
	CheckPercent(TEXT("The trail catches up exactly without overshooting"), Bar->ResourceTrailBar, 0.4f);
	Resource->UpdateResourceValue(-10.f);
	Tick(0.4f);
	CheckPercent(TEXT("A loss after catch-up starts a fresh hold"), Bar->ResourceTrailBar, 0.4f);
	Resource->UpdateResourceValue(60.f);
	CheckPercent(TEXT("Refills immediately raise the colored fill"), Bar->ResourceProgressBar, 0.9f);
	CheckPercent(TEXT("Refills never leave white below the colored fill"), Bar->ResourceTrailBar, 0.9f);

	Resource->UpdateResourceValue(-90.f);
	Tick(1.f);
	CheckPercent(TEXT("A long frame consumes only its remaining time draining"), Bar->ResourceTrailBar, 0.6f);
	Tick(2.f);
	CheckPercent(TEXT("The trail can reach empty"), Bar->ResourceTrailBar, 0.f);

	UResourceComponent* Mana = NewObject<UResourceComponent>();
	Mana->UpdateResourceValue(80.f);
	Bar->SetTargetResourceComponent(Mana);
	CheckPercent(TEXT("Changing targets initializes without an artificial loss"), Bar->ResourceTrailBar, 0.8f);
	Resource->UpdateResourceValue(20.f);
	CheckPercent(TEXT("The old component no longer drives this bar"), Bar->ResourceProgressBar, 0.8f);
	Mana->UpdateResourceValue(-20.f);
	CheckPercent(TEXT("Mana consumption uses the same instant foreground"), Bar->ResourceProgressBar, 0.6f);
	Tick(0.6f);
	CheckPercent(TEXT("Mana consumption uses the same delayed trail"), Bar->ResourceTrailBar, 0.74f);
	Bar->SetTargetResourceComponent(nullptr);
	CheckPercent(TEXT("Clearing the component clears the trail"), Bar->ResourceTrailBar, 0.f);
	CheckPercent(TEXT("Clearing the component clears the foreground"), Bar->ResourceProgressBar, 0.f);

	UResourceBarWidget* WithoutTrail = NewObject<UResourceBarWidget>();
	WithoutTrail->OnValueChanged(100.f, 100.f);
	WithoutTrail->OnValueChanged(50.f, 100.f);
	WithoutTrail->AdvanceTrail(1.f);
	TestTrue(TEXT("Existing widgets can run without the optional trail"), IsValid(WithoutTrail));
	return true;
}

#endif
