// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayAbilitySystem/Abilities/GA_OnHitBase.h"
#include "GA_OnHitEffect.generated.h"

/**
 * 
 */
UCLASS()
class THEHUNT_API UGA_OnHitEffect : public UGA_OnHitBase
{
	GENERATED_BODY()
	
public:
	UGA_OnHitEffect();

	UPROPERTY(EditAnywhere, Category = "On Hit Effect") TSubclassOf<UGameplayEffect> EffectToApply;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
};
