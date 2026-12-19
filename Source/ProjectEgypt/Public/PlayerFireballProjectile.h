#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PlayerFireballProjectile.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UProjectileMovementComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UCameraShakeBase;
class AEnemyCharacter;

UCLASS()
class PROJECTEGYPT_API APlayerFireballProjectile : public AActor
{
	GENERATED_BODY()
public:
	APlayerFireballProjectile();
	void Launch(const FVector& Velocity, float Damage, float GravityScale);
protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USphereComponent> Collision;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Visual;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UProjectileMovementComponent> Movement;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UNiagaraComponent> FlightEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<UNiagaraSystem> ImpactEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<UNiagaraSystem> TrailSystem;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TSubclassOf<UCameraShakeBase> ImpactCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Damage", meta = (ClampMin = "0", Units = "cm")) float ExplosionRadius = 200.f;
private:
	TWeakObjectPtr<UNiagaraComponent> ActiveTrail;
	UFUNCTION() void HandleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit);
	UFUNCTION() void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& Hit);
	void Impact(AActor* OtherActor, const FVector& Location, const FVector& Normal = FVector::ZeroVector);
	void ApplyExplosionDamage(AEnemyCharacter* HitEnemy, const FVector& Location);
	float ImpactDamage = 0.f;
	bool bImpacted = false;
};
