#include "GlyphDrawActor.h"

#include "Components/SceneComponent.h"
#include "Components/SplineComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Curves/CurveFloat.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "SceneView.h"
#include "TimerManager.h"

namespace
{
	constexpr int32 CapSegments = 12;

	void UpdateCap(TArray<FVector>& Vertices, int32 FirstVertex, const FVector& Left,
		const FVector& Right, const FVector& Forward, bool bStart)
	{
		const FVector Center = (Left + Right) * 0.5f;
		const FVector Side = (Left - Right) * 0.5f;
		const FVector Tip = Forward.GetSafeNormal() * Side.Size() * (bStart ? -1.f : 1.f);
		Vertices[FirstVertex] = Center;
		for (int32 Index = 0; Index <= CapSegments; ++Index)
		{
			const float Angle = PI * float(Index) / CapSegments;
			Vertices[FirstVertex + Index + 1] = Center + Side * FMath::Cos(Angle) + Tip * FMath::Sin(Angle);
		}
	}

	int32 AddCap(TArray<FVector>& Vertices, TArray<int32>& Triangles, TArray<FVector>& Normals,
		TArray<FVector2D>& UVs, TArray<FVector2D>& EdgeUVs, const FVector& Left, const FVector& Right,
		const FVector& Forward, bool bStart)
	{
		const int32 FirstVertex = Vertices.Num();
		Vertices.AddZeroed(CapSegments + 2);
		UpdateCap(Vertices, FirstVertex, Left, Right, Forward, bStart);
		for (int32 Index = 0; Index < CapSegments + 2; ++Index)
		{
			Normals.Add(FVector::ForwardVector);
			UVs.Add(FVector2D(bStart ? 0.f : 1.f, 0.5f));
			const float Angle = PI * float(Index - 1) / CapSegments;
			EdgeUVs.Add(Index == 0 ? FVector2D::ZeroVector : FVector2D(FMath::Sin(Angle), FMath::Cos(Angle)));
		}
		for (int32 Index = 0; Index < CapSegments; ++Index)
		{
			Triangles.Append({ FirstVertex, FirstVertex + Index + (bStart ? 2 : 1),
				FirstVertex + Index + (bStart ? 1 : 2) });
		}
		return FirstVertex;
	}
}

AGlyphDrawActor::AGlyphDrawActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("GlyphRoot"));
	StrokeMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("StrokeMesh"));
	StrokeMesh->SetupAttachment(RootComponent);
	StrokeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StrokeMesh->SetGenerateOverlapEvents(false);
	StrokeMesh->SetCanEverAffectNavigation(false);
	StrokeMesh->SetCastShadow(false);
	StrokeMesh->SetReceivesDecals(false);
	StrokeNames = { TEXT("Stroke01"), TEXT("Stroke02"), TEXT("Stroke03"), TEXT("Stroke04") };
	for (FName Name : StrokeNames)
	{
		FGlyphStrokeSettings& Settings = StrokeSettings.AddDefaulted_GetRef();
		Settings.SplineName = Name;
		if (Name == TEXT("Stroke02")) Settings.EndWidth = 1.f;
	}
}

void AGlyphDrawActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildStrokeMeshes();
	UpdateDrawing(PreviewProgress);
}

void AGlyphDrawActor::BeginPlay()
{
	Super::BeginPlay();
	BuildStrokeMeshes();
	UpdateDrawing(0.f);
	if (!bDrawOnBeginPlay) return;
	if (DrawDelay > 0.f)
	{
		GetWorldTimerManager().SetTimer(DrawDelayTimer,
			FTimerDelegate::CreateWeakLambda(this, [this]() { StartDrawing(); }), DrawDelay, false);
	}
	else StartDrawing();
}

void AGlyphDrawActor::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(DrawDelayTimer);
	Super::EndPlay(Reason);
}

void AGlyphDrawActor::StartDrawing(float Duration)
{
	GetWorldTimerManager().ClearTimer(DrawDelayTimer);
	BuildStrokeMeshes();
	if (StrokeMaterial)
	{
		StrokeInstance = UMaterialInstanceDynamic::Create(StrokeMaterial, this);
		StrokeInstance->SetScalarParameterValue(TEXT("GlyphOpacity"), 1.f);
		for (int32 Index = 0; Index < StrokeMesh->GetNumSections(); ++Index) StrokeMesh->SetMaterial(Index, StrokeInstance);
	}
	DrawElapsed = 0.f;
	bWorldFading = false;
	ActiveDrawDuration = Duration < 0.f ? TotalDrawTime : Duration;
	UpdateDrawing(ActiveDrawDuration > 0.f ? 0.f : 1.f);
	bIsDrawing = ActiveDrawDuration > 0.f && TotalLength > UE_KINDA_SMALL_NUMBER;
	SetActorTickEnabled(bIsDrawing || bCameraPresentation);
}

void AGlyphDrawActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// camera presentation keeps its timing while the fight slows down
	if (bCameraPresentation) DeltaSeconds = GetWorld()->GetTime().GetDeltaRealTimeSeconds();
	if (bIsDrawing)
	{
		DrawElapsed += DeltaSeconds;
		UpdateDrawing(ActiveDrawDuration > 0.f ? DrawElapsed / ActiveDrawDuration : 1.f);
		if (DrawElapsed >= ActiveDrawDuration) bIsDrawing = false;
	}
	if (bWorldFading)
	{
		WorldFadeElapsed += DeltaSeconds;
		const float Alpha = FMath::Clamp(WorldFadeElapsed / FMath::Max(0.01f, FadeOutTime), 0.f, 1.f);
		if (StrokeInstance) StrokeInstance->SetScalarParameterValue(TEXT("GlyphOpacity"), 1.f - FMath::SmoothStep(0.f, 1.f, Alpha));
		if (Alpha >= 1.f) Destroy();
	}
	else if (bCameraPresentation) UpdateCameraPresentation(DeltaSeconds);
	else if (!bIsDrawing) SetActorTickEnabled(false);
}

void AGlyphDrawActor::FadeOut()
{
	if (bWorldFading) return;
	bIsDrawing = false;
	bWorldFading = true;
	WorldFadeElapsed = 0.f;
	SetActorTickEnabled(true);
}

void AGlyphDrawActor::SetDrawProgress(float Progress)
{
	GetWorldTimerManager().ClearTimer(DrawDelayTimer);
	bIsDrawing = false;
	SetActorTickEnabled(bCameraPresentation);
	UpdateDrawing(Progress);
}

bool AGlyphDrawActor::LeaveGroundImprint(UMaterialInterface* Material, float Lifetime, float FadeDuration)
{
	if (!Material || Lifetime <= 0.f || bCameraPresentation) return false;
	bWorldFading = false;
	SetDrawProgress(1.f);
	StrokeMaterial = Material;
	StrokeInstance = UMaterialInstanceDynamic::Create(Material, this);
	StrokeInstance->SetScalarParameterValue(TEXT("GlyphOpacity"), 1.f);
	for (int32 Index = 0; Index < StrokeMesh->GetNumSections(); ++Index) StrokeMesh->SetMaterial(Index, StrokeInstance);
	FadeOutTime = FMath::Clamp(FadeDuration, 0.01f, Lifetime);
	const float HoldTime = Lifetime - FadeOutTime;
	SetLifeSpan(Lifetime + 0.1f);
	if (HoldTime > UE_KINDA_SMALL_NUMBER)
	{
		GetWorldTimerManager().SetTimer(DrawDelayTimer, this, &AGlyphDrawActor::FadeOut, HoldTime, false);
	}
	else FadeOut();
	return true;
}

void AGlyphDrawActor::RebuildDrawing()
{
	BuildStrokeMeshes();
	UpdateDrawing(PreviewProgress);
}

void AGlyphDrawActor::BeginCameraPresentation(APlayerController* Player)
{
	SetTickGroup(TG_PostUpdateWork);
	PresentationPlayer = Player;
	bCameraPresentation = true;
	bPresentationReturning = false;
	bPresentationCompleted = false;
	PresentationElapsed = PresentationWeight = PresentationStartWeight = 0.f;
	bDrawOnBeginPlay = false;
	SetActorHiddenInGame(true);
	StrokeMesh->SetOnlyOwnerSee(true);
	SetActorTickEnabled(true);
}

void AGlyphDrawActor::EndCameraPresentation(bool bCompleted)
{
	if (!bCameraPresentation || bPresentationReturning) return;
	bIsDrawing = false;
	if (bCompleted) UpdateDrawing(1.f);
	else SetActorHiddenInGame(true);
	bPresentationCompleted = bCompleted;
	bPresentationReturning = true;
	PresentationStartWeight = PresentationWeight;
	PresentationElapsed = 0.f;
	SetActorTickEnabled(true);
}

void AGlyphDrawActor::BeginDeathPresentation(APlayerController* Player, UMaterialInterface* BackdropMaterial, float FadeDuration)
{
	BeginCameraPresentation(Player);
	bDeathPresentation = true;
	DeathFadeDuration = FMath::Max(0.01f, FadeDuration);
	StrokeMesh->SetTranslucentSortPriority(10001);
	if (BackdropMaterial)
	{
		DeathBackdrop = NewObject<UProceduralMeshComponent>(this, TEXT("DeathBackdrop"));
		DeathBackdrop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DeathBackdrop->SetCastShadow(false);
		DeathBackdrop->SetCanEverAffectNavigation(false);
		DeathBackdrop->SetOnlyOwnerSee(true);
		DeathBackdrop->SetTranslucentSortPriority(10000);
		DeathBackdrop->RegisterComponent();
		DeathBackdropInstance = UMaterialInstanceDynamic::Create(BackdropMaterial, this);
		DeathBackdropInstance->SetScalarParameterValue(TEXT("BackdropOpacity"), 0.f);
		DeathBackdrop->SetMaterial(0, DeathBackdropInstance);
	}
	StartDrawing();
}

void AGlyphDrawActor::UpdateCameraPresentation(float DeltaSeconds)
{
	APlayerController* Player = PresentationPlayer.Get();
	APlayerCameraManager* Camera = Player ? Player->PlayerCameraManager : nullptr;
	if (!Player || !Camera || !Player->IsLocalController())
	{
		Destroy();
		return;
	}
	PresentationElapsed += FMath::Max(0.f, DeltaSeconds);
	const float Duration = bPresentationReturning ? DimBlendOutTime : DimBlendInTime;
	const float Alpha = FMath::Clamp(PresentationElapsed / FMath::Max(0.01f, Duration), 0.f, 1.f);
	const float Ease = Alpha * Alpha * (3.f - 2.f * Alpha);
	PresentationWeight = bPresentationReturning ? FMath::Lerp(PresentationStartWeight, 0.f, Ease) : Ease;
	if (!bDeathPresentation && PresentationWeight > UE_KINDA_SMALL_NUMBER && SceneDimAmount > 0.f)
	{
		// this blend lasts one frame; the camera clears it before its next update
		FPostProcessSettings Dim;
		Dim.bOverride_SceneColorTint = true;
		const float Brightness = 1.f - FMath::Clamp(SceneDimAmount, 0.f, 0.5f);
		Dim.SceneColorTint = FLinearColor(Brightness, Brightness, Brightness, 1.f);
		Camera->AddCachedPPBlend(Dim, PresentationWeight, VTBlendOrder_Override);
	}
	const float FadeAlpha = bPresentationReturning ? FMath::Clamp(
		(PresentationElapsed - CompletedHoldTime) / FMath::Max(0.01f, FadeOutTime), 0.f, 1.f) : 0.f;
	if (StrokeInstance) StrokeInstance->SetScalarParameterValue(TEXT("GlyphOpacity"), 1.f - FMath::SmoothStep(0.f, 1.f, FadeAlpha));
	if (bPresentationReturning && Alpha >= 1.f && (!bPresentationCompleted || FadeAlpha >= 1.f))
	{
		Destroy();
		return;
	}
	const bool bShow = !bPresentationReturning || (bPresentationCompleted && FadeAlpha < 1.f);
	SetActorHiddenInGame(!bShow);
	if (!bShow || !GlyphBounds.IsValid) return;
	ULocalPlayer* LocalPlayer = Player->GetLocalPlayer();
	FSceneViewProjectionData Projection;
	if (!LocalPlayer || !LocalPlayer->ViewportClient || !LocalPlayer->ViewportClient->Viewport ||
		!LocalPlayer->GetProjectionData(LocalPlayer->ViewportClient->Viewport, Projection))
	{
		SetActorHiddenInGame(true);
		return;
	}
	FVector ViewLocation;
	FRotator ViewRotation;
	Player->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FQuat View = ViewRotation.Quaternion();
	const FVector Forward = View.GetForwardVector();
	const FVector Right = View.GetRightVector();
	const FVector Up = View.GetUpVector();
	const float Distance = FMath::Max(40.f, Camera->GetCameraCacheView().GetFinalPerspectiveNearClipPlane() + 15.f);
	const float HalfWidth = Distance / FMath::Max(0.01, FMath::Abs(Projection.ProjectionMatrix.M[0][0]));
	const float HalfHeight = Distance / FMath::Max(0.01, FMath::Abs(Projection.ProjectionMatrix.M[1][1]));
	if (bDeathPresentation && DeathBackdrop && DeathBackdropInstance)
	{
		// the black layer sits behind the glyph and leaves menus above the scene
		const float W = HalfWidth * 1.2f;
		const float H = HalfHeight * 1.2f;
		const TArray<FVector> Vertices = { FVector(0,-W,-H), FVector(0,W,-H), FVector(0,W,H), FVector(0,-W,H) };
		if (DeathBackdrop->GetNumSections() == 0)
		{
			DeathBackdrop->CreateMeshSection_LinearColor(0, Vertices, {0,2,1,0,3,2}, {}, {}, {}, {}, false);
		}
		else DeathBackdrop->UpdateMeshSection_LinearColor(0, Vertices, {}, {}, {}, {});
		DeathBackdrop->SetWorldTransform(FTransform(View, ViewLocation + Forward * (Distance + 2.f)));
		DeathBackdropInstance->SetScalarParameterValue(TEXT("BackdropOpacity"),
			FMath::SmoothStep(0.f, 1.f, FMath::Clamp(PresentationElapsed / DeathFadeDuration, 0.f, 1.f)));
	}
	const FVector Size = GlyphBounds.GetSize();
	const float Scale = FMath::Min(2.f * HalfHeight * FMath::Clamp(ScreenHeight, 0.1f, 0.85f) / FMath::Max(1.f, float(Size.Z)),
		2.f * HalfWidth * 0.76f / FMath::Max(1.f, float(Size.Y)));
	const float MarginX = FMath::Max(0.f, 0.46f - Size.Y * Scale / (4.f * HalfWidth));
	const float MarginY = FMath::Max(0.f, 0.46f - Size.Z * Scale / (4.f * HalfHeight));
	const FVector Anchor = ViewLocation + Forward * Distance + Right * (FMath::Clamp(ScreenOffset.X, -MarginX, MarginX) * 2.f * HalfWidth) +
		Up * (FMath::Clamp(ScreenOffset.Y, -MarginY, MarginY) * 2.f * HalfHeight);
	// local negative y is the right side of the authored symbol
	const FQuat Facing = FRotationMatrix::MakeFromXZ(-Forward, Up).ToQuat();
	SetActorTransform(FTransform(Facing, Anchor - Facing.RotateVector(GlyphBounds.GetCenter() * Scale), FVector(Scale)));
}

void AGlyphDrawActor::BuildStrokeMeshes()
{
	StrokeMesh->ClearAllMeshSections();
	StrokePaths.Reset();
	TotalLength = 0.f;
	TotalDrawTime = 0.f;
	GlyphBounds.Init();
	TInlineComponentArray<USplineComponent*> Splines(this);
	const FTransform MeshTransform = StrokeMesh->GetComponentTransform();
	const FVector Normal = FVector::ForwardVector;
	for (FName Name : StrokeNames)
	{
		USplineComponent* Spline = nullptr;
		for (USplineComponent* Candidate : Splines)
		{
			if (Candidate->GetFName() == Name)
			{
				Spline = Candidate;
				break;
			}
		}
		if (!Spline || Spline->GetNumberOfSplinePoints() < 2) continue;
		const float Length = Spline->GetSplineLength();
		if (Length <= UE_KINDA_SMALL_NUMBER) continue;
		const FGlyphStrokeSettings* Settings = StrokeSettings.FindByPredicate(
			[Name](const FGlyphStrokeSettings& Entry) { return Entry.SplineName == Name; });

		TArray<float> Distances;
		Distances.Add(0.f);
		// keep each corner, with extra samples for curves and width changes
		for (int32 Point = 1; Point < Spline->GetNumberOfSplinePoints(); ++Point)
		{
			const float Start = Spline->GetDistanceAlongSplineAtSplinePoint(Point - 1);
			const float End = Spline->GetDistanceAlongSplineAtSplinePoint(Point);
			const int32 Steps = FMath::Max(1, FMath::CeilToInt((End - Start) / FMath::Max(0.1f, SampleSpacing)));
			for (int32 Step = 1; Step <= Steps; ++Step)
			{
				const float Distance = FMath::Lerp(Start, End, float(Step) / Steps);
				if (Distance - Distances.Last() > UE_KINDA_SMALL_NUMBER) Distances.Add(Distance);
			}
		}
		if (Distances.Num() < 2) continue;

		FStrokePath& Path = StrokePaths.AddDefaulted_GetRef();
		Path.DrawTime = Settings ? FMath::Max(0.f, Settings->DrawTime) : -1.f;
		Path.PauseBefore = Settings ? FMath::Max(0.f, Settings->PauseBefore) : 0.f;
		Path.Length = Length;
		TotalLength += Length;
		TArray<FVector> Centers;
		for (float Distance : Distances)
		{
			Centers.Add(MeshTransform.InverseTransformPosition(
				Spline->GetLocationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World)));
		}

		TArray<int32> Triangles;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
		TArray<FVector2D> EdgeUVs;
		for (int32 Index = 0; Index < Distances.Num(); ++Index)
		{
			const FVector Before = (Centers[Index] - Centers[FMath::Max(0, Index - 1)]).GetSafeNormal();
			const FVector After = (Centers[FMath::Min(Index + 1, Centers.Num() - 1)] - Centers[Index]).GetSafeNormal();
			const FVector PreviousSide = FVector::CrossProduct(Normal, Index == 0 ? After : Before).GetSafeNormal();
			const FVector NextSide = FVector::CrossProduct(Normal, Index == Centers.Num() - 1 ? Before : After).GetSafeNormal();
			FVector Side = (PreviousSide + NextSide).GetSafeNormal();
			if (Side.IsNearlyZero()) Side = NextSide;
			const float CornerScale = 1.f / FMath::Max(0.25f, FMath::Abs(FVector::DotProduct(Side, NextSide)));
			const float Position = Distances[Index] / Length;
			const float PointWidth = FMath::Max(0.f, Spline->GetScaleAtDistanceAlongSpline(Distances[Index]).Y);
			const UCurveFloat* BrushCurve = Settings && Settings->WidthCurve ? Settings->WidthCurve.Get() : WidthCurve.Get();
			float BrushWidth = BrushCurve ? FMath::Max(0.f, BrushCurve->GetFloatValue(Position)) : 1.f;
			if (Settings)
			{
				BrushWidth *= FMath::Max(0.f, Settings->WidthMultiplier);
				const float Taper = FMath::Min(FMath::Max(0.f, Settings->TaperLength), Length * 0.5f);
				if (Taper > UE_KINDA_SMALL_NUMBER)
				{
					BrushWidth *= FMath::Lerp(FMath::Max(0.f, Settings->StartWidth), 1.f,
						FMath::SmoothStep(0.f, 1.f, Distances[Index] / Taper));
					BrushWidth *= FMath::Lerp(FMath::Max(0.f, Settings->EndWidth), 1.f,
						FMath::SmoothStep(0.f, 1.f, (Length - Distances[Index]) / Taper));
				}
			}
			const FVector Offset = Side * CornerScale * FMath::Max(0.1f, StrokeWidth) * PointWidth * BrushWidth * 0.5f;
			const float NoisePosition = Distances[Index] / FMath::Max(0.1f, EdgeDetailLength) + StrokePaths.Num() * 31.7f;
			const float Roughness = FMath::Clamp(EdgeRoughness, 0.f, 0.3f);
			FStrokeSample& Sample = Path.Samples.AddDefaulted_GetRef();
			Sample.Distance = Distances[Index];
			Sample.Left = Centers[Index] - Offset * (1.f + Roughness * FMath::PerlinNoise1D(NoisePosition));
			Sample.Right = Centers[Index] + Offset * (1.f + Roughness * FMath::PerlinNoise1D(NoisePosition + 13.4f));
			Path.Vertices.Add(Sample.Left);
			Path.Vertices.Add(Sample.Right);
			Normals.Add(Normal);
			Normals.Add(Normal);
			UVs.Add(FVector2D(Position, 0.f));
			UVs.Add(FVector2D(Position, 1.f));
			EdgeUVs.Add(FVector2D(0.f, -1.f));
			EdgeUVs.Add(FVector2D(0.f, 1.f));
			if (Index > 0)
			{
				const int32 Vertex = Index * 2;
				Triangles.Append({ Vertex - 2, Vertex, Vertex - 1, Vertex - 1, Vertex, Vertex + 1 });
			}
		}
		if (bRoundEnds)
		{
			AddCap(Path.Vertices, Triangles, Normals, UVs, EdgeUVs, Path.Samples[0].Left, Path.Samples[0].Right,
				Centers[1] - Centers[0], true);
			Path.EndCapVertex = AddCap(Path.Vertices, Triangles, Normals, UVs, EdgeUVs, Path.Samples.Last().Left,
				Path.Samples.Last().Right, Centers.Last() - Centers[Centers.Num() - 2], false);
		}
		const int32 Section = StrokePaths.Num() - 1;
		StrokeMesh->CreateMeshSection_LinearColor(Section, Path.Vertices, Triangles, Normals, UVs, EdgeUVs,
			TArray<FVector2D>(), TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		StrokeMesh->SetMaterial(Section, StrokeMaterial);
		for (const FVector& Vertex : Path.Vertices) GlyphBounds += Vertex;
	}
	for (FStrokePath& Path : StrokePaths)
	{
		if (Path.DrawTime < 0.f) Path.DrawTime = FMath::Max(0.f, DrawDuration) * Path.Length / TotalLength;
		Path.StartTime = TotalDrawTime + Path.PauseBefore;
		TotalDrawTime = Path.StartTime + Path.DrawTime;
	}
}

void AGlyphDrawActor::UpdateDrawing(float Progress)
{
	Progress = FMath::Clamp(Progress, 0.f, 1.f);
	const float Time = TotalDrawTime * Progress;
	for (int32 Section = 0; Section < StrokePaths.Num(); ++Section)
	{
		FStrokePath& Path = StrokePaths[Section];
		const float StrokeProgress = Path.DrawTime > UE_KINDA_SMALL_NUMBER ?
			FMath::Clamp((Time - Path.StartTime) / Path.DrawTime, 0.f, 1.f) : (Time >= Path.StartTime ? 1.f : 0.f);
		const float DrawDistance = Progress >= 1.f ? Path.Length : (Progress <= 0.f ? 0.f : Path.Length * StrokeProgress);
		if (FMath::IsNearlyEqual(DrawDistance, Path.LastDrawDistance)) continue;
		Path.LastDrawDistance = DrawDistance;
		StrokeMesh->SetMeshSectionVisible(Section, DrawDistance > UE_KINDA_SMALL_NUMBER);
		if (DrawDistance <= UE_KINDA_SMALL_NUMBER) continue;

		int32 Head = 0;
		while (Head + 1 < Path.Samples.Num() && Path.Samples[Head + 1].Distance <= DrawDistance) ++Head;
		const FStrokeSample& Previous = Path.Samples[Head];
		const FStrokeSample& Next = Path.Samples[FMath::Min(Head + 1, Path.Samples.Num() - 1)];
		const float Span = Next.Distance - Previous.Distance;
		const float Alpha = Span > UE_KINDA_SMALL_NUMBER ? (DrawDistance - Previous.Distance) / Span : 0.f;
		const FVector HeadLeft = FMath::Lerp(Previous.Left, Next.Left, Alpha);
		const FVector HeadRight = FMath::Lerp(Previous.Right, Next.Right, Alpha);
		for (int32 Index = 0; Index < Path.Samples.Num(); ++Index)
		{
			const FStrokeSample& Sample = Path.Samples[Index];
			Path.Vertices[Index * 2] = Sample.Distance <= DrawDistance ? Sample.Left : HeadLeft;
			Path.Vertices[Index * 2 + 1] = Sample.Distance <= DrawDistance ? Sample.Right : HeadRight;
		}
		if (Path.EndCapVertex != INDEX_NONE)
		{
			const int32 TangentStart = FMath::Min(Head, Path.Samples.Num() - 2);
			const FStrokeSample& From = Path.Samples[TangentStart];
			const FStrokeSample& To = Path.Samples[TangentStart + 1];
			UpdateCap(Path.Vertices, Path.EndCapVertex, HeadLeft, HeadRight,
				(To.Left + To.Right) - (From.Left + From.Right), false);
		}
		StrokeMesh->UpdateMeshSection_LinearColor(Section, Path.Vertices, TArray<FVector>(),
			TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>());
	}
}
