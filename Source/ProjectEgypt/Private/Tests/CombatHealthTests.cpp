#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "AI/EnemyAIController.h"
#include "AI/EnemyCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "HealthComponent.h"
#include "Kismet/GameplayStatics.h"
#include "ResourceBarWidget.h"
#include "SetCharacter.h"
#include "StaffCombatComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatHealthTest, "ProjectEgypt.Combat.Health",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatHealthTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World))
	{
		return false;
	}
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	UGameInstance* GameInstance = NewObject<UGameInstance>(GEngine);
	World->SetGameInstance(GameInstance);
	Context.OwningGameInstance = GameInstance;
	ON_SCOPE_EXIT
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
	World->SetGameMode(FURL());
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASetCharacter* Player = World->SpawnActor<ASetCharacter>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	AEnemyCharacter* Enemy = World->SpawnActor<AEnemyCharacter>(FVector(200.f, 0.f, 0.f), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Player"), Player) || !TestNotNull(TEXT("Enemy"), Enemy))
	{
		return false;
	}
	UHealthComponent* PlayerHealth = Player->FindComponentByClass<UHealthComponent>();
	UHealthComponent* EnemyHealth = Enemy->FindComponentByClass<UHealthComponent>();
	UStaffCombatComponent* Combat = Player->FindComponentByClass<UStaffCombatComponent>();
	AEnemyAIController* EnemyAI = Cast<AEnemyAIController>(Enemy->GetController());
	if (!TestNotNull(TEXT("Player health"), PlayerHealth) || !TestNotNull(TEXT("Enemy health"), EnemyHealth) ||
		!TestNotNull(TEXT("Combat"), Combat) || !TestNotNull(TEXT("Enemy AI"), EnemyAI))
	{
		return false;
	}
	Combat->bShowCombatDebug = false;
	TestEqual(TEXT("Player starts with full health"), PlayerHealth->GetResourceValue(), 100.f);
	TestEqual(TEXT("Enemy starts with full health"), EnemyHealth->GetResourceValue(), 100.f);
	TestTrue(TEXT("Living enemies are lock-on targets"), Enemy->ActorHasTag(TEXT("LockOnTarget")));

	const FHitResult Hit(Enemy, Enemy->GetCapsuleComponent(), Enemy->GetActorLocation(), FVector::BackwardVector);
	Combat->ComboHit = 1;
	Combat->ProcessHit(Hit);
	TestEqual(TEXT("Staff hits reduce enemy health"), EnemyHealth->GetResourceValue(), 80.f);
	Combat->ProcessHit(Hit);
	TestEqual(TEXT("One swing cannot damage the same enemy twice"), EnemyHealth->GetResourceValue(), 80.f);
	for (int32 Step : {2, 3, 1, 1})
	{
		Combat->HitTargets.Reset();
		Combat->ComboHit = Step;
		Combat->ProcessHit(Hit);
	}
	TestEqual(TEXT("Lethal staff damage clamps health to zero"), EnemyHealth->GetResourceValue(), 0.f);
	TestTrue(TEXT("Lethal damage kills the enemy without an assigned animation"), Enemy->IsDead());
	TestFalse(TEXT("Dead enemies are no longer lock-on targets"), Enemy->ActorHasTag(TEXT("LockOnTarget")));
	TestEqual(TEXT("Death disables enemy movement"), Enemy->GetCharacterMovement()->MovementMode.GetValue(), MOVE_None);
	TestFalse(TEXT("Death stops the AI state machine"), EnemyAI->IsActorTickEnabled());
	TestFalse(TEXT("Dead enemies do not block the player"), Enemy->GetActorEnableCollision());
	TestEqual(TEXT("Dead enemies reject further damage"), UGameplayStatics::ApplyDamage(Enemy, 10.f, nullptr, Player, nullptr), 0.f);
	Combat->CancelAttack();

	AAIController* PlayerController = World->SpawnActor<AAIController>();
	PlayerController->Possess(Player);
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	const FVector IncomingDirection = -Player->GetActorForwardVector();
	UGameplayStatics::ApplyPointDamage(Player, 10.f, IncomingDirection, FHitResult(), nullptr, nullptr, nullptr);
	TestEqual(TEXT("Incoming point damage updates player health"), PlayerHealth->GetResourceValue(), 90.f);
	Combat->StartGuard();
	TestTrue(TEXT("Guard opens its perfect window"), Combat->IsPerfectParryWindowOpen());
	UGameplayStatics::ApplyPointDamage(Player, 10.f, IncomingDirection, FHitResult(), nullptr, nullptr, nullptr);
	TestEqual(TEXT("Perfect parry preserves health"), PlayerHealth->GetResourceValue(), 90.f);
	TestFalse(TEXT("Perfect parry consumes its window"), Combat->IsPerfectParryWindowOpen());
	UGameplayStatics::ApplyPointDamage(Player, 10.f, IncomingDirection, FHitResult(), nullptr, nullptr, nullptr);
	TestEqual(TEXT("Held guard preserves health"), PlayerHealth->GetResourceValue(), 90.f);
	UGameplayStatics::ApplyPointDamage(Player, 10.f, -IncomingDirection, FHitResult(), nullptr, nullptr, nullptr);
	TestEqual(TEXT("Rear attacks bypass guard and reduce health"), PlayerHealth->GetResourceValue(), 80.f);
	UGameplayStatics::ApplyDamage(Player, 1000.f, nullptr, nullptr, nullptr);
	TestEqual(TEXT("Lethal player damage clamps health to zero"), PlayerHealth->GetResourceValue(), 0.f);
	TestTrue(TEXT("Lethal damage kills the player without an assigned animation"), Player->IsDead());
	TestFalse(TEXT("Death lowers guard"), Combat->IsGuarding());
	TestFalse(TEXT("Death cancels attacks"), Combat->IsAttacking());
	TestEqual(TEXT("Death disables player movement"), Player->GetCharacterMovement()->MovementMode.GetValue(), MOVE_None);
	TestEqual(TEXT("Dead players reject further damage"), UGameplayStatics::ApplyDamage(Player, 10.f, nullptr, nullptr, nullptr), 0.f);
	PlayerHealth->UpdateResourceValue(-42.f);
	TestEqual(TEXT("Further resource depletion stays clamped"), PlayerHealth->GetResourceValue(), 0.f);

	UResourceBarWidget* Bar = NewObject<UResourceBarWidget>(GameInstance);
	Bar->SetTargetResourceComponent(PlayerHealth);
	Bar->SetTargetResourceComponent(nullptr);
	Bar->SetTargetResourceComponent(nullptr);
	TestTrue(TEXT("Resource bars tolerate clearing their target without bound widgets"), IsValid(Bar));
	return true;
}

#endif
