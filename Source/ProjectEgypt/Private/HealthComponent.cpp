// Fill out your copyright notice in the Description page of Project Settings.


#include "HealthComponent.h"
#include "GameFramework/Actor.h"
#include <Kismet/GameplayStatics.h>

void UHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	GetOwner()->OnTakeAnyDamage.AddUniqueDynamic(this, &UHealthComponent::HandleDamage);
}

void UHealthComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AActor* Owner = GetOwner())
	{
		Owner->OnTakeAnyDamage.RemoveDynamic(this, &UHealthComponent::HandleDamage);
	}
	Super::EndPlay(EndPlayReason);
}

void UHealthComponent::HandleDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType,
	AController* InstigatedBy, AActor* DamageCauser)
{
	if (FMath::IsFinite(Damage) && Damage > 0.f && GetResourceValue() > 0.f)
	{
		UpdateResourceValue(-Damage);
		if (GetResourceValue() > 0.f) {
			UGameplayStatics::PlaySoundAtLocation(this, HitSound, DamagedActor->GetActorLocation(), 1.0f, 1.0f);
		}
		else {
			UGameplayStatics::PlaySoundAtLocation(this, DeathSound, DamagedActor->GetActorLocation(), 1.0f, 1.0f);
		}
	}
}

