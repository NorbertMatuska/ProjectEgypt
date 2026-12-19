#include "AbilityRemnant.h"
#include "PlayerAbilityComponent.h"
#include "SetCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AAbilityRemnant::AAbilityRemnant()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Remnant"));
	Visual->SetupAttachment(RootComponent);
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetCanEverAffectNavigation(false);
	Visual->SetCastShadow(false);
	Visual->SetRelativeScale3D(FVector(0.14f));
	Visual->SetRelativeRotation(FRotator(0.f, 45.f, 45.f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Visual->SetStaticMesh(Cube.Object);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/efekty/NS_SkyLaser/M_SkyLaser.M_SkyLaser"));
	Visual->SetMaterial(0, Material.Object);
}

void AAbilityRemnant::Initialize(EPlayerAbilityType Type)
{
	Ability = Type;
}

bool AAbilityRemnant::CanAbsorb(const ASetCharacter* Player) const
{
	return !bClaimed && IsValid(Player) && !Player->IsDead() && UPlayerAbilityComponent::IsOffensiveAbility(Ability) &&
		Player->GetAbilityComponent() && !Player->GetAbilityComponent()->IsAbilityUnlocked(Ability);
}

bool AAbilityRemnant::Claim(ASetCharacter* Player)
{
	if (!CanAbsorb(Player)) return false;
	bClaimed = true;
	Player->GetAbilityComponent()->UnlockAbility(Ability);
	Destroy();
	return true;
}

void AAbilityRemnant::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const ASetCharacter* Player = Cast<ASetCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (Player && Player->GetAbilityComponent() && Player->GetAbilityComponent()->IsAbilityUnlocked(Ability))
	{
		Destroy();
		return;
	}
	Age += DeltaSeconds;
	Visual->SetRelativeLocation(FVector(0, 0, FMath::Sin(Age * 3.f) * 5.f));
	Visual->AddLocalRotation(FRotator(0.f, DeltaSeconds * 45.f, 0.f));
}
