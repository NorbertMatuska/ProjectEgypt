#include "AI/EnemyAnimInstance.h"
#include "AI/EnemyCharacter.h"

void UEnemyAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetOwningActor());
	bMirrorAttack = Enemy && Enemy->IsAttackMirrored();
}
