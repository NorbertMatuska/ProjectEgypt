#include "AI/EnemyCharacter.h"
#include "AI/EnemyAIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "ProjectEgypt.h"
#include "Animation/AnimMontage.h"


namespace
{
	// visual only, the capsule does all the collision
	void SetupPlaceholderMesh(UStaticMeshComponent* Mesh, UStaticMesh* Cube, USceneComponent* Parent)
	{
		Mesh->SetupAttachment(Parent);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
	}
}

AEnemyCharacter::AEnemyCharacter()
{
	AIControllerClass = AEnemyAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	//every enemy has this tag inherently, so player camera view can lock onto them
	Tags.AddUnique(FName(TEXT("LockOnTarget")));

	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 360.f, 0.f);

	// every enemy can at least do a basic melee swing, Blueprints can tweak it, add more or replace it
	FEnemyAbility BasicSwing;
	BasicSwing.AbilityName = TEXT("Swing");
	Abilities.Add(BasicSwing);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	// placeholder mesh for the body and nose
	PlaceholderBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderBody"));
	SetupPlaceholderMesh(PlaceholderBody, CubeMesh.Object, GetCapsuleComponent());
	PlaceholderBody->SetRelativeScale3D(FVector(0.6f, 0.6f, 1.75f));

	// nose is for seeing which way the enemy is facing
	PlaceholderNose = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderNose"));
	SetupPlaceholderMesh(PlaceholderNose, CubeMesh.Object, GetCapsuleComponent());
	PlaceholderNose->SetRelativeLocation(FVector(40.f, 0.f, 55.f));
	PlaceholderNose->SetRelativeScale3D(FVector(0.3f, 0.2f, 0.2f));
}

void AEnemyCharacter::OnAbilityStarted_Implementation(const FEnemyAbility& Ability)
{
	UE_LOG(LogProjectEgyptAI, Log, TEXT("%s ability %s Started"), *GetName(), *Ability.AbilityName.ToString());
	PlayAnimMontage(Ability.Montage, Ability.MontagePlayRate, NAME_None);
}

void AEnemyCharacter::OnAbilityHit_Implementation(const FEnemyAbility& Ability)
{
	UE_LOG(LogProjectEgyptAI, Log, TEXT("%s ability %s Hit"), *GetName(),  *Ability.AbilityName.ToString());
}

void AEnemyCharacter::OnAbilityInterrupted_Implementation(const FEnemyAbility& Ability)
{
	UE_LOG(LogProjectEgyptAI, Log, TEXT("%s ability %s Interrupted"), *GetName(), *Ability.AbilityName.ToString());
	StopAnimMontage(Ability.Montage);
}

bool AEnemyCharacter::IsInParryWindow() const 
{
	if (const AEnemyAIController* AI = Cast<AEnemyAIController>(GetController())) 
	{
		return AI->IsInParryWindow();
	}
	return false;	
}

void AEnemyCharacter::NotifyParried() 
{
	if (AEnemyAIController* AI = Cast<AEnemyAIController>(GetController())) 
	{
		AI->NotifyParried();
	}
}