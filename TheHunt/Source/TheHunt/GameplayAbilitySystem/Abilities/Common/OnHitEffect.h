// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayAbilitySystem/Abilities/Common/OnHitBase.h"
#include "OnHitEffect.generated.h"

/**
 * 
 */
UCLASS()
class THEHUNT_API UOnHitEffect : public UOnHitBase
{
	GENERATED_BODY()
	
public:
	UOnHitEffect();

	UPROPERTY(EditAnywhere, Category = "On Hit Effect") TSubclassOf<UGameplayEffect> EffectToApply;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
};
