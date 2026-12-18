#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SkyLaserAttack.generated.h"

class AEnemyCharacter;
class AGlyphDrawActor;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UNiagaraSystem;
class UCameraShakeBase;
struct FEnemyAbility;

UCLASS()
class PROJECTEGYPT_API ASkyLaserAttack : public AActor
{
	GENERATED_BODY()

public:
	ASkyLaserAttack();
	bool StartWarning(AEnemyCharacter* Caster, AActor* Target, const FEnemyAbility& Ability);
	void Fire();
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void StartCastShake();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Beam;

	UPROPERTY()
	TSubclassOf<AGlyphDrawActor> GlyphClass;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> LaserMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> ScorchMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MaterialInstance;

	UPROPERTY(Transient)
	TObjectPtr<AGlyphDrawActor> Glyph;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> LaserEffect;

	UPROPERTY()
	TSubclassOf<UCameraShakeBase> CameraShake;

	UPROPERTY()
	TSubclassOf<UCameraShakeBase> CastCameraShake;

	TArray<TWeakObjectPtr<UCameraShakeBase>> ActiveCastShakes;

	TWeakObjectPtr<AEnemyCharacter> Source;
	float Radius = 130.f;
	float Height = 1800.f;
	float Damage = 25.f;
	float Duration = 0.3f;
	float Elapsed = 0.f;
	float CameraShakeScale = 0.45f;
	float ScorchLifetime = 10.f;
	bool bFired = false;
};
