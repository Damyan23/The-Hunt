// Fill out your copyright notice in the Description page of Project Settings.


#include "GameplayAbilitySystem/Abilities/Player/GA_ChainLightning.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "NiagaraFunctionLibrary.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Enemy/EnemyCharacter.h"
#include "Inventory/InventoryComponent.h"
#include "Niagara/Public/NiagaraComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Tasks/GameplayTask_WaitDelay.h"

UGA_ChainLightning::UGA_ChainLightning()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerExecution;
}

void UGA_ChainLightning::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
                                         const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
                                         const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	AActor* FirstHit = nullptr;
	if (TriggerEventData) FirstHit = const_cast<AActor*>(TriggerEventData->Target.Get());

	if (!FirstHit) { Finish(); return; }

	From = FirstHit;
	CurrentDamage = BaseDamage;
	ApplyLightningDamage(FirstHit, false);

	CurrentDamage *= DamageFalloff;
	LeftBounces = MaxBounces;
	AlreadyHit = { From };

	DoBounce();
}

bool UGA_ChainLightning::ShouldAbilityRespondToEvent(const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayEventData* Payload) const
{

	return Super::ShouldAbilityRespondToEvent(ActorInfo, Payload);
}

void UGA_ChainLightning::DoBounce()
{
	if (LeftBounces <= 0 || !From.IsValid()) { Finish(); return; }

	AActor* Next = FindNextTarget();

	if (!Next) { Finish(); return; }

	FVector Start = From->GetActorLocation() + FVector(0, 0, 50);
	FVector End = Next->GetActorLocation() + FVector(0, 0, 50);

	if (UNiagaraComponent* Beam = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), LightningVFX, Start, FRotator::ZeroRotator, FVector(1)))
	{
		Beam->SetNiagaraVariableVec3(TEXT("StartLocation"), Start);
		Beam->SetNiagaraVariableVec3(TEXT("EndLocation"), End);
	}

	if (!ApplyLightningDamage(Next, true)) { Finish(); return; }

	LeftBounces--;
	CurrentDamage *= DamageFalloff;
	AlreadyHit.Add(Next);
	From = Next;

	UAbilityTask_WaitDelay* Wait = UAbilityTask_WaitDelay::WaitDelay(this, BounceDelay);
	Wait->OnFinish.AddDynamic(this, &UGA_ChainLightning::DoBounce);
	Wait->ReadyForActivation();
}

bool UGA_ChainLightning::ApplyLightningDamage(AActor* Target, bool bCanProc) const
{
	UAbilitySystemComponent* SourceASC = GetAbilitySystemComponentFromActorInfo();
	UAbilitySystemComponent* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	if (!SourceASC || !TargetASC) return false;

	FGameplayEffectSpecHandle Spec = MakeOutgoingGameplayEffectSpec(LightningDamage);
	if (!Spec.IsValid()) return false;

	Spec.Data->SetSetByCallerMagnitude(DamageTag, -CurrentDamage);

	if (bCanProc)
		Spec.Data->AddDynamicAssetTag(FGameplayTag::RequestGameplayTag("Damage.CanProc"));
	Spec.Data->AddDynamicAssetTag(FGameplayTag::RequestGameplayTag("Damage.Source.ChainLightning"));

	SourceASC->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC);

	return true;
}

AActor* UGA_ChainLightning::FindNextTarget()
{
	FVector Start = From->GetActorLocation();

	
	TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes;
	ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECollisionChannel::ECC_Pawn));

	TArray<AActor*> Ignore = { GetAvatarActorFromActorInfo() };
	for (const TWeakObjectPtr<AActor>& Weak : AlreadyHit)
		if (AActor* Actor = Weak.Get()) Ignore.Add(Actor);
	TArray<AActor*> OutActors;

	UClass* SeekClass = AEnemyCharacter::StaticClass();
	bool bHit = UKismetSystemLibrary::SphereOverlapActors(this, Start, BounceRadius, ObjectTypes, SeekClass, Ignore, OutActors);

	AActor* Closest = nullptr;
	if (bHit)
	{
		float Distance = TNumericLimits<float>::Max();

		for (AActor* A : OutActors)
		{
			if (A)
			{
				if (UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(A))
					if (DeadTag.IsValid() && ASC->HasMatchingGameplayTag(DeadTag)) continue;

				float DistanceToActor = FVector::Dist(From->GetActorLocation(), A->GetActorLocation());
				if (DistanceToActor < Distance)
				{
					Closest = A;
					Distance = DistanceToActor;
				}
			}
			else
			{
				continue;
			}
		}
	}

	return Closest;
}

void UGA_ChainLightning::Finish()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}
