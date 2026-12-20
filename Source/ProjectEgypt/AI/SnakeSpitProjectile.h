#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SnakeSpitProjectile.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UProjectileMovementComponent;
class UMaterialInterface;
class UNiagaraSystem;
class UNiagaraComponent;
class USceneComponent;
class ASetCharacter;
class AEnemyCharacter;

USTRUCT(BlueprintType)
struct FSnakeSpitSettings
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spit") float Damage = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spit", meta = (ClampMin = "100")) float Speed = 1000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spit", meta = (ClampMin = "0")) float GravityScale = 0.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puddle", meta = (ClampMin = "1")) float Radius = 160.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puddle", meta = (ClampMin = "0.1")) float Duration = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puddle") float TickDamage = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puddle", meta = (ClampMin = "0")) float MaxTickDamage = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puddle", meta = (ClampMin = "0.1")) float TickInterval = 0.6f;
};

UCLASS()
class PROJECTEGYPT_API ASnakeSpitProjectile : public AActor
{
	GENERATED_BODY()
public:
	ASnakeSpitProjectile();
	void SetFlightEffects(UNiagaraSystem* Head, UNiagaraSystem* Trail, const FVector& HeadScale);
	void SetPuddleEffect(UNiagaraSystem* Effect);
	void Launch(const FVector& Velocity, const FSnakeSpitSettings& Settings, bool bLeavePuddle, UMaterialInterface* Material, UNiagaraSystem* ImpactEffect, bool bVisualOnly = false);
	void WarnPuddle(const FVector& Location, const FSnakeSpitSettings& Settings, float Delay, UMaterialInterface* Material, UNiagaraSystem* ImpactEffect);
	bool ContainsPlayer(const ASetCharacter* Player) const;
	bool ContainsEnemy(const AEnemyCharacter* Enemy) const;
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Collision;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Visual;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> WarningRing;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProjectileMovementComponent> Movement;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UNiagaraComponent> FlightEffect;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UNiagaraComponent> PuddleEffect;
private:
	UFUNCTION() void HandleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit);
	UFUNCTION() void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& Hit);
	void Impact(const FVector& Location, const FVector& Normal = FVector::UpVector, USceneComponent* Surface = nullptr, FName Bone = NAME_None);
	void FinishWarning();
	void DamagePuddle();
	void StopFlightEffects(bool bFinishTrail);
	bool IsHostileTarget(const AActor* Target) const;
	FSnakeSpitSettings SpitSettings;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> ImpactVFX;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> TrailVFX;
	UPROPERTY(EditAnywhere, meta = (AllowPrivateAccess = "true"))
	USoundBase* SoundImpact;
	TWeakObjectPtr<UNiagaraComponent> ActiveTrail;
	FTimerHandle PuddleTimer;
	FTimerHandle WarningTimer;
	FVector WarningPoint = FVector::ZeroVector;
	FVector LaunchVelocity = FVector::ZeroVector;
	bool bCreatesPuddle = false;
	bool bHasImpacted = false;
	FVector GroundPoint = FVector::ZeroVector;
};
