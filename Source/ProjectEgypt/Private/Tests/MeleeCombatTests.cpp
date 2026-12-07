#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AI/EnemyAIController.h"
#include "AI/EnemyCharacter.h"
#include "AI/EnemyAnimInstance.h"
#include "Animation/MirrorDataTable.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/Blueprint.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "HealthComponent.h"
#include "InputActionValue.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "EnhancedInputComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "Kismet/GameplayStatics.h"
#include "SetCharacter.h"
#include "StaffCombatComponent.h"
#include "TimerManager.h"

namespace
{
	struct FMeleeTestWorld
	{
		UGameInstance* GameInstance = nullptr;
		UWorld* World = nullptr;
		FActorSpawnParameters Spawn;

		FMeleeTestWorld()
		{
			// widgets need the game instance's world context too
			GameInstance = NewObject<UGameInstance>(GEngine);
			GameInstance->InitializeStandalone();
			World = GameInstance->GetWorld();
			World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
			World->SetGameMode(FURL());
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		}

		~FMeleeTestWorld()
		{
			World->EndPlay(EEndPlayReason::Quit);
			GameInstance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		AActor* AddWall(const FVector& Location, const FVector& Extent)
		{
			AActor* Wall = World->SpawnActor<AActor>();
			UBoxComponent* Box = NewObject<UBoxComponent>(Wall);
			Wall->SetRootComponent(Box);
			Box->InitBoxExtent(Extent);
			Box->SetCollisionObjectType(ECC_WorldStatic);
			Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Box->SetCollisionResponseToAllChannels(ECR_Ignore);
			Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			Box->RegisterComponent();
			Wall->SetActorLocation(Location);
			return Wall;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatHitDetectionTest, "ProjectEgypt.Combat.HitDetection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatHitDetectionTest::RunTest(const FString& Parameters)
{
	FMeleeTestWorld TestWorld;
	UWorld* World = TestWorld.World;
	ASetCharacter* Player = World->SpawnActor<ASetCharacter>(FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	const auto SpawnEnemy = [&](const FVector& Location)
	{
		return World->SpawnActor<AEnemyCharacter>(Location, FRotator::ZeroRotator, TestWorld.Spawn);
	};
	AEnemyCharacter* Front = SpawnEnemy(FVector(150.f, 0.f, 100.f));
	AEnemyCharacter* Side = SpawnEnemy(FVector(0.f, 150.f, 100.f));
	AEnemyCharacter* Behind = SpawnEnemy(FVector(-150.f, 0.f, 100.f));
	AEnemyCharacter* Far = SpawnEnemy(FVector(300.f, 0.f, 100.f));
	AEnemyCharacter* Blocked = SpawnEnemy(FVector(140.f, -60.f, 100.f));
	TestWorld.AddWall(FVector(70.f, -30.f, 100.f), FVector(8.f, 20.f, 120.f));
	const auto Health = [](const AEnemyCharacter* Enemy)
	{
		return Enemy->FindComponentByClass<UHealthComponent>()->GetResourceValue();
	};
	Front->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	UStaffCombatComponent* Combat = Player->FindComponentByClass<UStaffCombatComponent>();
	Combat->bShowCombatDebug = false;
	Combat->ComboHit = 1;
	Combat->TraceForwardHits();
	TestEqual(TEXT("Forward query hits a nearby pawn that ignores Visibility"), Health(Front), 80.f);
	TestEqual(TEXT("Forward query excludes targets outside the attack arc"), Health(Side), 100.f);
	TestEqual(TEXT("Forward query excludes targets behind the player"), Health(Behind), 100.f);
	TestEqual(TEXT("Forward query excludes distant targets"), Health(Far), 100.f);
	TestEqual(TEXT("Forward query cannot damage through a wall"), Health(Blocked), 100.f);
	Combat->TraceForwardHits();
	TestEqual(TEXT("Repeated collision queries do not multiply swing damage"), Health(Front), 80.f);
	Combat->CancelAttack();
	Combat->TraceForwardHits();
	TestEqual(TEXT("Canceled attacks cannot deliver pending damage"), Health(Front), 80.f);

	Combat->ComboHit = 1;
	Player->GetStaffMesh()->SetWorldLocation(Front->GetActorLocation());
	Player->GetStaffMesh()->SetWorldRotation(FRotator::ZeroRotator);
	Combat->TraceStaffHits(true);
	TestEqual(TEXT("Weapon sweeps also hit pawn capsules that ignore Visibility"), Health(Front), 60.f);
	Combat->CancelAttack();

	UStaticMeshComponent* Staff = Player->GetStaffMesh();
	if (TestTrue(TEXT("The staff model supplies its actual tip"), Staff->DoesSocketExist(TEXT("StaffTip"))))
	{
		Combat->ComboHit = 1;
		Staff->SetWorldScale3D(FVector::OneVector);
		Staff->SetWorldLocation(Staff->GetComponentLocation() + Front->GetActorLocation() - Staff->GetSocketLocation(TEXT("StaffTip")));
		Combat->TraceStaffHits(true);
		TestEqual(TEXT("The diagonal staff can hit at its tip while its pivot is elsewhere"), Health(Front), 40.f);
		Combat->CancelAttack();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyMeleeTest, "ProjectEgypt.Combat.EnemyMelee",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyMeleeTest::RunTest(const FString& Parameters)
{
	FMeleeTestWorld TestWorld;
	UWorld* World = TestWorld.World;
	ASetCharacter* Player = World->SpawnActor<ASetCharacter>(FVector(100.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), TestWorld.Spawn);
	AEnemyCharacter* Enemy = World->SpawnActor<AEnemyCharacter>(FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	AAIController* PlayerController = World->SpawnActor<AAIController>();
	PlayerController->Possess(Player);
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	AEnemyAIController* AI = Cast<AEnemyAIController>(Enemy->GetController());
	if (!TestNotNull(TEXT("Enemy AI"), AI))
	{
		return false;
	}
	UHealthComponent* Health = Player->FindComponentByClass<UHealthComponent>();
	UStaffCombatComponent* Combat = Player->FindComponentByClass<UStaffCombatComponent>();
	Combat->bShowCombatDebug = false;
	const FEnemyAbility Ability = Enemy->GetAbilities()[0];
	const auto BeginSwing = [&]
	{
		AI->SetAwareness(EEnemyAwareness::Unaware);
		AI->TargetActor = Player;
		AI->CurrentAbilityIndex = 0;
		AI->SetAwareness(EEnemyAwareness::Attacking);
	};
	const auto ReachImpact = [&]
	{
		AI->Tick(Ability.ActiveTime + 0.01f);
	};

	BeginSwing();
	TestEqual(TEXT("Enemy starts with a windup"), AI->AbilityPhase, EAbilityPhase::Windup);
	AI->Tick(Ability.WindupTime + 0.01f);
	TestEqual(TEXT("Windup does not damage the player"), Health->GetResourceValue(), 100.f);
	TestEqual(TEXT("Windup opens the enemy active phase"), AI->AbilityPhase, EAbilityPhase::Active);
	ReachImpact();
	TestEqual(TEXT("Enemy impact applies actual player damage"), Health->GetResourceValue(), 90.f);
	AI->Tick(0.01f);
	TestEqual(TEXT("Recovery does not hit the player again"), Health->GetResourceValue(), 90.f);

	BeginSwing();
	AI->Tick(Ability.WindupTime + 0.01f);
	Combat->StartGuard();
	ReachImpact();
	TestEqual(TEXT("Perfect parry prevents enemy damage"), Health->GetResourceValue(), 90.f);
	TestTrue(TEXT("Perfect parry notifies the attacking AI"), AI->bWasParried);
	TestEqual(TEXT("Perfect parry interrupts the active phase"), AI->AbilityPhase, EAbilityPhase::Recovery);
	TestFalse(TEXT("Perfect parry consumes the player window"), Combat->IsPerfectParryWindowOpen());

	BeginSwing();
	AI->Tick(Ability.WindupTime + 0.01f);
	ReachImpact();
	TestEqual(TEXT("Held guard prevents enemy damage"), Health->GetResourceValue(), 90.f);
	TestFalse(TEXT("Held guard does not count as a perfect parry"), AI->bWasParried);
	Combat->StopGuard();

	BeginSwing();
	AI->Tick(Ability.WindupTime + 0.01f);
	Player->SetActorLocation(FVector(400.f, 0.f, 100.f));
	ReachImpact();
	TestEqual(TEXT("Leaving range before impact avoids the hit"), Health->GetResourceValue(), 90.f);
	Player->SetActorLocation(FVector(-100.f, 0.f, 100.f));
	BeginSwing();
	AI->Tick(Ability.WindupTime + 0.01f);
	ReachImpact();
	TestEqual(TEXT("Enemy attacks cannot hit behind the enemy"), Health->GetResourceValue(), 90.f);

	Player->SetActorLocation(FVector(100.f, 0.f, 100.f));
	AActor* Wall = TestWorld.AddWall(FVector(50.f, 0.f, 100.f), FVector(5.f, 100.f, 100.f));
	BeginSwing();
	AI->Tick(Ability.WindupTime + 0.01f);
	ReachImpact();
	TestEqual(TEXT("Enemy attacks cannot pass through a wall"), Health->GetResourceValue(), 90.f);
	Wall->Destroy();

	BeginSwing();
	Enemy->Die();
	AI->Tick(1.f);
	TestEqual(TEXT("Killing an enemy during windup cancels its pending damage"), Health->GetResourceValue(), 90.f);
	TestEqual(TEXT("Death clears the enemy ability phase"), AI->AbilityPhase, EAbilityPhase::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyComboTest, "ProjectEgypt.Combat.EnemyCombo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyComboTest::RunTest(const FString& Parameters)
{
	FMeleeTestWorld TestWorld;
	ASetCharacter* Player = TestWorld.World->SpawnActor<ASetCharacter>(FVector(100.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), TestWorld.Spawn);
	AEnemyCharacter* Enemy = TestWorld.World->SpawnActor<AEnemyCharacter>(FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	AAIController* PlayerController = TestWorld.World->SpawnActor<AAIController>();
	PlayerController->Possess(Player);
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Player->GetCharacterMovement()->SetComponentTickEnabled(false);
	Enemy->GetCharacterMovement()->SetComponentTickEnabled(false);
	AEnemyAIController* AI = Cast<AEnemyAIController>(Enemy->GetController());
	AI->SetActorTickEnabled(false);
	FEnemyAbility& Ability = Enemy->Abilities[0];
	Ability.StrikeCount = 2;
	Ability.bAlternateHands = true;
	Ability.FollowUpDelay = 0.08f;
	Ability.FollowUpPlayRate = 2.f;
	UStaffCombatComponent* Combat = Player->FindComponentByClass<UStaffCombatComponent>();
	Combat->bShowCombatDebug = false;
	UHealthComponent* Health = Player->FindComponentByClass<UHealthComponent>();
	const auto BeginCombo = [&]()
	{
		Combat->StopGuard();
		AI->SetAwareness(EEnemyAwareness::Unaware);
		AI->TargetActor = Player;
		AI->CurrentAbilityIndex = 0;
		AI->SetAwareness(EEnemyAwareness::Attacking);
	};
	const auto OpenImpact = [&]() { AI->Tick(AI->GetCurrentAbility()->GetWindupDuration() + 0.001f); };
	const auto Impact = [&]() { AI->Tick(AI->GetCurrentAbility()->GetActiveDuration() + 0.001f); };
	const auto FollowUp = [&]() { AI->Tick(Ability.FollowUpDelay + 0.001f); };

	BeginCombo();
	OpenImpact();
	Impact();
	TestEqual(TEXT("The first strike damages once"), Health->GetResourceValue(), 90.f);
	TestEqual(TEXT("The next strike waits for the short combo gap"), AI->PhaseTimeRemaining, Ability.FollowUpDelay);
	TestEqual(TEXT("A combo does not enter cooldown between strikes"), AI->AbilityCooldowns[0], 0.f);
	FollowUp();
	TestEqual(TEXT("The follow-up has its own windup"), AI->AbilityPhase, EAbilityPhase::Windup);
	TestEqual(TEXT("The follow-up advances to strike two"), AI->CurrentStrikeIndex, 1);
	TestTrue(TEXT("The follow-up uses the opposite hand"), Enemy->IsAttackMirrored());
	TestEqual(TEXT("Follow-up animation and hit timing share the configured speed"), AI->GetCurrentAbility()->GetPlayRate(), 2.f);
	OpenImpact();
	Impact();
	TestEqual(TEXT("The second strike deals a second hit"), Health->GetResourceValue(), 80.f);
	AI->Tick(AI->GetCurrentAbility()->GetRecoveryDuration() + 0.001f);
	TestEqual(TEXT("The complete combo returns to normal AI"), AI->GetAwareness(), EEnemyAwareness::Alerted);
	TestFalse(TEXT("Recovery clears attack mirroring"), Enemy->IsAttackMirrored());
	TestTrue(TEXT("Cooldown starts after the final strike"), AI->AbilityCooldowns[0] > 0.f);

	BeginCombo();
	OpenImpact();
	Combat->StartGuard();
	Impact();
	TestEqual(TEXT("Parrying strike one prevents its damage"), Health->GetResourceValue(), 80.f);
	TestTrue(TEXT("The first parry is recorded"), AI->bWasParried);
	TestEqual(TEXT("Parrying strike one keeps the combo active"), AI->GetAwareness(), EEnemyAwareness::Attacking);
	Combat->StopGuard();
	FollowUp();
	TestFalse(TEXT("A parry does not carry over to the next strike"), AI->bWasParried);
	OpenImpact();
	Impact();
	TestEqual(TEXT("The follow-up can hit after parrying only strike one"), Health->GetResourceValue(), 70.f);

	BeginCombo();
	OpenImpact();
	Combat->StartGuard();
	Impact();
	Combat->StopGuard();
	FollowUp();
	OpenImpact();
	Combat->StartGuard();
	Impact();
	TestEqual(TEXT("Two timely parries prevent both hits"), Health->GetResourceValue(), 70.f);
	TestTrue(TEXT("The final strike records its own perfect parry"), AI->bWasParried);
	TestEqual(TEXT("The final parry opens a recovery window"), AI->AbilityPhase, EAbilityPhase::Recovery);
	TestTrue(TEXT("Final parry recovery includes the enemy reaction"), AI->PhaseTimeRemaining >= Enemy->GetHitReactionDuration());
	Combat->StopGuard();

	BeginCombo();
	OpenImpact();
	Impact();
	TestTrue(TEXT("An ordinary interruption is allowed between strikes"), AI->TryStartHitReaction(0.5f));
	TestEqual(TEXT("Interruption clears the remaining combo"), AI->AbilityPhase, EAbilityPhase::None);
	TestFalse(TEXT("Interruption resets the mirrored pose"), Enemy->IsAttackMirrored());
	const float HealthAfterInterrupt = Health->GetResourceValue();
	AI->Tick(Ability.FollowUpDelay + 0.001f);
	TestEqual(TEXT("The canceled second strike cannot apply delayed damage"), Health->GetResourceValue(), HealthAfterInterrupt);

	BeginCombo();
	OpenImpact();
	Impact();
	Enemy->Die();
	AI->Tick(2.f);
	TestEqual(TEXT("Death clears pending combo strikes"), AI->AbilityPhase, EAbilityPhase::None);
	TestFalse(TEXT("Death resets attack mirroring"), Enemy->IsAttackMirrored());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyVariantTest, "ProjectEgypt.Combat.EnemyVariant",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyVariantTest::RunTest(const FString& Parameters)
{
	UClass* TutorialClass = LoadClass<AEnemyCharacter>(nullptr, TEXT("/Game/Characters/skeleton/Blueprint/BP_Skeleton.BP_Skeleton_C"));
	UClass* WarriorClass = LoadClass<AEnemyCharacter>(nullptr, TEXT("/Game/Characters/skeleton/Blueprint/BP_Skeleton_Warrior.BP_Skeleton_Warrior_C"));
	UMirrorDataTable* Mirror = LoadObject<UMirrorDataTable>(nullptr, TEXT("/Game/Characters/skeleton/MDT_Skeleton.MDT_Skeleton"));
	if (!TestNotNull(TEXT("Tutorial skeleton"), TutorialClass) || !TestNotNull(TEXT("Warrior skeleton"), WarriorClass) ||
		!TestNotNull(TEXT("Skeleton mirror mapping"), Mirror))
	{
		return false;
	}
	const AEnemyCharacter* Tutorial = TutorialClass->GetDefaultObject<AEnemyCharacter>();
	const AEnemyCharacter* Warrior = WarriorClass->GetDefaultObject<AEnemyCharacter>();
	TestTrue(TEXT("The warrior is a separate child Blueprint"), WarriorClass != TutorialClass && WarriorClass->IsChildOf(TutorialClass));
	TestEqual(TEXT("The tutorial keeps one strike"), Tutorial->GetAbilities()[0].StrikeCount, 1);
	TestEqual(TEXT("The warrior uses a two-strike ability"), Warrior->GetAbilities()[0].StrikeCount, 2);
	TestTrue(TEXT("The warrior alternates attack hands"), Warrior->GetAbilities()[0].bAlternateHands);
	TestTrue(TEXT("The warrior keeps its single attack too"), Warrior->GetAbilities().Num() > 1 && Warrior->GetAbilities()[1].StrikeCount == 1);
	TestEqual(TEXT("Both tiers use the same character model"), Warrior->GetMesh()->GetSkeletalMeshAsset(), Tutorial->GetMesh()->GetSkeletalMeshAsset());
	TestTrue(TEXT("The tutorial has an identifying tag"), Tutorial->ActorHasTag(TEXT("Enemy.Skeleton.Tutorial")));
	TestTrue(TEXT("The warrior has an identifying tag"), Warrior->ActorHasTag(TEXT("Enemy.Skeleton.Warrior")));
	TestFalse(TEXT("The warrior does not retain the tutorial tag"), Warrior->ActorHasTag(TEXT("Enemy.Skeleton.Tutorial")));

	FMeleeTestWorld TestWorld;
	AEnemyCharacter* Normal = TestWorld.World->SpawnActor<AEnemyCharacter>(WarriorClass, FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	AEnemyCharacter* Mirrored = TestWorld.World->SpawnActor<AEnemyCharacter>(WarriorClass, FVector(1000.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	for (AEnemyCharacter* Enemy : {Normal, Mirrored})
	{
		Enemy->GetController()->SetActorTickEnabled(false);
		Enemy->GetCharacterMovement()->SetComponentTickEnabled(false);
		Enemy->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Enemy->OnAbilityStarted(Enemy->GetAbilities()[0]);
	}
	Mirrored->SetAttackMirrored(true);
	for (AEnemyCharacter* Enemy : {Normal, Mirrored})
	{
		Enemy->GetMesh()->TickAnimation(0.25f, false);
		Enemy->GetMesh()->RefreshBoneTransforms();
	}
	UEnemyAnimInstance* Anim = Cast<UEnemyAnimInstance>(Mirrored->GetMesh()->GetAnimInstance());
	if (!TestNotNull(TEXT("The animation Blueprint uses the enemy animation base"), Anim))
	{
		return false;
	}
	TestTrue(TEXT("The animation instance receives the mirror flag"), Anim->bMirrorAttack);
	const FVector Axis = Mirror->MirrorAxis == EAxis::X ? FVector(1.f, 0.f, 0.f) : FVector(0.f, 1.f, 0.f);
	const FVector OriginalRight = Normal->GetMesh()->GetBoneLocation(TEXT("RightHand"), EBoneSpaces::ComponentSpace);
	const FVector MirroredLeft = Mirrored->GetMesh()->GetBoneLocation(TEXT("LeftHand"), EBoneSpaces::ComponentSpace);
	TestTrue(TEXT("The actual pose swaps the attacking hand across the mirror plane"),
		MirroredLeft.Equals(OriginalRight.MirrorByVector(Axis), 3.f));

	ASetCharacter* Player = TestWorld.World->SpawnActor<ASetCharacter>(FVector(50.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), TestWorld.Spawn);
	AAIController* PlayerController = TestWorld.World->SpawnActor<AAIController>();
	PlayerController->Possess(Player);
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Player->GetCharacterMovement()->SetComponentTickEnabled(false);
	UStaffCombatComponent* Combat = Player->FindComponentByClass<UStaffCombatComponent>();
	Combat->bShowCombatDebug = false;
	AEnemyAIController* AI = Cast<AEnemyAIController>(Normal->GetController());
	UAnimInstance* EnemyAnim = Normal->GetMesh()->GetAnimInstance();
	const auto StartAbility = [&](int32 Index)
	{
		Combat->StopGuard();
		AI->SetAwareness(EEnemyAwareness::Unaware);
		AI->TargetActor = Player;
		AI->CurrentAbilityIndex = Index;
		AI->SetAwareness(EEnemyAwareness::Attacking);
	};
	const auto ParryStrike = [&]()
	{
		AI->Tick(AI->GetCurrentAbility()->GetWindupDuration() + 0.001f);
		Combat->StartGuard();
		AI->Tick(AI->GetCurrentAbility()->GetActiveDuration() + 0.001f);
	};
	StartAbility(0);
	ParryStrike();
	TestTrue(TEXT("The real warrior records the first parry"), AI->bWasParried);
	TestTrue(TEXT("The real warrior still has a follow-up"), AI->IsComboContinuing());
	TestNull(TEXT("The first parry does not create a damage montage"), Normal->HitReactionMontage.Get());
	TestFalse(TEXT("The first parry does not schedule a damage animation"), TestWorld.World->GetTimerManager().IsTimerActive(Normal->HitReactionAnimationTimer));
	TestTrue(TEXT("The first parry leaves the attack montage playing"), EnemyAnim->Montage_IsPlaying(Normal->GetAbilities()[0].Montage));
	Normal->ReactToPerfectParry();
	TestNull(TEXT("Direct reaction requests cannot obscure a pending follow-up"), Normal->HitReactionMontage.Get());
	Combat->StopGuard();
	AI->Tick(Normal->GetAbilities()[0].FollowUpDelay + 0.001f);
	TestTrue(TEXT("The mirrored second strike starts after the first parry"), Normal->IsAttackMirrored());
	ParryStrike();
	TestFalse(TEXT("There is no follow-up after the final strike"), AI->IsComboContinuing());
	TestNotNull(TEXT("Parrying the final strike plays the damage reaction"), Normal->HitReactionMontage.Get());
	StartAbility(1);
	ParryStrike();
	TestNotNull(TEXT("The separate single attack keeps its parry reaction"), Normal->HitReactionMontage.Get());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyHitReactionTest, "ProjectEgypt.Combat.EnemyHitReaction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyHitReactionTest::RunTest(const FString& Parameters)
{
	FMeleeTestWorld TestWorld;
	UWorld* World = TestWorld.World;
	ASetCharacter* Player = World->SpawnActor<ASetCharacter>(FVector(100.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), TestWorld.Spawn);
	AEnemyCharacter* Enemy = World->SpawnActor<AEnemyCharacter>(FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	AAIController* PlayerController = World->SpawnActor<AAIController>();
	PlayerController->Possess(Player);
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Player->GetCharacterMovement()->SetComponentTickEnabled(false);
	Enemy->GetCharacterMovement()->SetComponentTickEnabled(false);
	AEnemyAIController* AI = Cast<AEnemyAIController>(Enemy->GetController());
	if (!TestNotNull(TEXT("Enemy AI"), AI))
	{
		return false;
	}
	AI->SetActorTickEnabled(false);
	UHealthComponent* EnemyHealth = Enemy->FindComponentByClass<UHealthComponent>();
	UHealthComponent* PlayerHealth = Player->FindComponentByClass<UHealthComponent>();
	UStaffCombatComponent* Combat = Player->FindComponentByClass<UStaffCombatComponent>();
	Combat->bShowCombatDebug = false;
	const FEnemyAbility Ability = Enemy->GetAbilities()[0];
	const auto BeginSwing = [&]
	{
		AI->SetAwareness(EEnemyAwareness::Unaware);
		AI->TargetActor = Player;
		AI->CurrentAbilityIndex = 0;
		AI->SetAwareness(EEnemyAwareness::Attacking);
	};
	const auto HitEnemy = [&](float Damage = 1.f)
	{
		return UGameplayStatics::ApplyDamage(Enemy, Damage, PlayerController, Player, nullptr);
	};

	BeginSwing();
	TestFalse(TEXT("Early windup is interruptible"), AI->IsAttackCommitted());
	HitEnemy();
	TestEqual(TEXT("An early hit reduces enemy health"), EnemyHealth->GetResourceValue(), 99.f);
	TestEqual(TEXT("An early hit interrupts the swing"), AI->GetAwareness(), EEnemyAwareness::Staggered);
	TestEqual(TEXT("Interruption clears the pending hit"), AI->AbilityPhase, EAbilityPhase::None);
	TestTrue(TEXT("Interrupted attacks receive a cooldown"), AI->AbilityCooldowns[0] > 0.f);
	const double ProtectionDeadline = Enemy->NextHitReactionAllowedTime;
	AI->Tick(0.1f);
	const float RemainingReaction = AI->HitReactionTimeRemaining;
	HitEnemy();
	TestEqual(TEXT("Hits during a reaction still damage health"), EnemyHealth->GetResourceValue(), 98.f);
	TestEqual(TEXT("Repeated hits do not extend the reaction"), AI->HitReactionTimeRemaining, RemainingReaction);
	TestEqual(TEXT("Repeated hits do not extend immunity"), Enemy->NextHitReactionAllowedTime, ProtectionDeadline);
	AI->Tick(Enemy->HitReactionDuration);
	TestEqual(TEXT("The enemy recovers from the hit reaction"), AI->GetAwareness(), EEnemyAwareness::Alerted);
	TestEqual(TEXT("An interrupted swing cannot deal delayed damage"), PlayerHealth->GetResourceValue(), 100.f);
	HitEnemy();
	TestEqual(TEXT("Hits during immunity continue reducing health"), EnemyHealth->GetResourceValue(), 97.f);
	TestEqual(TEXT("Post-reaction immunity prevents another flinch"), AI->GetAwareness(), EEnemyAwareness::Alerted);
	TestEqual(TEXT("Immune hits do not refresh the protection timer"), Enemy->NextHitReactionAllowedTime, ProtectionDeadline);
	while (World->GetTimeSeconds() <= ProtectionDeadline)
	{
		World->Tick(LEVELTICK_All, 0.1f);
	}

	BeginSwing();
	AI->PhaseTimeRemaining = 0.001f;
	TestFalse(TEXT("Windup stays interruptible when impact is more than 0.2 seconds away"), AI->IsAttackCommitted());
	AI->Tick(0.002f);
	AI->PhaseTimeRemaining = Ability.UninterruptibleTimeBeforeImpact + 0.001f;
	TestFalse(TEXT("A hit just before commitment remains interruptible"), AI->IsAttackCommitted());
	AI->PhaseTimeRemaining = Ability.UninterruptibleTimeBeforeImpact;
	TestTrue(TEXT("The cutoff commits the attack"), AI->IsAttackCommitted());
	HitEnemy();
	TestEqual(TEXT("The protected part of a swing still takes damage"), EnemyHealth->GetResourceValue(), 96.f);
	TestEqual(TEXT("Ordinary hits cannot interrupt the final 0.2 seconds"), AI->AbilityPhase, EAbilityPhase::Active);
	TestEqual(TEXT("Protected hits do not consume future hit reactions"), Enemy->NextHitReactionAllowedTime, ProtectionDeadline);
	TestTrue(TEXT("The active swing remains committed"), AI->IsAttackCommitted());
	HitEnemy();
	TestEqual(TEXT("Ordinary hits cannot interrupt an active swing"), AI->AbilityPhase, EAbilityPhase::Active);
	AI->Tick(Ability.ActiveTime + 0.01f);
	TestEqual(TEXT("A committed enemy can finish its hit after being damaged"), PlayerHealth->GetResourceValue(), 90.f);
	TestFalse(TEXT("Attack recovery is interruptible"), AI->IsAttackCommitted());
	HitEnemy();
	TestEqual(TEXT("Hit reactions become available again after immunity expires"), AI->GetAwareness(), EEnemyAwareness::Staggered);
	TestTrue(TEXT("A new reaction starts a new immunity interval"), Enemy->NextHitReactionAllowedTime > ProtectionDeadline);

	BeginSwing();
	AI->Tick(Ability.WindupTime + 0.01f);
	Combat->StartGuard();
	AI->Tick(Ability.ActiveTime + 0.01f);
	TestTrue(TEXT("Perfect parry still interrupts an enemy protected from ordinary hit reactions"), AI->bWasParried);
	TestEqual(TEXT("Perfect parry prevents the committed hit"), PlayerHealth->GetResourceValue(), 90.f);
	Combat->StopGuard();

	BeginSwing();
	AI->Tick(Ability.WindupTime + 0.01f);
	AI->PhaseTimeRemaining = Ability.UninterruptibleTimeBeforeImpact;
	HitEnemy(1000.f);
	TestTrue(TEXT("Death overrides commitment and interruption immunity"), Enemy->IsDead());
	TestEqual(TEXT("Death clears committed attack damage"), AI->AbilityPhase, EAbilityPhase::None);

	AEnemyCharacter* UnawareEnemy = World->SpawnActor<AEnemyCharacter>(FVector(1000.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	AEnemyAIController* UnawareAI = Cast<AEnemyAIController>(UnawareEnemy->GetController());
	TestEqual(TEXT("The second enemy starts unaware"), UnawareAI->GetAwareness(), EEnemyAwareness::Unaware);
	TestTrue(TEXT("The attacker is behind the unaware enemy"), FVector::DotProduct(UnawareEnemy->GetActorForwardVector(),
		(Player->GetActorLocation() - UnawareEnemy->GetActorLocation()).GetSafeNormal2D()) < 0.f);
	UGameplayStatics::ApplyDamage(UnawareEnemy, 1.f, PlayerController, Player, nullptr);
	TestEqual(TEXT("Damage acquires an attacker outside the field of view"), UnawareAI->GetTargetActor(), static_cast<AActor*>(Player));
	TestEqual(TEXT("The hit enemy focuses the attacker while reacting"), UnawareAI->GetFocusActor(), static_cast<AActor*>(Player));
	UnawareAI->Tick(UnawareEnemy->GetHitReactionDuration() + 0.01f);
	TestEqual(TEXT("The enemy stays alerted after the surprise-hit reaction"), UnawareAI->GetAwareness(), EEnemyAwareness::Alerted);
	UnawareEnemy->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	UnawareAI->UpdateControlRotation(0.1f, false);
	UnawareEnemy->GetCharacterMovement()->PhysicsRotation(0.1f);
	TestTrue(TEXT("The hit enemy turns toward the attacker"), FMath::Abs(UnawareEnemy->GetActorRotation().Yaw) > 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyReactionAnimationTest, "ProjectEgypt.Combat.EnemyReactionAnimation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyReactionAnimationTest::RunTest(const FString& Parameters)
{
	UClass* EnemyClass = LoadClass<AEnemyCharacter>(nullptr,
		TEXT("/Game/Characters/skeleton/Blueprint/BP_Skeleton.BP_Skeleton_C"));
	if (!TestNotNull(TEXT("Skeleton Blueprint"), EnemyClass))
	{
		return false;
	}
	FMeleeTestWorld TestWorld;
	UWorld* World = TestWorld.World;
	AEnemyCharacter* Enemy = World->SpawnActor<AEnemyCharacter>(EnemyClass, FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	ASetCharacter* Player = World->SpawnActor<ASetCharacter>(FVector(100.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f), TestWorld.Spawn);
	AAIController* PlayerController = World->SpawnActor<AAIController>();
	PlayerController->Possess(Player);
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	AEnemyAIController* AI = Cast<AEnemyAIController>(Enemy->GetController());
	USkeletalMeshComponent* Mesh = Enemy->GetMesh();
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	UAnimInstance* Anim = Mesh->GetAnimInstance();
	if (!TestNotNull(TEXT("Skeleton animation instance"), Anim) ||
		!TestNotNull(TEXT("Skeleton damage animation"), Enemy->DamageAnimation.Get()) ||
		!TestNotNull(TEXT("Skeleton AI"), AI))
	{
		return false;
	}
	TestEqual(TEXT("The saved skeleton has more health for combat testing"), Enemy->FindComponentByClass<UHealthComponent>()->GetMaxResourceValue(), 300.f);
	TestEqual(TEXT("The saved skeleton protects only the final 0.2 seconds"), Enemy->GetAbilities()[0].UninterruptibleTimeBeforeImpact, 0.2f);
	Mesh->TickAnimation(0.01f, false);
	Mesh->RefreshBoneTransforms();
	const FQuat IdleArmRotation = Mesh->GetBoneQuaternion(TEXT("LeftArm"), EBoneSpaces::ComponentSpace);
	UGameplayStatics::ApplyDamage(Enemy, 1.f, PlayerController, Player, nullptr);
	if (!TestNotNull(TEXT("Damage creates a reaction montage"), Enemy->HitReactionMontage.Get()))
	{
		return false;
	}
	TestEqual(TEXT("The damage clip plays at its natural rate"), Anim->Montage_GetPlayRate(Enemy->HitReactionMontage), 1.f);
	TestTrue(TEXT("The damage reaction is actively playing"), Anim->Montage_IsPlaying(Enemy->HitReactionMontage));
	Mesh->TickAnimation(0.25f, false);
	Mesh->RefreshBoneTransforms();
	const FName Slot = Enemy->HitReactionMontage->SlotAnimTracks[0].SlotName;
	TestTrue(TEXT("The reaction contributes through the skeleton animation slot"), Anim->GetSlotMontageLocalWeight(Slot) > 0.1f);
	TestFalse(TEXT("The actual skeleton arm changes pose during a damage reaction"), IdleArmRotation.Equals(
		Mesh->GetBoneQuaternion(TEXT("LeftArm"), EBoneSpaces::ComponentSpace), 0.001f));

	AI->SetAwareness(EEnemyAwareness::Unaware);
	AI->TargetActor = Player;
	AI->CurrentAbilityIndex = 0;
	AI->SetAwareness(EEnemyAwareness::Attacking);
	AI->Tick(Enemy->GetAbilities()[0].WindupTime + 0.01f);
	Enemy->NotifyParried();
	TestTrue(TEXT("Perfect parry is recorded"), AI->bWasParried);
	TestNotNull(TEXT("Perfect parry starts the damage animation"), Enemy->HitReactionMontage.Get());
	TestTrue(TEXT("Perfect-parry animation plays even during hit-reaction immunity"),
		Anim->Montage_IsPlaying(Enemy->HitReactionMontage));
	TestTrue(TEXT("Parry recovery lasts for the visible reaction"), AI->PhaseTimeRemaining >= Enemy->GetHitReactionDuration());
	TestTrue(TEXT("The visible reaction has a stop timer"), World->GetTimerManager().IsTimerActive(Enemy->HitReactionAnimationTimer));
	AI->SetAwareness(EEnemyAwareness::Unaware);
	AI->TargetActor = Player;
	AI->CurrentAbilityIndex = 0;
	AI->SetAwareness(EEnemyAwareness::Attacking);
	TestNull(TEXT("A new attack clears the old reaction montage"), Enemy->HitReactionMontage.Get());
	TestFalse(TEXT("A new attack cancels the old reaction timer"), World->GetTimerManager().IsTimerActive(Enemy->HitReactionAnimationTimer));
	Enemy->ReactToPerfectParry();
	Enemy->Die();
	TestFalse(TEXT("Death cancels the reaction timer"), World->GetTimerManager().IsTimerActive(Enemy->HitReactionAnimationTimer));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGuardInputTest, "ProjectEgypt.Combat.GuardInput",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGuardInputTest::RunTest(const FString& Parameters)
{
#if WITH_EDITORONLY_DATA
	UBlueprint* PlayerBlueprint = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Player/BP_SetCharacter.BP_SetCharacter"));
	if (!TestNotNull(TEXT("Player Blueprint asset"), PlayerBlueprint) ||
		!TestTrue(TEXT("The saved player Blueprint compiles without errors"),
			PlayerBlueprint->Status == BS_UpToDate || PlayerBlueprint->Status == BS_UpToDateWithWarnings))
	{
		return false;
	}
#endif
	UClass* PlayerClass = LoadClass<ASetCharacter>(nullptr, TEXT("/Game/Player/BP_SetCharacter.BP_SetCharacter_C"));
	if (!TestNotNull(TEXT("Player Blueprint"), PlayerClass))
	{
		return false;
	}
	const ASetCharacter* Defaults = PlayerClass->GetDefaultObject<ASetCharacter>();
	const UStaffCombatComponent* DefaultCombat = Defaults->FindComponentByClass<UStaffCombatComponent>();
	if (!TestNotNull(TEXT("The player has a parry input action"), DefaultCombat->ParryAction.Get()) ||
		!TestNotNull(TEXT("The player has a mapping context"), Defaults->DefaultMappingContext.Get()))
	{
		return false;
	}
	bool bRightMouseMapped = false;
	for (const FEnhancedActionKeyMapping& Mapping : Defaults->DefaultMappingContext->GetMappings())
	{
		bRightMouseMapped |= Mapping.Action == DefaultCombat->ParryAction && Mapping.Key == EKeys::RightMouseButton;
	}
	TestTrue(TEXT("RMB maps to the same parry action that combat binds"), bRightMouseMapped);
	FMeleeTestWorld TestWorld;
	ASetCharacter* Player = TestWorld.World->SpawnActor<ASetCharacter>(FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	Player->DefaultMappingContext = Defaults->DefaultMappingContext;
	Player->MoveAction = Defaults->MoveAction;
	Player->LookAction = Defaults->LookAction;
	Player->JumpAction = Defaults->JumpAction;
	Player->SprintAction = Defaults->SprintAction;
	Player->LockOnAction = Defaults->LockOnAction;
	Player->GetMesh()->SetSkeletalMeshAsset(Defaults->GetMesh()->GetSkeletalMeshAsset());
	Player->GetMesh()->SetAnimInstanceClass(Defaults->GetMesh()->GetAnimClass());
	AAIController* Controller = TestWorld.World->SpawnActor<AAIController>();
	Controller->Possess(Player);
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	UStaffCombatComponent* Combat = Player->FindComponentByClass<UStaffCombatComponent>();
	Combat->ParryAction = DefaultCombat->ParryAction;
	Combat->ParryAnimation = DefaultCombat->ParryAnimation;
	Combat->bShowCombatDebug = false;
	UEnhancedInputComponent* Input = NewObject<UEnhancedInputComponent>(Player);
	Player->SetupPlayerInputComponent(Input);
	const auto ExecuteParryEvent = [&](ETriggerEvent Event)
	{
		for (const TUniquePtr<FEnhancedInputActionEventBinding>& Binding : Input->GetActionEventBindings())
		{
			if (Binding->GetAction() == Combat->ParryAction && Binding->GetTriggerEvent() == Event)
			{
				Binding->Execute(FInputActionInstance(Combat->ParryAction));
				return true;
			}
		}
		return false;
	};
	TestTrue(TEXT("Pressing the configured parry action executes its binding"), ExecuteParryEvent(ETriggerEvent::Started));
	TestTrue(TEXT("The input binding raises guard"), Combat->IsGuarding());
	UAnimInstance* Anim = Player->GetMesh()->GetAnimInstance();
	TestTrue(TEXT("The input binding starts the guard animation"), Anim && Anim->GetCurrentActiveMontage());
	const FVector Incoming = -Player->GetActorForwardVector();
	const auto HitPlayer = [&]()
	{
		return UGameplayStatics::ApplyPointDamage(Player, 10.f, Incoming, FHitResult(), nullptr, nullptr, nullptr);
	};
	TestEqual(TEXT("A timely input parries the incoming hit"), HitPlayer(), 0.f);
	TestEqual(TEXT("Holding the input blocks the next hit"), HitPlayer(), 0.f);
	TestEqual(TEXT("Parrying and blocking preserve player health"), Player->FindComponentByClass<UHealthComponent>()->GetResourceValue(), 100.f);
	TestTrue(TEXT("Releasing the configured action executes its binding"), ExecuteParryEvent(ETriggerEvent::Completed));
	TestFalse(TEXT("Releasing RMB lowers guard"), Combat->IsGuarding());
	ExecuteParryEvent(ETriggerEvent::Started);
	TestTrue(TEXT("Canceling the configured action executes its binding"), ExecuteParryEvent(ETriggerEvent::Canceled));
	TestFalse(TEXT("Canceled input cannot leave guard stuck on"), Combat->IsGuarding());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerHitReactionTest, "ProjectEgypt.Combat.PlayerHitReaction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerHitReactionTest::RunTest(const FString& Parameters)
{
	UClass* PlayerClass = LoadClass<ASetCharacter>(nullptr, TEXT("/Game/Player/BP_SetCharacter.BP_SetCharacter_C"));
	if (!TestNotNull(TEXT("Player Blueprint"), PlayerClass))
	{
		return false;
	}
	const ASetCharacter* Defaults = PlayerClass->GetDefaultObject<ASetCharacter>();
	FMeleeTestWorld TestWorld;
	UWorld* World = TestWorld.World;
	ASetCharacter* Player = World->SpawnActor<ASetCharacter>(FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	USkeletalMeshComponent* Mesh = Player->GetMesh();
	Mesh->SetSkeletalMeshAsset(Defaults->GetMesh()->GetSkeletalMeshAsset());
	Mesh->SetRelativeTransform(Defaults->GetMesh()->GetRelativeTransform());
	Mesh->SetAnimInstanceClass(Defaults->GetMesh()->GetAnimClass());
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Player->DamageAnimation = Defaults->DamageAnimation;
	Player->DeathAnimation = Defaults->DeathAnimation;
	Player->HitReactionDuration = Defaults->HitReactionDuration;
	AAIController* Controller = World->SpawnActor<AAIController>();
	Controller->Possess(Player);
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	UHealthComponent* Health = Player->FindComponentByClass<UHealthComponent>();
	UStaffCombatComponent* Combat = Player->FindComponentByClass<UStaffCombatComponent>();
	const UStaffCombatComponent* DefaultCombat = Defaults->FindComponentByClass<UStaffCombatComponent>();
	Combat->Combo = DefaultCombat->Combo;
	Combat->ParryAnimation = DefaultCombat->ParryAnimation;
	Combat->AnimationSlot = DefaultCombat->GetAnimationSlot();
	Combat->bShowCombatDebug = false;
	UAnimInstance* Anim = Mesh->GetAnimInstance();
	if (!TestNotNull(TEXT("Player damage clip is assigned"), Player->DamageAnimation.Get()) ||
		!TestNotNull(TEXT("Player death clip is assigned"), Player->DeathAnimation.Get()) ||
		!TestNotNull(TEXT("Player guard clip is assigned"), Combat->ParryAnimation.Get()) ||
		!TestNotNull(TEXT("Player animation instance"), Anim))
	{
		return false;
	}
	Mesh->TickAnimation(0.01f, false);
	Mesh->RefreshBoneTransforms();
	const FQuat IdleArm = Mesh->GetBoneQuaternion(TEXT("LeftArm"), EBoneSpaces::ComponentSpace);
	const FVector Incoming = -Player->GetActorForwardVector();
	const auto HitPlayer = [&](const FVector& Direction)
	{
		return UGameplayStatics::ApplyPointDamage(Player, 10.f, Direction, FHitResult(), nullptr, nullptr, nullptr);
	};
	Combat->StartGuard();
	UAnimMontage* GuardMontage = Anim->GetCurrentActiveMontage();
	HitPlayer(Incoming);
	TestEqual(TEXT("Perfect parry preserves player health"), Health->GetResourceValue(), 100.f);
	TestFalse(TEXT("Perfect parry does not start a damage reaction"), Player->IsHitReacting());
	TestTrue(TEXT("Perfect parry preserves the guard animation"), Anim->Montage_IsPlaying(GuardMontage));
	HitPlayer(Incoming);
	TestTrue(TEXT("Held guard is preserved after another blocked hit"), Combat->IsGuarding());
	TestFalse(TEXT("Held guard does not start a damage reaction"), Player->IsHitReacting());
	Combat->StopGuard();
	Combat->Attack();
	TestTrue(TEXT("The test starts an actual player attack"), Combat->IsAttacking());
	Combat->Attack();
	AEnemyCharacter* Target = World->SpawnActor<AEnemyCharacter>(FVector(150.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	HitPlayer(Incoming);
	TestEqual(TEXT("Unblocked damage reduces player health"), Health->GetResourceValue(), 90.f);
	TestTrue(TEXT("Unblocked damage starts a reaction"), Player->IsHitReacting());
	TestFalse(TEXT("Damage cancels the player attack and its queued continuation"), Combat->IsAttacking());
	Combat->TickComponent(0.5f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("The canceled attack cannot damage a nearby enemy"), Target->FindComponentByClass<UHealthComponent>()->GetResourceValue(), 100.f);
	if (!TestNotNull(TEXT("Damage starts a player reaction montage"), Player->HitReactionMontage.Get()))
	{
		return false;
	}
	TestEqual(TEXT("Player damage animation plays at natural speed"), Anim->Montage_GetPlayRate(Player->HitReactionMontage), 1.f);
	Mesh->TickAnimation(0.25f, false);
	Mesh->RefreshBoneTransforms();
	TestTrue(TEXT("The player's animation slot evaluates the damage clip"), Anim->GetSlotMontageLocalWeight(Combat->GetAnimationSlot()) > 0.1f);
	TestFalse(TEXT("The player changes pose during the damage reaction"), IdleArm.Equals(
		Mesh->GetBoneQuaternion(TEXT("LeftArm"), EBoneSpaces::ComponentSpace), 0.001f));
	Player->Move(FInputActionValue(FVector2D(0.f, 1.f)));
	TestTrue(TEXT("Movement waits for the brief reaction"), Player->GetPendingMovementInputVector().IsNearlyZero());
	Player->DodgeSprintPressed();
	TestFalse(TEXT("The reaction prevents starting a dodge"), Player->bIsDodging);
	Combat->StartGuard();
	Combat->Attack();
	TestFalse(TEXT("The reaction prevents starting another attack"), Combat->IsAttacking());
	TestFalse(TEXT("The reaction prevents starting guard"), Combat->IsGuarding());
	const float Remaining = World->GetTimerManager().GetTimerRemaining(Player->HitReactionTimerHandle);
	HitPlayer(Incoming);
	TestEqual(TEXT("Additional hits still deal damage"), Health->GetResourceValue(), 80.f);
	TestEqual(TEXT("Additional hits do not extend the current reaction"), World->GetTimerManager().GetTimerRemaining(Player->HitReactionTimerHandle), Remaining);
	Player->EndHitReaction();
	TestTrue(TEXT("The player can act after recovery"), Player->CanStartStaffAttack());
	Player->Move(FInputActionValue(FVector2D(0.f, 1.f)));
	TestFalse(TEXT("Movement works after recovery"), Player->GetPendingMovementInputVector().IsNearlyZero());
	Player->ConsumeMovementInputVector();
	Combat->StartGuard();
	HitPlayer(-Incoming);
	TestTrue(TEXT("A rear hit triggers a reaction through guard"), Player->IsHitReacting());
	TestFalse(TEXT("An unblocked rear hit lowers guard"), Combat->IsGuarding());
	Player->EndHitReaction();
	Player->DodgeSprintPressed();
	TestTrue(TEXT("Dodge works after recovery"), Player->bIsDodging);
	HitPlayer(Incoming);
	TestFalse(TEXT("An unblocked hit stops ongoing dodge movement"), Player->bIsDodging);
	Controller->UnPossess();
	TestFalse(TEXT("Unpossessing ends the damage reaction"), Player->IsHitReacting());
	TestFalse(TEXT("Unpossessing cancels the reaction timer"), World->GetTimerManager().IsTimerActive(Player->HitReactionTimerHandle));
	Controller->Possess(Player);
	HitPlayer(Incoming);
	UGameplayStatics::ApplyDamage(Player, 1000.f, nullptr, nullptr, nullptr);
	TestTrue(TEXT("A lethal hit takes priority over the damage reaction"), Player->IsDead());
	TestFalse(TEXT("Death clears the reaction state"), Player->IsHitReacting());
	TestFalse(TEXT("Death clears the reaction timer"), World->GetTimerManager().IsTimerActive(Player->HitReactionTimerHandle));
	TestEqual(TEXT("Death plays its own animation"), Mesh->GetSingleNodeInstance()->GetCurrentAsset(), static_cast<UAnimationAsset*>(Player->DeathAnimation.Get()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyChaseTest, "ProjectEgypt.Combat.EnemyChase",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyChaseTest::RunTest(const FString& Parameters)
{
	FMeleeTestWorld TestWorld;
	UClass* EnemyClass = LoadClass<AEnemyCharacter>(nullptr, TEXT("/Game/Characters/skeleton/Blueprint/BP_Skeleton.BP_Skeleton_C"));
	AEnemyCharacter* Enemy = TestWorld.World->SpawnActor<AEnemyCharacter>(EnemyClass, FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	ASetCharacter* Player = TestWorld.World->SpawnActor<ASetCharacter>(FVector(80.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	Player->GetCapsuleComponent()->SetCapsuleSize(25.2f, 57.6f);
	AEnemyAIController* AI = Cast<AEnemyAIController>(Enemy->GetController());
	FAIMoveRequest OldRequest;
	OldRequest.SetGoalActor(Player);
	OldRequest.SetAcceptanceRadius(AI->ChaseAcceptanceRadius);
	OldRequest.SetReachTestIncludesAgentRadius(true);
	OldRequest.SetReachTestIncludesGoalRadius(true);
	TestTrue(TEXT("The old chase can stop outside the skeleton's 70cm attack range"), AI->GetPathFollowingComponent()->HasReached(OldRequest));
	const FAIMoveRequest NewRequest = AI->BuildChaseMoveRequest(Player);
	TestFalse(TEXT("The new chase keeps approaching at that same distance"), AI->GetPathFollowingComponent()->HasReached(NewRequest));
	Player->SetActorLocation(FVector(45.f, 0.f, 100.f));
	TestTrue(TEXT("The new chase stops inside melee range"), AI->GetPathFollowingComponent()->HasReached(NewRequest));
	AI->TargetActor = Player;
	AI->SetAwareness(EEnemyAwareness::Alerted);
	AI->Tick(0.01f);
	TestEqual(TEXT("A stationary player in range starts an attack"), AI->GetAwareness(), EEnemyAwareness::Attacking);
	const FEnemyAbility Ability = Enemy->GetAbilities()[0];
	AI->Tick(Ability.WindupTime + 0.01f);
	AI->Tick(Ability.ActiveTime + 0.01f);
	AI->Tick(Ability.RecoveryTime + 0.01f);
	AI->Tick(Ability.Cooldown + 0.01f);
	TestEqual(TEXT("The skeleton attacks again without requiring player movement"), AI->GetAwareness(), EEnemyAwareness::Attacking);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLockOnCameraTest, "ProjectEgypt.Combat.LockOnCamera",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLockOnCameraTest::RunTest(const FString& Parameters)
{
	FMeleeTestWorld TestWorld;
	ASetCharacter* Player = TestWorld.World->SpawnActor<ASetCharacter>(FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	AEnemyCharacter* Target = TestWorld.World->SpawnActor<AEnemyCharacter>(FVector(400.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	AAIController* Controller = TestWorld.World->SpawnActor<AAIController>();
	Controller->Possess(Player);
	Controller->bSetControlRotationFromPawnOrientation = false;
	Controller->SetControlRotation(FRotator(30.f, 0.f, 0.f));
	Player->bIsLockedOn = true;
	Player->LockOnTarget = Target;
	Player->bDrawLockOnMarker = false;
	TestEqual(TEXT("Enemy bodies do not collapse the camera boom"), Target->GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_Camera), ECR_Ignore);
	Player->FollowCamera->SetWorldLocation(FVector(-400.f, 0.f, 200.f));
	Player->UpdateLockOn(3.f);
	TestTrue(TEXT("Lock-on uses its default camera pitch after looking up"), FMath::IsNearlyZero(
		FMath::FindDeltaAngleDegrees(Player->LockOnCameraPitch, Controller->GetControlRotation().Pitch), 0.01f));
	Controller->SetControlRotation(FRotator(-40.f, 0.f, 0.f));
	Player->UpdateLockOn(3.f);
	TestTrue(TEXT("Lock-on uses the same default pitch after looking down"), FMath::IsNearlyZero(
		FMath::FindDeltaAngleDegrees(Player->LockOnCameraPitch, Controller->GetControlRotation().Pitch), 0.01f));
	Target->SetActorLocation(FVector(50.f, 50.f, 500.f));
	Player->UpdateLockOn(0.1f);
	const float FirstClosePitch = FRotator::NormalizeAxis(Controller->GetControlRotation().Pitch);
	const float MinPitch = FMath::Min(Player->LockOnCameraPitch, Player->LockOnCloseCameraPitch);
	const float MaxPitch = FMath::Max(Player->LockOnCameraPitch, Player->LockOnCloseCameraPitch);
	TestTrue(TEXT("Closing distance blends toward the close-range pitch without snapping"),
		FirstClosePitch > MinPitch && FirstClosePitch < MaxPitch);
	TestTrue(TEXT("Lock-on still pans horizontally toward the target"), Controller->GetControlRotation().Yaw > 1.f);
	Player->UpdateLockOn(3.f);
	TestTrue(TEXT("Close range settles at its configured tilt despite target height"), FMath::IsNearlyZero(
		FMath::FindDeltaAngleDegrees(Player->LockOnCloseCameraPitch, Controller->GetControlRotation().Pitch), 0.01f));
	Target->SetActorLocation(FVector(400.f, 0.f, 100.f));
	Player->UpdateLockOn(0.1f);
	const float RetreatPitch = FRotator::NormalizeAxis(Controller->GetControlRotation().Pitch);
	TestTrue(TEXT("Retreating eases back toward the normal tilt"), RetreatPitch > MinPitch && RetreatPitch < MaxPitch);
	Player->LockOnCameraIdleTime = 0.f;
	Controller->SetControlRotation(FRotator(Player->LockOnCameraPitch, 0.f, 0.f));
	Player->SetActorLocation(FVector(0.f, 10.f, 100.f));
	Player->FollowCamera->SetWorldLocation(FVector(-400.f, 10.f, 200.f));
	Target->SetActorLocation(FVector(50.f, 0.f, 100.f));
	Player->UpdateLockOn(0.1f);
	TestTrue(TEXT("A small close-range sidestep causes a gentle correction"), FMath::Abs(
		FRotator::NormalizeAxis(Controller->GetControlRotation().Yaw)) < 2.f);
	Player->SetActorLocation(FVector(0.f, 0.f, 100.f));
	Player->LockOnCameraIdleTime = 0.f;
	Player->SetActorRotation(FRotator::ZeroRotator);
	Player->FollowCamera->SetRelativeLocation(FVector::ZeroVector);
	Player->FollowCamera->SetRelativeRotation(FRotator::ZeroRotator);
	Controller->SetControlRotation(FRotator(Player->LockOnCameraPitch, 0.f, 0.f));
	Player->CameraBoom->TickComponent(0.1f, LEVELTICK_All, nullptr);
	Target->SetActorLocation(FVector(5.f, 0.f, 100.f));
	Player->UpdateLockOn(0.1f);
	const float YawBeforeCrossing = Controller->GetControlRotation().Yaw;
	Player->CameraBoom->TickComponent(0.1f, LEVELTICK_All, nullptr);
	Target->SetActorLocation(FVector(-5.f, 0.f, 100.f));
	Player->UpdateLockOn(0.1f);
	TestTrue(TEXT("Passing the target does not flip the camera around the player"), FMath::Abs(
		FMath::FindDeltaAngleDegrees(YawBeforeCrossing, Controller->GetControlRotation().Yaw)) < 5.f);
	const FVector OriginalSocketOffset = Player->CameraBoom->SocketOffset;
	Player->UpdateLockOnCameraFraming(0.1f);
	TestTrue(TEXT("Stationary lock-on uses neutral shoulder framing"), Player->CameraBoom->SocketOffset.Equals(OriginalSocketOffset, 0.001f));
	Player->Move(FInputActionValue(FVector2D(-1.f, 0.f)));
	Player->UpdateLockOnCameraFraming(0.1f);
	TestTrue(TEXT("Left strafing smoothly moves the camera to the right shoulder"), Player->CameraBoom->SocketOffset.Y > OriginalSocketOffset.Y &&
		Player->CameraBoom->SocketOffset.Y < OriginalSocketOffset.Y + Player->LockOnShoulderOffset);
	Player->Move(FInputActionValue(FVector2D(1.f, 0.f)));
	Player->UpdateLockOnCameraFraming(0.1f);
	TestTrue(TEXT("Right strafing smoothly moves the camera to the left shoulder"), Player->CameraBoom->SocketOffset.Y < OriginalSocketOffset.Y &&
		Player->CameraBoom->SocketOffset.Y > OriginalSocketOffset.Y - Player->LockOnShoulderOffset);
	Player->StopMoving();
	Player->UpdateLockOnCameraFraming(1.f);
	TestTrue(TEXT("Stopping recenters shoulder framing"), Player->CameraBoom->SocketOffset.Equals(OriginalSocketOffset, 0.001f));
	Player->Move(FInputActionValue(FVector2D(-1.f, 0.f)));
	Player->UpdateLockOnCameraFraming(0.1f);
	Player->SetActorRotation(FRotator::ZeroRotator);
	Player->FollowCamera->SetWorldRotation(FRotator(Player->LockOnCameraPitch, 0.f, 0.f));
	Player->FollowCamera->SetWorldLocation(FVector(-400.f, Player->CameraBoom->SocketOffset.Y, 200.f));
	Controller->SetControlRotation(FRotator(Player->LockOnCameraPitch, 0.f, 0.f));
	Target->SetActorLocation(FVector(5.f, 0.f, 100.f));
	Player->UpdateLockOn(0.1f);
	TestTrue(TEXT("The shoulder offset does not cause close-range camera orbiting"), FMath::Abs(
		FRotator::NormalizeAxis(Controller->GetControlRotation().Yaw)) < 1.f);
	Player->SetActorRotation(FRotator::ZeroRotator);
	Player->FollowCamera->SetRelativeLocation(FVector::ZeroVector);
	Player->FollowCamera->SetRelativeRotation(FRotator::ZeroRotator);
	Controller->SetControlRotation(FRotator(Player->LockOnCameraPitch, 0.f, 0.f));
	AActor* CameraWall = TestWorld.AddWall(FVector(-55.f, 0.f, 100.f), FVector(5.f, 200.f, 200.f));
	Cast<UBoxComponent>(CameraWall->GetRootComponent())->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
	Player->CameraBoom->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("The camera sweep detects a real wall behind the player"), Player->CameraBoom->IsCollisionFixApplied());
	Player->UpdateLockOn(0.1f);
	TestTrue(TEXT("A wall-retracted camera does not overcorrect the shoulder offset"), FMath::Abs(
		FRotator::NormalizeAxis(Controller->GetControlRotation().Yaw)) < 1.f);
	CameraWall->Destroy();
	Player->StopMoving();
	Player->UpdateLockOnCameraFraming(1.f);
	Player->SetActorRotation(FRotator::ZeroRotator);
	Target->SetActorLocation(FVector(300.f, 0.f, 100.f));
	Player->FollowCamera->SetWorldRotation(FRotator(Player->LockOnCameraPitch, 90.f, 0.f));
	Player->FollowCamera->SetWorldLocation(FVector(0.f, -400.f, 200.f));
	Controller->SetControlRotation(FRotator(Player->LockOnCameraPitch, 90.f, 0.f));
	Player->LockOnCameraIdleTime = 0.f;
	Player->CameraTrackedTarget.Reset();
	Player->LockOnCameraCatchUpBlend = 0.f;
	Player->UpdateLockOn(0.9f);
	const float ErrorBeforeRecenter = FMath::Abs(FMath::FindDeltaAngleDegrees(Player->GetActorRotation().Yaw, Controller->GetControlRotation().Yaw));
	TestTrue(TEXT("Idle camera does not force a behind-player view before the delay"), ErrorBeforeRecenter > 20.f);
	Player->UpdateLockOn(0.11f);
	const float ErrorDuringRecenter = FMath::Abs(FMath::FindDeltaAngleDegrees(Player->GetActorRotation().Yaw, Controller->GetControlRotation().Yaw));
	TestTrue(TEXT("After one idle second the camera smoothly returns behind the player"), ErrorDuringRecenter < ErrorBeforeRecenter && ErrorDuringRecenter > 0.1f);
	Player->UpdateLockOn(3.f);
	TestTrue(TEXT("The idle camera settles behind the player"), FMath::Abs(FMath::FindDeltaAngleDegrees(
		Player->GetActorRotation().Yaw, Controller->GetControlRotation().Yaw)) < 0.1f);
	Player->Move(FInputActionValue(FVector2D(1.f, 0.f)));
	TestEqual(TEXT("Movement immediately resets the idle delay"), Player->LockOnCameraIdleTime, 0.f);
	Player->UpdateLockOn(0.1f);
	TestTrue(TEXT("Moving again cancels behind-player recentering"), FMath::Abs(FMath::FindDeltaAngleDegrees(
		Player->GetActorRotation().Yaw, Controller->GetControlRotation().Yaw)) > 20.f);
	Player->ClearLockOn();
	TestEqual(TEXT("Unlocking clears the recenter delay"), Player->LockOnCameraIdleTime, 0.f);
	Player->UpdateLockOnCameraFraming(1.f);
	TestTrue(TEXT("Unlocking restores the authored camera offset"), Player->CameraBoom->SocketOffset.Equals(OriginalSocketOffset, 0.001f));
	TestFalse(TEXT("Unlocking returns to the free camera"), Player->bIsLockedOn);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLockOnCatchUpTest, "ProjectEgypt.Combat.LockOnCatchUp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLockOnCatchUpTest::RunTest(const FString& Parameters)
{
	const auto RunTracking = [this](bool bAdaptive)
	{
		FMeleeTestWorld TestWorld;
		ASetCharacter* Player = TestWorld.World->SpawnActor<ASetCharacter>(FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
		AEnemyCharacter* Target = TestWorld.World->SpawnActor<AEnemyCharacter>(FVector(400.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
		AAIController* Controller = TestWorld.World->SpawnActor<AAIController>();
		Controller->Possess(Player);
		Controller->bSetControlRotationFromPawnOrientation = false;
		Controller->SetControlRotation(FRotator(Player->LockOnCameraPitch, 0.f, 0.f));
		Player->bIsLockedOn = true;
		Player->LockOnTarget = Target;
		Player->bDrawLockOnMarker = false;
		Player->CameraBoom->bDoCollisionTest = false;
		if (!bAdaptive)
		{
			Player->LockOnCameraCatchUpInterpSpeed = Player->LockOnCameraInterpSpeed;
		}
		for (int32 Frame = 0; Frame < 120; ++Frame)
		{
			Player->CameraBoom->TickComponent(1.f / 60.f, LEVELTICK_All, nullptr);
		}
		Player->UpdateLockOn(1.f / 60.f);
		for (int32 Frame = 1; Frame <= 30; ++Frame)
		{
			Target->SetActorLocation(FVector(400.f, 2.f * Frame, 100.f));
			Player->CameraBoom->TickComponent(1.f / 60.f, LEVELTICK_All, nullptr);
			Player->UpdateLockOn(1.f / 60.f);
		}
		TestTrue(TEXT("Small target movements keep gentle tracking"), Player->LockOnCameraCatchUpBlend < 0.01f);
		float PeakBoost = 0.f;
		for (int32 Frame = 1; Frame <= 36; ++Frame)
		{
			Target->SetActorLocation(FVector(400.f, 60.f + 40.f * Frame, 100.f));
			Player->CameraBoom->TickComponent(1.f / 60.f, LEVELTICK_All, nullptr);
			const float PreviousYaw = Controller->GetControlRotation().Yaw;
			Player->UpdateLockOn(1.f / 60.f);
			PeakBoost = FMath::Max(PeakBoost, Player->LockOnCameraCatchUpBlend);
			TestTrue(TEXT("Catch-up respects its turn-rate limit"), FMath::Abs(FMath::FindDeltaAngleDegrees(
				PreviousYaw, Controller->GetControlRotation().Yaw)) <= Player->LockOnCameraCatchUpMaxYawSpeed / 60.f + 0.01f);
		}
		TestTrue(TEXT("A fast target approaching the frame edge activates catch-up"), PeakBoost > 0.1f);
		TestEqual(TEXT("Target movement delays idle recentering even when the player stands still"), Player->LockOnCameraIdleTime, 0.f);
		const FVector Focus = (Player->GetActorLocation() + Player->CameraBoom->TargetOffset + Player->GetLockOnTargetPoint(Target)) * 0.5;
		const float ErrorAfterDash = FMath::Abs(FMath::FindDeltaAngleDegrees(Controller->GetControlRotation().Yaw,
			(Focus - Player->FollowCamera->GetComponentLocation()).Rotation().Yaw));
		const float BoostAfterDash = Player->LockOnCameraCatchUpBlend;
		Player->CameraBoom->TickComponent(1.f / 60.f, LEVELTICK_All, nullptr);
		Player->UpdateLockOn(1.f / 60.f);
		TestTrue(TEXT("Stopping does not drop the catch-up response in one frame"), Player->LockOnCameraCatchUpBlend >= BoostAfterDash * 0.9f);
		for (int32 Frame = 0; Frame < 300; ++Frame)
		{
			Player->CameraBoom->TickComponent(1.f / 60.f, LEVELTICK_All, nullptr);
			Player->UpdateLockOn(1.f / 60.f);
		}
		TestTrue(TEXT("Tracking settles back to its normal response"), Player->LockOnCameraCatchUpBlend < 0.01f);
		TestTrue(TEXT("Idle recentering resumes after the target settles"), Player->LockOnCameraIdleTime > 1.f);
		AEnemyCharacter* NextTarget = TestWorld.World->SpawnActor<AEnemyCharacter>(FVector(600.f, -200.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
		Player->LockOnTarget = NextTarget;
		Player->UpdateLockOn(1.f / 60.f);
		TestEqual(TEXT("Switching targets does not interpret the new position as a dash"), Player->LockOnCameraCatchUpBlend, 0.f);
		Player->LockOnCameraCatchUpBlend = 0.5f;
		Player->ClearLockOn();
		TestEqual(TEXT("Unlocking clears the catch-up response"), Player->LockOnCameraCatchUpBlend, 0.f);
		TestFalse(TEXT("Unlocking clears target motion history"), Player->CameraTrackedTarget.IsValid());
		return ErrorAfterDash;
	};
	const float NormalError = RunTracking(false);
	const float AdaptiveError = RunTracking(true);
	TestTrue(TEXT("Adaptive tracking closes the gap faster than normal smoothing during a dash"), AdaptiveError < NormalError * 0.85f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCameraFollowTest, "ProjectEgypt.Combat.CameraFollow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCameraFollowTest::RunTest(const FString& Parameters)
{
	FMeleeTestWorld TestWorld;
	ASetCharacter* Player = TestWorld.World->SpawnActor<ASetCharacter>(FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	USpringArmComponent* Boom = Player->FindComponentByClass<USpringArmComponent>();
	UCameraComponent* Camera = Player->FindComponentByClass<UCameraComponent>();
	TestTrue(TEXT("The camera follows position with substepped lag"), Boom->bEnableCameraLag && Boom->bUseCameraLagSubstepping);
	TestFalse(TEXT("Camera rotation does not receive a second layer of lag"), Boom->bEnableCameraRotationLag);
	Boom->bDoCollisionTest = false;
	for (int32 Frame = 0; Frame < 120; ++Frame)
	{
		Boom->TickComponent(1.f / 60.f, LEVELTICK_All, nullptr);
	}
	const FVector StartCamera = Camera->GetComponentLocation();
	const FVector StartPlayer = Player->GetActorLocation();
	const FVector ArmOffset = StartCamera - StartPlayer;
	float PeakLag = 0.f;
	for (int32 Frame = 1; Frame <= 12; ++Frame)
	{
		Player->SetActorLocation(StartPlayer - FVector(200.f * Frame / 12.f, 0.f, 0.f));
		Boom->TickComponent(1.f / 60.f, LEVELTICK_All, nullptr);
		const float Lag = FVector::Dist(Camera->GetComponentLocation(), Player->GetActorLocation() + ArmOffset);
		PeakLag = FMath::Max(PeakLag, Lag);
		TestTrue(TEXT("Dodge follow lag stays within its distance limit"), Lag <= Boom->CameraLagMaxDistance + 0.1f);
		if (Frame == 1)
		{
			TestTrue(TEXT("The player moves first and the camera follows afterward"),
				FVector::Dist(StartCamera, Camera->GetComponentLocation()) < FVector::Dist(StartPlayer, Player->GetActorLocation()) * 0.5f);
		}
	}
	TestTrue(TEXT("A backward dodge leaves visible breathing room for the follow camera"), PeakLag > 30.f);
	for (int32 Frame = 0; Frame < 90; ++Frame)
	{
		Boom->TickComponent(1.f / 60.f, LEVELTICK_All, nullptr);
	}
	TestTrue(TEXT("The camera catches up after the dodge instead of keeping a permanent offset"),
		Camera->GetComponentLocation().Equals(Player->GetActorLocation() + ArmOffset, 0.1f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyAttackMovementTest, "ProjectEgypt.Combat.EnemyAttackMovement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyAttackMovementTest::RunTest(const FString& Parameters)
{
	FMeleeTestWorld TestWorld;
	UWorld* World = TestWorld.World;
	AEnemyCharacter* Enemy = World->SpawnActor<AEnemyCharacter>(FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	ASetCharacter* Player = World->SpawnActor<ASetCharacter>(FVector(300.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	AEnemyAIController* AI = Cast<AEnemyAIController>(Enemy->GetController());
	UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	Movement->SetMovementMode(MOVE_Flying);
	FEnemyAbility& Ability = Enemy->Abilities[0];
	Ability.WindupTime = 0.6f;
	Ability.ActiveTime = 0.31f;
	Ability.RecoveryTime = 1.49f;
	Ability.MontagePlayRate = 1.25f;
	Ability.WindupTrackingSpeed = 400.f;
	Ability.CommittedAdvanceDistance = 160.f;
	const auto BeginSwing = [&]
	{
		AI->SetAwareness(EEnemyAwareness::Unaware);
		AI->TargetActor = Player;
		AI->CurrentAbilityIndex = 0;
		AI->SetAwareness(EEnemyAwareness::Attacking);
	};
	const auto Motion = [&]
	{
		return StaticCastSharedPtr<FRootMotionSource_ConstantForce>(Movement->GetRootMotionSourceByID(AI->AttackRootMotionSourceID));
	};
	BeginSwing();
	TestTrue(TEXT("A 25 percent playback increase scales windup to 80 percent duration"), FMath::IsNearlyEqual(AI->PhaseTimeRemaining, 0.48f, 0.0001f));
	TestTrue(TEXT("Active and recovery timing scale with animation playback"), FMath::IsNearlyEqual(Ability.GetActiveDuration(), 0.248f, 0.0001f) &&
		FMath::IsNearlyEqual(Ability.GetRecoveryDuration(), 1.192f, 0.0001f));
	AI->UpdateAttackMovement(0.05f, Ability);
	if (!TestTrue(TEXT("An advancing attack creates capsule movement"), Motion().IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("Windup tracks toward the retreating target"), Motion()->Force.X > 0.f);
	Movement->TickComponent(0.05f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Windup movement moves the actor in world space"), Enemy->GetActorLocation().X > 1.f);
	AActor* Wall = TestWorld.AddWall(FVector(85.f, 0.f, 100.f), FVector(5.f, 200.f, 200.f));
	Cast<UPrimitiveComponent>(Wall->GetRootComponent())->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	AI->UpdateAttackMovement(0.2f, Ability);
	Movement->TickComponent(0.2f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Attack advance respects wall collision"), Enemy->GetActorLocation().X < 45.f);
	Wall->Destroy();
	Enemy->SetActorLocation(FVector(0.f, 0.f, 100.f));
	AI->AbilityPhase = EAbilityPhase::Active;
	AI->PhaseTimeRemaining = Ability.UninterruptibleTimeBeforeImpact;
	AI->UpdateAttackMovement(0.05f, Ability);
	TestTrue(TEXT("The strike commits its movement direction"), AI->bAttackDirectionCommitted);
	const FVector StrikeDirection = Motion()->Force.GetSafeNormal();
	Player->SetActorLocation(FVector(0.f, 300.f, 100.f));
	AI->UpdateAttackMovement(0.05f, Ability);
	TestTrue(TEXT("The committed strike does not home after a sidestep"), Motion()->Force.GetSafeNormal().Equals(StrikeDirection, 0.001f));
	AI->CommittedDistanceMoved = Ability.CommittedAdvanceDistance;
	AI->UpdateAttackMovement(0.05f, Ability);
	TestTrue(TEXT("The committed step has a distance limit"), Motion()->Force.IsNearlyZero());
	AI->Tick(Ability.GetActiveDuration() + 0.01f);
	TestEqual(TEXT("Impact ends the attack movement"), AI->AttackRootMotionSourceID, static_cast<uint16>(0));
	BeginSwing();
	UGameplayStatics::ApplyDamage(Enemy, 1.f, nullptr, Player, nullptr);
	TestEqual(TEXT("An early hit interruption cancels attack movement"), AI->AttackRootMotionSourceID, static_cast<uint16>(0));
	BeginSwing();
	AI->AbilityPhase = EAbilityPhase::Active;
	AI->NotifyParried();
	TestEqual(TEXT("A perfect parry cancels attack movement"), AI->AttackRootMotionSourceID, static_cast<uint16>(0));
	BeginSwing();
	Enemy->Die();
	TestEqual(TEXT("Death cancels attack movement"), AI->AttackRootMotionSourceID, static_cast<uint16>(0));
	UClass* SkeletonClass = LoadClass<AEnemyCharacter>(nullptr, TEXT("/Game/Characters/skeleton/Blueprint/BP_Skeleton.BP_Skeleton_C"));
	AEnemyCharacter* Skeleton = World->SpawnActor<AEnemyCharacter>(SkeletonClass, FVector(1000.f, 0.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	Player->SetActorLocation(FVector(1300.f, 0.f, 100.f));
	AEnemyAIController* SkeletonAI = Cast<AEnemyAIController>(Skeleton->GetController());
	Skeleton->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	SkeletonAI->TargetActor = Player;
	SkeletonAI->CurrentAbilityIndex = 0;
	SkeletonAI->SetAwareness(EEnemyAwareness::Attacking);
	UAnimInstance* SkeletonAnim = Skeleton->GetMesh()->GetAnimInstance();
	if (!TestNotNull(TEXT("The skeleton attack montage is playing"), SkeletonAnim->GetCurrentActiveMontage()))
	{
		return false;
	}
	TestEqual(TEXT("The saved skeleton attack is 25 percent faster"), SkeletonAnim->Montage_GetPlayRate(SkeletonAnim->GetCurrentActiveMontage()), 1.25f);
	SkeletonAI->Tick(0.05f);
	Skeleton->GetMesh()->TickAnimation(0.05f, false);
	Skeleton->GetCharacterMovement()->TickComponent(0.05f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("The animated skeleton advances its capsule during the windup"), Skeleton->GetActorLocation().X > 1001.f);
	Skeleton->Die();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLockOnMovementTest, "ProjectEgypt.Combat.LockOnMovement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLockOnMovementTest::RunTest(const FString& Parameters)
{
	FMeleeTestWorld TestWorld;
	ASetCharacter* Player = TestWorld.World->SpawnActor<ASetCharacter>(FVector(0.f, 0.f, 100.f), FRotator(0.f, 90.f, 0.f), TestWorld.Spawn);
	AEnemyCharacter* Target = TestWorld.World->SpawnActor<AEnemyCharacter>(FVector(0.f, 300.f, 100.f), FRotator::ZeroRotator, TestWorld.Spawn);
	AAIController* Controller = TestWorld.World->SpawnActor<AAIController>();
	Controller->Possess(Player);
	Controller->bSetControlRotationFromPawnOrientation = false;
	Controller->SetControlRotation(FRotator(0.f, 90.f, 0.f));
	Player->FollowCamera->SetWorldRotation(FRotator::ZeroRotator);
	Player->bIsLockedOn = true;
	Player->LockOnTarget = Target;
	Player->bDrawLockOnMarker = false;
	Player->Move(FInputActionValue(FVector2D(1.f, 0.f)));
	const FVector Right = Player->DesiredMovementDirection;
	TestTrue(TEXT("D follows the rendered camera's right direction"), Right.Equals(FVector(0.f, 1.f, 0.f), 0.001f));
	Player->SetActorLocation(FVector(70.f, 0.f, 100.f));
	Player->SetActorRotation(FRotator(0.f, 180.f, 0.f));
	Target->SetActorLocation(FVector(-100.f, 100.f, 100.f));
	Player->FollowCamera->SetWorldRotation(FRotator::ZeroRotator);
	Player->Move(FInputActionValue(FVector2D(1.f, 0.f)));
	TestTrue(TEXT("Target position and character facing do not bend a right strafe"), Player->DesiredMovementDirection.Equals(Right, 0.001f));
	Player->FollowCamera->SetWorldRotation(FRotator(0.f, 90.f, 0.f));
	Player->Move(FInputActionValue(FVector2D(1.f, 0.f)));
	TestTrue(TEXT("Turning the camera changes screen-right movement"), Player->DesiredMovementDirection.Equals(FVector(-1.f, 0.f, 0.f), 0.001f));
	Player->Move(FInputActionValue(FVector2D(0.f, 1.f)));
	TestTrue(TEXT("W follows the camera's forward direction"), Player->DesiredMovementDirection.Equals(FVector(0.f, 1.f, 0.f), 0.001f));
	Player->Move(FInputActionValue(FVector2D(1.f, 1.f)));
	TestTrue(TEXT("Diagonal movement stays normalized"), FMath::IsNearlyEqual(Player->DesiredMovementDirection.Size(), 1.0, 0.001));
	Player->UpdateLockOn(0.1f);
	TestTrue(TEXT("The character still faces the enemy while moving relative to the camera"), FMath::Abs(FMath::FindDeltaAngleDegrees(
		Player->GetActorRotation().Yaw, (Target->GetActorLocation() - Player->GetActorLocation()).Rotation().Yaw)) < 0.1f);
	Player->ClearLockOn();
	Controller->SetControlRotation(FRotator::ZeroRotator);
	Player->Move(FInputActionValue(FVector2D(1.f, 0.f)));
	TestTrue(TEXT("Free movement retains normal control-relative input"), Player->DesiredMovementDirection.Equals(FVector(0.f, 1.f, 0.f), 0.001f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyAbilitySelectionTest, "ProjectEgypt.Combat.EnemyAbilitySelection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyAbilitySelectionTest::RunTest(const FString& Parameters)
{
	FMeleeTestWorld TestWorld;
	AEnemyCharacter* Enemy = TestWorld.World->SpawnActor<AEnemyCharacter>();
	AEnemyAIController* AI = Cast<AEnemyAIController>(Enemy->GetController());
	Enemy->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Enemy->Abilities.SetNum(3);
	Enemy->Abilities[0].SelectionWeight = 6.f;
	Enemy->Abilities[1].SelectionWeight = 2.f;
	Enemy->Abilities[2].SelectionWeight = 2.f;
	Enemy->Abilities[2].AbilityType = EEnemyAbilityType::LeapSlam;
	AI->AbilityCooldowns.Init(0.f, 3);
	int32 Counts[3] = {};
	for (int32 Sample = 0; Sample < 1000; ++Sample)
	{
		const int32 Choice = AI->SelectWeightedAbility(100.f, (Sample + 0.5f) / 1000.f);
		if (!TestTrue(TEXT("A usable attack is selected"), Choice >= 0 && Choice < 3))
		{
			return false;
		}
		++Counts[Choice];
	}
	TestEqual(TEXT("Single swipes receive sixty percent of the selection range"), Counts[0], 600);
	TestEqual(TEXT("Double swipes receive twenty percent"), Counts[1], 200);
	TestEqual(TEXT("Leaps receive twenty percent"), Counts[2], 200);
	AI->AbilityCooldowns[0] = 1.f;
	TestEqual(TEXT("An attack on cooldown is excluded"), AI->SelectWeightedAbility(100.f, 0.f), 1);
	Enemy->Abilities[1].SelectionWeight = 0.f;
	TestEqual(TEXT("Zero weight disables an attack"), AI->SelectWeightedAbility(100.f, 0.f), 2);
	Enemy->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	TestEqual(TEXT("The leap cannot start in midair"), AI->SelectWeightedAbility(100.f, 0.f), INDEX_NONE);
	Enemy->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	TestEqual(TEXT("Attacks outside their range are excluded"), AI->SelectWeightedAbility(1000.f, 0.f), INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyLeapTest, "ProjectEgypt.Combat.EnemyLeap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyLeapTest::RunTest(const FString& Parameters)
{
	FMeleeTestWorld TestWorld;
	UWorld* World = TestWorld.World;
	AActor* Floor = TestWorld.AddWall(FVector(0.f, 0.f, -10.f), FVector(2000.f, 2000.f, 10.f));
	Cast<UPrimitiveComponent>(Floor->GetRootComponent())->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	UClass* WarriorClass = LoadClass<AEnemyCharacter>(nullptr,
		TEXT("/Game/Characters/skeleton/Blueprint/BP_Skeleton_Warrior.BP_Skeleton_Warrior_C"));
	if (!TestNotNull(TEXT("The saved warrior exists"), WarriorClass))
	{
		return false;
	}
	AEnemyCharacter* Enemy = World->SpawnActor<AEnemyCharacter>(WarriorClass, FVector(0.f, 0.f, 62.f), FRotator::ZeroRotator, TestWorld.Spawn);
	Enemy->SetActorScale3D(FVector::OneVector);
	Enemy->GetCapsuleComponent()->SetCapsuleSize(30.f, 60.f);
	AEnemyAIController* AI = Cast<AEnemyAIController>(Enemy->GetController());
	AI->SetActorTickEnabled(false);
	AI->bDrawDebug = false;
	const int32 LeapIndex = Enemy->Abilities.IndexOfByPredicate([](const FEnemyAbility& Ability)
	{
		return Ability.AbilityType == EEnemyAbilityType::LeapSlam;
	});
	if (!TestTrue(TEXT("The saved warrior has the leap ability"), LeapIndex != INDEX_NONE))
	{
		return false;
	}
	const FEnemyAbility Leap = Enemy->Abilities[LeapIndex];
	TestEqual(TEXT("The warrior has exactly three attack patterns"), Enemy->Abilities.Num(), 3);
	TestEqual(TEXT("The saved double-swipe weight is two"), Enemy->Abilities[0].SelectionWeight, 2.f);
	TestEqual(TEXT("The saved single-swipe weight is six"), Enemy->Abilities[1].SelectionWeight, 6.f);
	TestEqual(TEXT("The saved leap weight is two"), Leap.SelectionWeight, 2.f);
	const auto SpawnPlayer = [&](FVector Location)
	{
		ASetCharacter* Player = World->SpawnActor<ASetCharacter>(Location, FRotator::ZeroRotator, TestWorld.Spawn);
		Player->GetCapsuleComponent()->SetCapsuleSize(25.f, 58.f);
		AAIController* Controller = World->SpawnActor<AAIController>();
		Controller->Possess(Player);
		Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		Player->GetCharacterMovement()->SetComponentTickEnabled(false);
		Player->FindComponentByClass<UStaffCombatComponent>()->bShowCombatDebug = false;
		return Player;
	};
	ASetCharacter* Player = SpawnPlayer(FVector(130.f, 0.f, 60.f));
	UHealthComponent* Health = Player->FindComponentByClass<UHealthComponent>();
	UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	Movement->SetMovementMode(MOVE_Walking);
	const ASetCharacter* CameraDefaults = LoadClass<ASetCharacter>(nullptr,
		TEXT("/Game/Player/BP_SetCharacter.BP_SetCharacter_C"))->GetDefaultObject<ASetCharacter>();
	Player->CameraBoom->TargetOffset = CameraDefaults->CameraBoom->TargetOffset;
	Player->CameraBoom->TargetArmLength = CameraDefaults->CameraBoom->TargetArmLength;
	const FVector CameraOffset = Player->CameraBoom->TargetOffset;
	const float CameraArm = Player->CameraBoom->TargetArmLength;
	Player->bIsLockedOn = true;
	Player->LockOnTarget = Enemy;
	Player->bDrawLockOnMarker = false;
	Player->SetActorRotation(FRotator(0.f, 180.f, 0.f));
	Cast<AAIController>(Player->GetController())->bSetControlRotationFromPawnOrientation = false;
	Player->GetController()->SetControlRotation(FRotator(Player->LockOnCameraPitch, 180.f, 0.f));
	bool bRecordAirCamera = true;
	float PeakCameraLift = 0.f;
	float PeakCameraPullback = 0.f;
	float PeakTargetViewAngle = 0.f;
	float PeakPitchStep = 0.f;
	const auto UpdateCamera = [&]
	{
		const float PreviousPitch = Player->GetControlRotation().Pitch;
		Player->UpdateLockOn(1.f / 120.f);
		Player->UpdateLockOnCameraFraming(1.f / 120.f);
		Player->CameraBoom->TickComponent(1.f / 120.f, LEVELTICK_All, nullptr);
		if (bRecordAirCamera && Player->GetLockOnAirborneHeight() > 0.f)
		{
			PeakCameraLift = FMath::Max(PeakCameraLift, static_cast<float>(Player->CameraBoom->TargetOffset.Z - CameraOffset.Z));
			PeakCameraPullback = FMath::Max(PeakCameraPullback, Player->CameraBoom->TargetArmLength - CameraArm);
			PeakPitchStep = FMath::Max(PeakPitchStep, FMath::Abs(FMath::FindDeltaAngleDegrees(PreviousPitch, Player->GetControlRotation().Pitch)));
			const FVector ToEnemy = Player->GetLockOnTargetPoint(Enemy) + FVector(0.f, 0.f, 30.f) - Player->FollowCamera->GetComponentLocation();
			const float ViewAngle = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(ToEnemy, Player->FollowCamera->GetUpVector()),
				FVector::DotProduct(ToEnemy, Player->FollowCamera->GetForwardVector())));
			PeakTargetViewAngle = FMath::Max(PeakTargetViewAngle, FMath::Abs(ViewAngle));
		}
	};
	for (int32 Frame = 0; Frame < 120; ++Frame) { UpdateCamera(); }
	const auto BeginLeap = [&]
	{
		AI->SetAwareness(EEnemyAwareness::Unaware);
		AI->TargetActor = Player;
		AI->CurrentAbilityIndex = LeapIndex;
		AI->SetAwareness(EEnemyAwareness::Attacking);
	};
	const auto Step = [&]
	{
		Movement->TickComponent(1.f / 120.f, LEVELTICK_All, nullptr);
		AI->Tick(1.f / 120.f);
		UpdateCamera();
	};
	BeginLeap();
	TestEqual(TEXT("The leap begins by retreating"), AI->AbilityPhase, EAbilityPhase::Retreat);
	TestFalse(TEXT("The retreat can be interrupted"), AI->IsAttackCommitted());
	for (int32 Frame = 0; AI->AbilityPhase == EAbilityPhase::Retreat && Frame < 180; ++Frame) { Step(); }
	TestTrue(TEXT("The retreat moves the actual capsule backward"), Enemy->GetActorLocation().X < -50.f);
	TestEqual(TEXT("Retreat transitions into the vertical rise"), AI->AbilityPhase, EAbilityPhase::Rising);
	const FVector RiseStart = Enemy->GetActorLocation();
	for (int32 Frame = 0; AI->AbilityPhase == EAbilityPhase::Rising && Frame < 180; ++Frame) { Step(); }
	TestTrue(TEXT("The first jump goes straight up"), FVector::Dist2D(RiseStart, Enemy->GetActorLocation()) < 1.f);
	TestTrue(TEXT("The character visibly rises before travelling forward"), Enemy->GetActorLocation().Z > RiseStart.Z + 100.f);
	TestEqual(TEXT("The apex starts the leap toward the player"), AI->AbilityPhase, EAbilityPhase::Leaping);
	TestTrue(TEXT("The airborne slam is committed"), AI->IsAttackCommitted());
	TestEqual(TEXT("An airborne target suspends idle recentering"), Player->LockOnCameraIdleTime, 0.f);
	TestFalse(TEXT("The slam cannot be parried"), AI->IsInParryWindow());
	AI->NotifyParried();
	TestEqual(TEXT("A parry notification does not cancel the leap"), AI->AbilityPhase, EAbilityPhase::Leaping);
	const FVector Landing = AI->LeapLandingLocation;
	Player->SetActorLocation(FVector(130.f, 20.f, 60.f));
	Step();
	TestTrue(TEXT("The landing point does not follow a late sidestep"), AI->LeapLandingLocation.Equals(Landing));
	TestEqual(TEXT("There is no damage before landing"), Health->GetResourceValue(), 100.f);
	for (int32 Frame = 0; AI->AbilityPhase == EAbilityPhase::Leaping && Frame < 360; ++Frame) { Step(); }
	TestTrue(TEXT("The leap lands on the real floor"), Movement->IsMovingOnGround());
	TestEqual(TEXT("Landing enters recovery"), AI->AbilityPhase, EAbilityPhase::Recovery);
	TestEqual(TEXT("Landing deals one area hit"), Health->GetResourceValue(), 100.f - Leap.Damage);
	const float VerticalHalfFOV = FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(
		Player->FollowCamera->FieldOfView * 0.5f)) / Player->FollowCamera->AspectRatio));
	TestTrue(TEXT("The actual high leap lifts the camera"), PeakCameraLift > 100.f);
	TestTrue(TEXT("The camera pulls back to frame the airborne enemy"), PeakCameraPullback > 100.f);
	TestTrue(FString::Printf(TEXT("The airborne enemy stays within the vertical view (%.1f / %.1f degrees)"),
		PeakTargetViewAngle, VerticalHalfFOV), PeakTargetViewAngle < VerticalHalfFOV);
	TestTrue(TEXT("Vertical tracking does not snap its pitch"), PeakPitchStep < 1.6f);
	for (int32 Frame = 0; Frame < 360; ++Frame) { UpdateCamera(); }
	TestTrue(TEXT("Landing restores the original camera height"), Player->CameraBoom->TargetOffset.Equals(CameraOffset, 0.1f));
	TestTrue(TEXT("Landing restores the original camera distance"), FMath::IsNearlyEqual(Player->CameraBoom->TargetArmLength, CameraArm, 0.1f));
	TestTrue(TEXT("Landing settles back to the close-range tilt"), FMath::Abs(FMath::FindDeltaAngleDegrees(
		Player->GetControlRotation().Pitch, Player->LockOnCloseCameraPitch)) < 0.1f);
	bRecordAirCamera = false;
	Player->ClearLockOn();
	AI->Tick(0.01f);
	TestEqual(TEXT("Recovery does not repeat the landing damage"), Health->GetResourceValue(), 100.f - Leap.Damage);
	AI->Tick(Leap.GetRecoveryDuration() + 0.01f);
	TestTrue(TEXT("The completed leap enters cooldown"), AI->AbilityCooldowns[LeapIndex] > 0.f);

	Enemy->SetActorLocation(FVector(0.f, 0.f, 62.f));
	AActor* RetreatWall = TestWorld.AddWall(FVector(-85.f, 0.f, 100.f), FVector(5.f, 200.f, 200.f));
	Cast<UPrimitiveComponent>(RetreatWall->GetRootComponent())->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	BeginLeap();
	for (int32 Frame = 0; Frame < 12; ++Frame) { Step(); }
	TestTrue(TEXT("The retreat respects wall collision"), Enemy->GetActorLocation().X > -55.f && Enemy->GetActorLocation().X < -10.f);
	TestTrue(TEXT("A hit can cancel the retreat"), AI->TryStartHitReaction(0.1f));
	TestEqual(TEXT("Canceling clears the retreat motion"), AI->AttackRootMotionSourceID, static_cast<uint16>(0));
	TestFalse(TEXT("Canceling clears leap state"), AI->bLeapInProgress);
	RetreatWall->Destroy();
	Enemy->SetActorLocation(FVector(0.f, 0.f, 62.f));
	BeginLeap();
	for (int32 Frame = 0; AI->AbilityPhase == EAbilityPhase::Retreat && Frame < 180; ++Frame) { Step(); }
	Enemy->Die();
	AI->Tick(5.f);
	TestEqual(TEXT("Death clears the pending leap hit"), AI->AbilityPhase, EAbilityPhase::None);
	TestTrue(TEXT("Death clears a pending upward launch"), Movement->PendingLaunchVelocity.IsNearlyZero());
	TestEqual(TEXT("Death prevents delayed area damage"), Health->GetResourceValue(), 100.f - Leap.Damage);

	AEnemyCharacter* ImpactEnemy = World->SpawnActor<AEnemyCharacter>(FVector(1000.f, 0.f, 62.f), FRotator::ZeroRotator, TestWorld.Spawn);
	ImpactEnemy->GetCapsuleComponent()->SetCapsuleSize(30.f, 60.f);
	ImpactEnemy->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	ImpactEnemy->SetActorLocation(FVector(1000.f, 0.f, 62.f));
	ASetCharacter* Grounded = SpawnPlayer(FVector(1100.f, 0.f, 60.f));
	ASetCharacter* Jumping = SpawnPlayer(FVector(900.f, 0.f, 60.f));
	UClass* PlayerClass = LoadClass<ASetCharacter>(nullptr, TEXT("/Game/Player/BP_SetCharacter.BP_SetCharacter_C"));
	const UCharacterMovementComponent* PlayerDefaults = PlayerClass->GetDefaultObject<ASetCharacter>()->GetCharacterMovement();
	Jumping->GetCharacterMovement()->JumpZVelocity = PlayerDefaults->JumpZVelocity;
	Jumping->GetCharacterMovement()->GravityScale = PlayerDefaults->GravityScale;
	Jumping->Jump();
	Jumping->CheckJumpInput(1.f / 120.f);
	for (int32 Frame = 0; Frame < 30; ++Frame)
	{
		Jumping->GetCharacterMovement()->TickComponent(1.f / 120.f, LEVELTICK_All, nullptr);
	}
	TestTrue(TEXT("The player's configured jump clears the shockwave"),
		Jumping->GetActorLocation().Z - 58.f > 2.f + Leap.ImpactHeight);
	ASetCharacter* Dodging = SpawnPlayer(FVector(1000.f, 100.f, 60.f));
	Dodging->StartDodge();
	TestTrue(TEXT("The dodge test uses an actual dodge"), Dodging->IsDodging());
	ASetCharacter* Guarding = SpawnPlayer(FVector(1000.f, -100.f, 60.f));
	Guarding->FindComponentByClass<UStaffCombatComponent>()->StartGuard();
	TestTrue(TEXT("The guard test raises actual guard"), Guarding->FindComponentByClass<UStaffCombatComponent>()->IsGuarding());
	ASetCharacter* Outside = SpawnPlayer(FVector(1500.f, 0.f, 60.f));
	ASetCharacter* Behind = SpawnPlayer(FVector(900.f, 100.f, 60.f));
	ASetCharacter* Blocked = SpawnPlayer(FVector(900.f, -100.f, 60.f));
	TestWorld.AddWall(FVector(950.f, -50.f, 60.f), FVector(8.f, 25.f, 100.f));
	ImpactEnemy->ApplyLeapImpact(Leap);
	const auto HP = [](ASetCharacter* Target) { return Target->FindComponentByClass<UHealthComponent>()->GetResourceValue(); };
	TestEqual(TEXT("The shockwave hits grounded players"), HP(Grounded), 100.f - Leap.Damage);
	TestEqual(TEXT("The shockwave hits behind the enemy too"), HP(Behind), 100.f - Leap.Damage);
	TestEqual(TEXT("Jumping clear of the ground avoids the shockwave"), HP(Jumping), 100.f);
	TestEqual(TEXT("Dodging through impact avoids the shockwave"), HP(Dodging), 100.f);
	TestEqual(TEXT("Holding guard cannot block the shockwave"), HP(Guarding), 100.f - Leap.Damage);
	TestEqual(TEXT("Leaving the radius avoids damage"), HP(Outside), 100.f);
	TestEqual(TEXT("The shockwave cannot damage through walls"), HP(Blocked), 100.f);
	return true;
}

#endif
