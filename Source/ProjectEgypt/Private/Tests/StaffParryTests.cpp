#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "SetCharacter.h"
#include "StaffCombatComponent.h"
#include "AIController.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "InputActionValue.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStaffParryTest, "ProjectEgypt.Combat.Parry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStaffParryTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World))
	{
		return false;
	}
	FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
	WorldContext.SetCurrentWorld(World);
	UGameInstance* GameInstance = NewObject<UGameInstance>(GEngine);
	World->SetGameInstance(GameInstance);
	WorldContext.OwningGameInstance = GameInstance;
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
	ASetCharacter* Character = World->SpawnActor<ASetCharacter>();
	AAIController* Controller = World->SpawnActor<AAIController>();
	if (!TestNotNull(TEXT("Character"), Character) || !TestNotNull(TEXT("Controller"), Controller))
	{
		return false;
	}
	Controller->Possess(Character);
	UStaffCombatComponent* Combat = Character->FindComponentByClass<UStaffCombatComponent>();
	Combat->bShowCombatDebug = false;
	const FVector IncomingDirection = -Character->GetActorForwardVector();
	const FPointDamageEvent FrontHit(10.f, FHitResult(), IncomingDirection, nullptr);
	const FPointDamageEvent BackHit(10.f, FHitResult(), -IncomingDirection, nullptr);
	const auto StartGuard = [&]
	{
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		Combat->StartGuard();
	};

	const float WalkSpeed = Character->GetCharacterMovement()->MaxWalkSpeed;
	StartGuard();
	TestEqual(TEXT("Guard uses half normal walking speed"), Character->GetCharacterMovement()->MaxWalkSpeed, WalkSpeed * 0.5f);
	Character->Move(FInputActionValue(FVector2D(0.f, 1.f)));
	TestFalse(TEXT("Movement input works while guarding"), Character->GetPendingMovementInputVector().IsNearlyZero());
	Character->ConsumeMovementInputVector();
	Combat->ResolveIncomingAttack(IncomingDirection, nullptr);
	Character->DodgeSprintPressed();
	TestEqual(TEXT("Shift uses full walking speed during guard"), Character->GetCharacterMovement()->MaxWalkSpeed, WalkSpeed);
	TestTrue(TEXT("Shift keeps guard raised"), Combat->IsGuarding());
	TestFalse(TEXT("Shift during guard does not dodge"), Character->bIsDodging);
	TestFalse(TEXT("Shift during guard does not sprint"), Character->bIsSprinting);
	TestFalse(TEXT("Shift does not reopen the perfect window"), Combat->IsPerfectParryWindowOpen());
	Character->DodgeSprintReleased();
	TestEqual(TEXT("Releasing Shift restores half speed"), Character->GetCharacterMovement()->MaxWalkSpeed, WalkSpeed * 0.5f);
	Combat->StopGuard();
	TestEqual(TEXT("Lowering guard restores normal walking speed"), Character->GetCharacterMovement()->MaxWalkSpeed, WalkSpeed);
	StartGuard();
	TestEqual(TEXT("Repeated guard does not halve speed again"), Character->GetCharacterMovement()->MaxWalkSpeed, WalkSpeed * 0.5f);
	Character->DodgeSprintPressed();
	Combat->StopGuard();
	TestTrue(TEXT("Held Shift resumes sprint after lowering guard"), Character->bIsSprinting);
	Character->DodgeSprintReleased();
	TestEqual(TEXT("Sprint after guarding restores the original walk speed"), Character->GetCharacterMovement()->MaxWalkSpeed, WalkSpeed);
	Character->DodgeSprintPressed();
	Character->EndDodge();
	Character->StartSprinting();
	TestTrue(TEXT("Sprint begins outside guard"), Character->bIsSprinting);
	StartGuard();
	TestEqual(TEXT("Raising guard while sprinting caps speed at normal walk"), Character->GetCharacterMovement()->MaxWalkSpeed, WalkSpeed);
	TestFalse(TEXT("Raising guard cancels sprint"), Character->bIsSprinting);
	Character->DodgeSprintReleased();
	TestEqual(TEXT("Guard raised during sprint remembers the original walk speed"), Character->GetCharacterMovement()->MaxWalkSpeed, WalkSpeed * 0.5f);
	Combat->StopGuard();

	TestEqual(TEXT("Unguarded hits pass through damage handling"), Character->TakeDamage(10.f, FrontHit, nullptr, nullptr), 10.f);
	StartGuard();
	TestTrue(TEXT("Pressing raises guard"), Combat->IsGuarding());
	TestTrue(TEXT("Pressing opens perfect window"), Combat->IsPerfectParryWindowOpen());
	TestEqual(TEXT("First timely hit is a perfect parry"), Combat->ResolveIncomingAttack(IncomingDirection, nullptr), EStaffDefenseResult::PerfectParry);
	TestTrue(TEXT("Perfect parry leaves guard raised"), Combat->IsGuarding());
	TestFalse(TEXT("Successful perfect parry consumes its window"), Combat->IsPerfectParryWindowOpen());
	TestEqual(TEXT("Following hits are lesser parries"), Combat->ResolveIncomingAttack(IncomingDirection, nullptr), EStaffDefenseResult::Guarded);
	Combat->StartGuard();
	TestFalse(TEXT("Holding cannot reopen the perfect window"), Combat->IsPerfectParryWindowOpen());
	TestEqual(TEXT("Held guard prevents point damage"), Character->TakeDamage(10.f, FrontHit, nullptr, nullptr), 0.f);
	TestEqual(TEXT("Rear attacks bypass the guard"), Character->TakeDamage(10.f, BackHit, nullptr, nullptr), 10.f);
	TestEqual(TEXT("Other damage types bypass the guard"), Character->TakeDamage(10.f, FDamageEvent(), nullptr, nullptr), 10.f);
	Combat->StopGuard();
	TestFalse(TEXT("Release lowers guard"), Combat->IsGuarding());
	TestEqual(TEXT("Hits after release pass through"), Character->TakeDamage(10.f, FrontHit, nullptr, nullptr), 10.f);
	StartGuard();
	TestTrue(TEXT("A new press reopens the window"), Combat->IsPerfectParryWindowOpen());
	World->Tick(LEVELTICK_All, Combat->PerfectParryWindow + 0.05f);
	TestFalse(TEXT("Window expires without a hit"), Combat->IsPerfectParryWindowOpen());
	TestTrue(TEXT("Holding continues after expiry"), Combat->IsGuarding());
	TestEqual(TEXT("Late hits become lesser parries"), Combat->ResolveIncomingAttack(IncomingDirection, nullptr), EStaffDefenseResult::Guarded);
	Combat->StopGuard();
	StartGuard();
	TestEqual(TEXT("Timely parry prevents incoming point damage"), Character->TakeDamage(10.f, FrontHit, nullptr, nullptr), 0.f);
	TestFalse(TEXT("Damage handling consumes the perfect window"), Combat->IsPerfectParryWindowOpen());
	Combat->StopGuard();

	Controller->bSetControlRotationFromPawnOrientation = false;
	Controller->SetControlRotation(FRotator(35.f, 90.f, 0.f));
	StartGuard();
	TestTrue(TEXT("Free guard enables movement-facing rotation"), Character->GetCharacterMovement()->bOrientRotationToMovement);
	TestFalse(TEXT("Free guard does not follow camera rotation"), Character->GetCharacterMovement()->bUseControllerDesiredRotation);
	const float FacingBeforeCameraTurn = Character->GetActorRotation().Yaw;
	Character->GetCharacterMovement()->PhysicsRotation(0.1f);
	TestTrue(TEXT("Camera orbit alone does not turn free guard"), FMath::IsNearlyZero(
		FMath::FindDeltaAngleDegrees(FacingBeforeCameraTurn, Character->GetActorRotation().Yaw)));
	Character->Move(FInputActionValue(FVector2D(0.f, 1.f)));
	Character->GetCharacterMovement()->RequestDirectMove(Character->DesiredMovementDirection * WalkSpeed, false);
	const float InitialFacingError = FMath::Abs(FMath::FindDeltaAngleDegrees(Character->GetActorRotation().Yaw, 90.f));
	Character->GetCharacterMovement()->PhysicsRotation(0.1f);
	const float GuardFacingError = FMath::Abs(FMath::FindDeltaAngleDegrees(Character->GetActorRotation().Yaw, 90.f));
	TestTrue(TEXT("WASD turns free guard toward movement"), GuardFacingError < InitialFacingError);
	TestTrue(TEXT("Looking up does not tilt the guarding character"), FMath::IsNearlyZero(Character->GetActorRotation().Pitch));
	TestTrue(TEXT("Guard keeps the character upright"), FMath::IsNearlyZero(Character->GetActorRotation().Roll));
	Character->ConsumeMovementInputVector();
	Character->StopMoving();
	Character->GetCharacterMovement()->StopActiveMovement();
	Character->bIsLockedOn = true;
	Character->RefreshMovementFacing();
	TestFalse(TEXT("Lock-on keeps movement from turning the actor away from the target"), Character->GetCharacterMovement()->bOrientRotationToMovement);
	Character->bIsLockedOn = false;
	Character->RefreshMovementFacing();
	TestTrue(TEXT("Unlocking restores movement-facing guard"), Character->GetCharacterMovement()->bOrientRotationToMovement);
	Combat->StopGuard();
	TestFalse(TEXT("Lowering guard keeps camera-facing rotation disabled"), Character->GetCharacterMovement()->bUseControllerDesiredRotation);
	const float FacingAfterGuard = Character->GetActorRotation().Yaw;
	Controller->SetControlRotation(FRotator(0.f, -90.f, 0.f));
	Character->GetCharacterMovement()->PhysicsRotation(0.1f);
	TestTrue(TEXT("The camera can orbit the idle character outside guard"),
		FMath::IsNearlyZero(FMath::FindDeltaAngleDegrees(FacingAfterGuard, Character->GetActorRotation().Yaw)));

	Character->bIsLockedOn = true;
	Character->LockOnTarget = World->SpawnActor<AActor>();
	Character->SetActorRotation(FRotator::ZeroRotator);
	Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Character->GetCharacterMovement()->Velocity = FVector(0.f, 100.f, 0.f);
	Character->UpdateLockOnLocomotion(1.f);
	TestTrue(TEXT("Lock-on enables the lower/upper body split"), Character->bUseLockOnLocomotion);
	TestTrue(TEXT("Right strafe turns the lower body right"), FMath::IsNearlyEqual(Character->LockOnLowerBodyRotation.Yaw, 90.f));
	TestEqual(TEXT("Sideways locomotion plays forward"), Character->LockOnLocomotionPlayRate, 1.f);
	TestTrue(TEXT("Lower-body turning leaves combat facing unchanged"), FMath::IsNearlyZero(Character->GetActorRotation().Yaw));
	Character->GetCharacterMovement()->Velocity = FVector(0.f, -100.f, 0.f);
	Character->UpdateLockOnLocomotion(1.f);
	TestTrue(TEXT("Left strafe turns the lower body left"), FMath::IsNearlyEqual(Character->LockOnLowerBodyRotation.Yaw, -90.f));
	Character->GetCharacterMovement()->Velocity = FVector(-100.f, 0.f, 0.f);
	Character->UpdateLockOnLocomotion(1.f);
	TestTrue(TEXT("Backpedaling avoids a 180 degree torso twist"), FMath::IsNearlyZero(Character->LockOnLowerBodyRotation.Yaw));
	TestEqual(TEXT("Backpedaling reverses the placeholder gait"), Character->LockOnLocomotionPlayRate, -1.f);
	Character->GetCharacterMovement()->Velocity = FVector(-100.f, 100.f, 0.f);
	Character->UpdateLockOnLocomotion(1.f);
	TestTrue(TEXT("Backward diagonals use a small lower-body turn"), FMath::IsNearlyEqual(Character->LockOnLowerBodyRotation.Yaw, -45.f));
	Character->GetCharacterMovement()->Velocity = FVector::ZeroVector;
	Character->UpdateLockOnLocomotion(1.f);
	TestTrue(TEXT("Idle lock-on returns the feet toward the target"), FMath::IsNearlyZero(Character->LockOnLowerBodyRotation.Yaw));
	TestEqual(TEXT("Idle resets the playback direction"), Character->LockOnLocomotionPlayRate, 1.f);
	Combat->ComboHit = 1;
	Character->UpdateLockOnLocomotion(1.f);
	TestFalse(TEXT("Attacks retain the full-body pose"), Character->bUseLockOnLocomotion);
	Combat->ComboHit = 0;
	Character->bIsLockedOn = false;
	Character->LockOnTarget.Reset();
	Character->RefreshMovementFacing();
	Character->UpdateLockOnLocomotion(1.f);
	TestFalse(TEXT("Unlocking disables the lower-body turn"), Character->bUseLockOnLocomotion);
	return true;
}

#endif
