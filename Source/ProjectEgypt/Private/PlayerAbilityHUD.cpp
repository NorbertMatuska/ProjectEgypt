#include "PlayerAbilityComponent.h"
#include "SetCharacter.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "HAL/PlatformTime.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/CoreStyle.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElementTypes.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

struct FSpellSwitchIcon
{
	const FSlateBrush* Brush = nullptr;
	float Offset = 0.f;
	float Scale = 1.f;
	float Opacity = 1.f;
	float Cooldown = 0.f;
};

namespace
{
	void DrawOrbArc(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, float Radius,
		float Start, float Length, const FLinearColor& Color, float Thickness)
	{
		const FVector2D Centre = FVector2D(Geometry.GetLocalSize()) * 0.5;
		const int32 Segments = FMath::Clamp(FMath::CeilToInt(FMath::Abs(Length) * 20.f), 4, 128);
		TArray<FVector2D> Points;
		Points.Reserve(Segments + 1);
		for (int32 Index = 0; Index <= Segments; ++Index)
		{
			const float Angle = Start + Length * Index / Segments;
			Points.Add(Centre + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
		}
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, Thickness);
	}

	int32 PaintAbilityOrb(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry,
		const FSlateBrush* Brush, float Cooldown, bool bExecuteReady, float Opacity)
	{
		if (!Brush || Opacity <= 0.f) return Layer;
		const FVector2D Size(Geometry.GetLocalSize());
		const FVector2D Centre = Size * 0.5;
		const float Diameter = FMath::Min(Size.X, Size.Y);
		const float ImageScale = FMath::Min(Size.X / FMath::Max(1.f, Brush->ImageSize.X), Size.Y / FMath::Max(1.f, Brush->ImageSize.Y));
		const FVector2D ImageSize = FVector2D(Brush->ImageSize) * ImageScale;
		FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(ImageSize, FSlateLayoutTransform((Size - ImageSize) * 0.5)),
			Brush, ESlateDrawEffect::None, FLinearColor(1, 1, 1, Opacity));
		if (Cooldown > 0.f)
		{
			// the shadow clears clockwise, with a hand marking the remaining cooldown
			const float Remaining = FMath::Clamp(Cooldown, 0.f, 1.f);
			const float Angle = (1.f - Remaining) * 2.f * PI - HALF_PI;
			const float Radius = Diameter * 0.43f;
			const int32 Segments = FMath::Max(1, FMath::CeilToInt(Remaining * 96.f));
			TArray<FSlateVertex> Vertices;
			TArray<SlateIndex> Indices;
			Vertices.Reserve(Segments + 2);
			Indices.Reserve(Segments * 3);
			const FColor Shade = FLinearColor(0, 0, 0, 0.28f * Opacity).ToFColor(false);
			const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
			Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(Centre), FVector2f(0.5f, 0.5f), Shade));
			for (int32 Index = 0; Index <= Segments; ++Index)
			{
				const float Step = Angle + Remaining * 2.f * PI * Index / Segments;
				const FVector2D Point = Centre + FVector2D(FMath::Cos(Step), FMath::Sin(Step)) * Radius;
				Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(Point), FVector2f(0.5f, 0.5f), Shade));
				if (Index > 0) { Indices.Add(0); Indices.Add(Index); Indices.Add(Index + 1); }
			}
			const FSlateResourceHandle Resource = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
			FSlateDrawElement::MakeCustomVerts(Out, Layer + 1, Resource, Vertices, Indices, nullptr, 0, 0);
			TArray<FVector2D> Hand = { Centre, Centre + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius };
			FSlateDrawElement::MakeLines(Out, Layer + 2, Geometry.ToPaintGeometry(), Hand, ESlateDrawEffect::None,
				FLinearColor(0.9f, 0.96f, 1.f, 0.85f * Opacity), true, 1.5f);
		}
		if (bExecuteReady)
		{
			const double Time = FPlatformTime::Seconds();
			const float Pulse = 0.7f + 0.3f * FMath::Sin(Time * 4.f);
			const float Radius = Diameter * 0.46f;
			DrawOrbArc(Out, Layer + 3, Geometry, Radius, 0.f, 2.f * PI, FLinearColor(0.25f, 0.65f, 1.f, 0.28f * Pulse * Opacity), 2.f);
			const float Rotation = FMath::Fmod(Time * 1.8, 2.0 * PI) - HALF_PI;
			for (int32 Arc = 0; Arc < 2; ++Arc)
			{
				const float Start = Rotation + Arc * PI;
				const float Length = Arc == 0 ? 1.1f : 0.65f;
				DrawOrbArc(Out, Layer + 4, Geometry, Radius, Start, Length, FLinearColor(0.1f, 0.45f, 1.f, 0.1f * Pulse * Opacity), 10.f);
				DrawOrbArc(Out, Layer + 5, Geometry, Radius, Start, Length, FLinearColor(0.3f, 0.8f, 1.f, 0.3f * Pulse * Opacity), 5.f);
				DrawOrbArc(Out, Layer + 6, Geometry, Radius, Start, Length, FLinearColor(0.8f, 0.95f, 1.f, 0.95f * Pulse * Opacity), 2.f);
			}
		}
		return Layer + 7;
	}

	class SAbilityOrbFace : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SAbilityOrbFace) : _Image(nullptr), _Cooldown(0.f), _ReadyGlow(false), _SwitchIcons(TArray<FSpellSwitchIcon>()) {}
			SLATE_ATTRIBUTE(const FSlateBrush*, Image)
			SLATE_ATTRIBUTE(float, Cooldown)
			SLATE_ATTRIBUTE(bool, ReadyGlow)
			SLATE_ATTRIBUTE(TArray<FSpellSwitchIcon>, SwitchIcons)
		SLATE_END_ARGS()
		void Construct(const FArguments& Args)
		{
			Image = Args._Image;
			Cooldown = Args._Cooldown;
			ReadyGlow = Args._ReadyGlow;
			SwitchIcons = Args._SwitchIcons;
			ForceVolatile(true);
		}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(68.f, 68.f); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out,
			int32 Layer, const FWidgetStyle& Style, bool) const override
		{
			const TArray<FSpellSwitchIcon> Icons = SwitchIcons.Get();
			if (Icons.IsEmpty()) return PaintAbilityOrb(Out, Layer, Geometry, Image.Get(), Cooldown.Get(), ReadyGlow.Get(), Style.GetColorAndOpacityTint().A);
			const float Diameter = FMath::Min(Geometry.GetLocalSize().X, Geometry.GetLocalSize().Y);
			int32 TopLayer = Layer;
			for (const FSpellSwitchIcon& Icon : Icons)
			{
				const float Size = Diameter * Icon.Scale;
				const FVector2D Offset(Icon.Offset * (Diameter + 10.f) + (Diameter - Size) * 0.5f, (Diameter - Size) * 0.5f);
				const FGeometry IconGeometry = Geometry.MakeChild(FVector2D(Size, Size), FSlateLayoutTransform(Offset));
				TopLayer = PaintAbilityOrb(Out, TopLayer, IconGeometry, Icon.Brush, Icon.Cooldown, false, Icon.Opacity * Style.GetColorAndOpacityTint().A);
			}
			return TopLayer;
		}
	private:
		TAttribute<const FSlateBrush*> Image;
		TAttribute<float> Cooldown;
		TAttribute<bool> ReadyGlow;
		TAttribute<TArray<FSpellSwitchIcon>> SwitchIcons;
	};
}

const FSlateBrush* UPlayerAbilityComponent::GetAbilityIcon(EPlayerAbilityType Slot) const
{
	return GetAbilityIconForType(ResolveHUDAbility(Slot));
}

const FSlateBrush* UPlayerAbilityComponent::GetAbilityIconForType(EPlayerAbilityType Type) const
{
	if (const TObjectPtr<UMaterialInstanceDynamic>* Material = AbilityIconMaterials.Find(Type); Material && *Material)
	{
		(*Material)->SetScalarParameterValue(TEXT("Unavailable"), HasAbilityMana(Type) ? 0.f : 1.f);
	}
	return AbilityIconBrushes.Find(Type);
}

bool UPlayerAbilityComponent::IsAbilityIconAvailable(EPlayerAbilityType Type) const
{
	return CanActivateAbility(Type) && (Type != EPlayerAbilityType::Execute || (PlayerCharacter && IsValid(PlayerCharacter->GetLockOnTarget())));
}

float UPlayerAbilityComponent::GetAbilityIconCooldown(EPlayerAbilityType Type) const
{
	const FPlayerAbility* Ability = Abilities.Find(Type);
	return Ability && Ability->Cooldown > 0.f ? FMath::Clamp(GetCooldownRemaining(Type) / Ability->Cooldown, 0.f, 1.f) : 0.f;
}

double UPlayerAbilityComponent::GetSpellSwitchPhase(double Now) const
{
	const double Alpha = FMath::Clamp((Now - SpellSwitchStartedAt) / 0.2, 0.0, 1.0);
	return FMath::Lerp(SpellSwitchFrom, SpellSwitchTo, Alpha * Alpha * (3.0 - 2.0 * Alpha));
}

void UPlayerAbilityComponent::BeginSpellSwitch(EPlayerAbilityType Previous, EPlayerAbilityType Next)
{
	TArray<EPlayerAbilityType> Order;
	for (EPlayerAbilityType Type : { EPlayerAbilityType::Fireball, EPlayerAbilityType::JumpSlam, EPlayerAbilityType::SkyLaser, EPlayerAbilityType::PoisonSpit })
	{
		if (IsAbilityUnlocked(Type)) Order.Add(Type);
	}
	if (Order.Num() < 2 || !Order.Contains(Previous) || !Order.Contains(Next)) return;
	const double Now = FPlatformTime::Seconds();
	if (Now < SpellSwitchVisibleUntil && Order == SpellSwitchOrder)
	{
		SpellSwitchFrom = GetSpellSwitchPhase(Now);
		SpellSwitchTo += 1.0;
	}
	else
	{
		SpellSwitchOrder = Order;
		SpellSwitchFrom = Order.IndexOfByKey(Previous);
		const int32 Steps = (Order.IndexOfByKey(Next) - Order.IndexOfByKey(Previous) + Order.Num()) % Order.Num();
		SpellSwitchTo = SpellSwitchFrom + Steps;
	}
	SpellSwitchStartedAt = Now;
	SpellSwitchVisibleUntil = Now + 0.8;
}

TArray<FSpellSwitchIcon> UPlayerAbilityComponent::GetSpellSwitchIcons() const
{
	TArray<FSpellSwitchIcon> Icons;
	const double Now = FPlatformTime::Seconds();
	if (Now >= SpellSwitchVisibleUntil || SpellSwitchOrder.Num() < 2) return Icons;
	const double Phase = GetSpellSwitchPhase(Now);
	const int32 Count = SpellSwitchOrder.Num();
	const int32 First = FMath::FloorToInt(Phase);
	const float Visibility = FMath::Clamp((SpellSwitchVisibleUntil - Now) / 0.2, 0.0, 1.0);
	for (int32 Index = First - 1; Index <= First + Count; ++Index)
	{
		const float Offset = Index - Phase;
		if (Offset <= -1.f || Offset >= Count) continue;
		const EPlayerAbilityType Type = SpellSwitchOrder[(Index % Count + Count) % Count];
		const float Focus = FMath::Clamp(1.f - FMath::Abs(Offset), 0.f, 1.f);
		const float Edge = Offset < 0.f ? 1.f + Offset : FMath::Min(1.f, Count - Offset);
		FSpellSwitchIcon Icon;
		Icon.Brush = GetAbilityIconForType(Type);
		Icon.Offset = Offset;
		Icon.Scale = 0.78f + 0.22f * Focus;
		Icon.Opacity = (0.35f + 0.65f * Focus) * Edge * (Focus + (1.f - Focus) * Visibility);
		Icon.Cooldown = GetAbilityIconCooldown(Type);
		Icons.Add(Icon);
	}
	return Icons;
}

TSharedRef<SWidget> UPlayerAbilityComponent::CreateAbilityOrb(EPlayerAbilityType Slot, float Diameter)
{
	const TWeakObjectPtr<UPlayerAbilityComponent> WeakThis(this);
	return SNew(SBox).WidthOverride(Diameter).HeightOverride(Diameter)
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SAbilityOrbFace)
				.Image_Lambda([WeakThis, Slot]() -> const FSlateBrush*
				{
					return WeakThis.IsValid() ? WeakThis->GetAbilityIcon(Slot) : nullptr;
				})
				.Cooldown_Lambda([WeakThis, Slot]()
				{
					return WeakThis.IsValid() ? WeakThis->GetAbilityIconCooldown(WeakThis->ResolveHUDAbility(Slot)) : 0.f;
				})
				.ReadyGlow_Lambda([WeakThis, Slot]() { return WeakThis.IsValid() && Slot == EPlayerAbilityType::Execute && WeakThis->IsAbilityIconAvailable(Slot); })
				.SwitchIcons_Lambda([WeakThis, Slot]()
				{
					return WeakThis.IsValid() && Slot == EPlayerAbilityType::Fireball ? WeakThis->GetSpellSwitchIcons() : TArray<FSpellSwitchIcon>();
				})
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", Diameter >= 100.f ? 18 : 14))
			.ColorAndOpacity(FLinearColor::White).ShadowOffset(FVector2D(1.f, 1.f)).ShadowColorAndOpacity(FLinearColor::Black)
			.Text_Lambda([WeakThis, Slot]()
			{
				if (!WeakThis.IsValid()) return FText::GetEmpty();
				const EPlayerAbilityType Type = WeakThis->ResolveHUDAbility(Slot);
				return WeakThis->GetAbilityIcon(Slot) ? FText::GetEmpty() : GetAbilityDisplayName(Type);
			})
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, -8.f)
		[
			SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 14)).ColorAndOpacity(FLinearColor::White)
			.ShadowOffset(FVector2D(1.f, 1.f)).ShadowColorAndOpacity(FLinearColor::Black)
			.Text_Lambda([WeakThis, Slot]()
			{
				return WeakThis.IsValid() && WeakThis->PlayerCharacter ? WeakThis->PlayerCharacter->GetAbilityKeyText(Slot) : FText::GetEmpty();
			})
		]
	];
}

void UPlayerAbilityComponent::CreateAbilityHUD()
{
	if (AbilityHUD.IsValid() || !PlayerCharacter) return;
	APlayerController* PC = Cast<APlayerController>(PlayerCharacter->GetController());
	ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	UGameViewportClient* Viewport = LocalPlayer ? LocalPlayer->ViewportClient : nullptr;
	if (!Viewport) return;
	AbilityIconBrushes.Reset();
	AbilityIconMaterials.Reset();
	for (const auto& Entry : AbilityIcons)
	{
		UTexture2D* Texture = Entry.Value;
		if (!Texture) continue;
		FSlateBrush Brush;
		Brush.SetResourceObject(Texture);
		if (AbilityIconMaterial)
		{
			UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(AbilityIconMaterial, this);
			Material->SetTextureParameterValue(TEXT("IconTexture"), Texture);
			AbilityIconMaterials.Add(Entry.Key, Material);
			Brush.SetResourceObject(Material);
		}
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
		AbilityIconBrushes.Add(Entry.Key, MoveTemp(Brush));
	}
	const TWeakObjectPtr<UPlayerAbilityComponent> WeakThis(this);
	// keep the selected spell above execute, with heal beside its upper edge
	TSharedRef<SWidget> Orbs = SNew(SBox).WidthOverride(220.f).HeightOverride(208.f)
	[
		SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(0.f, 88.f, 0.f, 0.f)
		[CreateAbilityOrb(EPlayerAbilityType::Execute, 120.f)]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(144.f, 88.f, 0.f, 0.f)
		[CreateAbilityOrb(EPlayerAbilityType::Heal, 76.f)]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(6.f, 0.f, 0.f, 0.f)
		[CreateAbilityOrb(EPlayerAbilityType::Fireball, 68.f)]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(88.f, 26.f, 0.f, 0.f)
		[
			SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
			.Visibility_Lambda([WeakThis]()
			{
				return WeakThis.IsValid() && FPlatformTime::Seconds() < WeakThis->SpellSwitchVisibleUntil ? EVisibility::Hidden : EVisibility::HitTestInvisible;
			})
			.ColorAndOpacity(FLinearColor(0.8f, 0.82f, 0.9f)).ShadowOffset(FVector2D(1.f, 1.f)).ShadowColorAndOpacity(FLinearColor::Black)
			.Text(NSLOCTEXT("Abilities", "CycleHint", "TAB: cycle"))
		]
	];
	AbilityHUD = SNew(SOverlay).Visibility_Lambda([WeakThis]()
	{
		const UPlayerAbilityComponent* Self = WeakThis.Get();
		return Self && Self->PlayerCharacter && Self->PlayerCharacter->IsLocallyControlled() && !Self->PlayerCharacter->IsDead() &&
			!UGameplayStatics::IsGamePaused(Self) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
	})
	+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(24.f, 0.f, 0.f, 32.f)[Orbs]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, 86.f)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 16)).ShadowOffset(FVector2D(1.f, 1.f))
			.ShadowColorAndOpacity(FLinearColor::Black)
			.Text_Lambda([WeakThis]() { return WeakThis.IsValid() ? WeakThis->GetAbsorptionPrompt() : FText::GetEmpty(); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
		[
			SNew(SBox).WidthOverride(240.f).HeightOverride(6.f)
			.Visibility_Lambda([WeakThis]() { return WeakThis.IsValid() && WeakThis->IsAbsorbing() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[
				SNew(SProgressBar).FillColorAndOpacity(FLinearColor(0.65f, 0.2f, 1.f))
				.Percent_Lambda([WeakThis]() -> TOptional<float> { return WeakThis.IsValid() ? WeakThis->GetCastProgress(EPlayerAbilityType::Absorb) : 0.f; })
			]
		]
	];
	HUDPlayer = LocalPlayer;
	Viewport->AddViewportWidgetForPlayer(LocalPlayer, AbilityHUD.ToSharedRef(), 4);
}

void UPlayerAbilityComponent::RemoveAbilityHUD()
{
	if (AbilityHUD.IsValid() && HUDPlayer.IsValid() && HUDPlayer->ViewportClient)
	{
		HUDPlayer->ViewportClient->RemoveViewportWidgetForPlayer(HUDPlayer.Get(), AbilityHUD.ToSharedRef());
	}
	AbilityHUD.Reset();
	HUDPlayer.Reset();
	AbilityIconBrushes.Reset();
	AbilityIconMaterials.Reset();
	SpellSwitchVisibleUntil = 0;
}
