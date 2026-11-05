#include "AI/EnemyCharacter.h"
#include "AI/EnemyAIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/ConstructorHelpers.h"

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

	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 360.f, 0.f);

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
