#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GlyphDrawActor.generated.h"

class UCurveFloat;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class APlayerController;

USTRUCT(BlueprintType)
struct FGlyphStrokeSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stroke")
	FName SplineName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Timing", meta = (ClampMin = "0", Units = "s"))
	float DrawTime = 0.625f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Timing", meta = (ClampMin = "0", Units = "s"))
	float PauseBefore = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Brush", meta = (ClampMin = "0"))
	float WidthMultiplier = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Brush", meta = (ClampMin = "0"))
	float StartWidth = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Brush", meta = (ClampMin = "0"))
	float EndWidth = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Brush", meta = (ClampMin = "0", Units = "cm"))
	float TaperLength = 6.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Brush")
	TObjectPtr<UCurveFloat> WidthCurve;
};

UCLASS()
class PROJECTEGYPT_API AGlyphDrawActor : public AActor
{
	GENERATED_BODY()

public:
	AGlyphDrawActor();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category = "Glyph")
	void StartDrawing(float Duration = -1.f);

	UFUNCTION(BlueprintCallable, Category = "Glyph")
	void SetDrawProgress(float Progress);

	UFUNCTION(BlueprintPure, Category = "Glyph")
	float GetDrawingDuration() const { return TotalDrawTime; }

	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Glyph")
	void RebuildDrawing();
	UFUNCTION(BlueprintCallable, Category = "Glyph")
	void FadeOut();
	bool LeaveGroundImprint(UMaterialInterface* Material, float Lifetime, float FadeDuration);

	void BeginCameraPresentation(APlayerController* Player);
	void BeginDeathPresentation(APlayerController* Player, UMaterialInterface* BackdropMaterial, float FadeDuration);
	bool IsDeathFadeComplete() const { return bDeathPresentation && PresentationElapsed >= DeathFadeDuration; }
	void EndCameraPresentation(bool bCompleted);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Glyph")
	TObjectPtr<UProceduralMeshComponent> StrokeMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph")
	TObjectPtr<UMaterialInterface> StrokeMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph")
	TArray<FName> StrokeNames;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph", meta = (TitleProperty = "SplineName"))
	TArray<FGlyphStrokeSettings> StrokeSettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph", meta = (ClampMin = "0.1", Units = "cm"))
	float StrokeWidth = 4.f;

	// spline point scale y and this curve both affect the width
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph")
	TObjectPtr<UCurveFloat> WidthCurve;

	UPROPERTY()
	float DrawDuration = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph|Brush", meta = (ClampMin = "0.1", Units = "cm"))
	float SampleSpacing = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph|Brush", meta = (ClampMin = "0", ClampMax = "0.3"))
	float EdgeRoughness = 0.04f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph|Brush", meta = (ClampMin = "0.1", Units = "cm"))
	float EdgeDetailLength = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph|Brush")
	bool bRoundEnds = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph", meta = (ClampMin = "0", Units = "s"))
	float DrawDelay = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph")
	bool bDrawOnBeginPlay = false;

	UPROPERTY(EditAnywhere, Category = "Glyph", meta = (ClampMin = "0", ClampMax = "1"))
	float PreviewProgress = 1.f;

	UPROPERTY(EditAnywhere, Category = "Glyph|Presentation", meta = (ClampMin = "0.1", ClampMax = "0.85"))
	float ScreenHeight = 0.62f;

	// screen fractions, with positive x to the right and positive y upward
	UPROPERTY(EditAnywhere, Category = "Glyph|Presentation")
	FVector2D ScreenOffset = FVector2D(0.12f, 0.f);

	UPROPERTY(EditAnywhere, Category = "Glyph|Presentation", meta = (ClampMin = "0", ClampMax = "0.5"))
	float SceneDimAmount = 0.18f;

	UPROPERTY(EditAnywhere, Category = "Glyph|Presentation", meta = (ClampMin = "0.01", Units = "s"))
	float DimBlendInTime = 0.35f;

	UPROPERTY(EditAnywhere, Category = "Glyph|Presentation", meta = (ClampMin = "0.01", Units = "s"))
	float DimBlendOutTime = 0.4f;

	UPROPERTY(EditAnywhere, Category = "Glyph|Presentation", meta = (ClampMin = "0", Units = "s"))
	float CompletedHoldTime = 0.2f;

	UPROPERTY(EditAnywhere, Category = "Glyph|Presentation", meta = (ClampMin = "0.01", Units = "s"))
	float FadeOutTime = 0.55f;

private:
	struct FStrokeSample
	{
		float Distance = 0.f;
		FVector Left = FVector::ZeroVector;
		FVector Right = FVector::ZeroVector;
	};

	struct FStrokePath
	{
		TArray<FStrokeSample> Samples;
		TArray<FVector> Vertices;
		float StartTime = 0.f;
		float DrawTime = 0.f;
		float PauseBefore = 0.f;
		float Length = 0.f;
		float LastDrawDistance = -1.f;
		int32 EndCapVertex = INDEX_NONE;
	};

	void BuildStrokeMeshes();
	void UpdateDrawing(float Progress);
	void UpdateCameraPresentation(float DeltaSeconds);
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> StrokeInstance;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> DeathBackdrop;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DeathBackdropInstance;
	bool bDeathPresentation = false;
	float DeathFadeDuration = 2.5f;

	TArray<FStrokePath> StrokePaths;
	float TotalLength = 0.f;
	float TotalDrawTime = 0.f;
	float DrawElapsed = 0.f;
	float ActiveDrawDuration = 0.f;
	bool bIsDrawing = false;
	bool bWorldFading = false;
	float WorldFadeElapsed = 0.f;
	FBox GlyphBounds = FBox(ForceInit);
	TWeakObjectPtr<APlayerController> PresentationPlayer;
	float PresentationElapsed = 0.f;
	float PresentationWeight = 0.f;
	float PresentationStartWeight = 0.f;
	bool bCameraPresentation = false;
	bool bPresentationReturning = false;
	bool bPresentationCompleted = false;
	FTimerHandle DrawDelayTimer;
};
