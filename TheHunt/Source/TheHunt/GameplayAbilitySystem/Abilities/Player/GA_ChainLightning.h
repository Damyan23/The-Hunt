// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "NiagaraSystem.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayAbilitySystem/Abilities/GA_OnHitBase.h"
#include "GA_ChainLightning.generated.h"

/**
 * 
 */
UCLASS()
class THEHUNT_API UGA_ChainLightning : public UGA_OnHitBase
{
	GENERATED_BODY()
	
public:
	UGA_ChainLightning();

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual bool ShouldAbilityRespondToEvent(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayEventData* Payload) const override;

	UPROPERTY(EditDefaultsOnly, Category = "Chain") TSubclassOf<UGameplayEffect> LightningDamage;
	UPROPERTY(EditDefaultsOnly, Category = "Chain") FGameplayTag DamageTag;
	UPROPERTY(EditDefaultsOnly, Category = "Chain") FGameplayTag DeadTag;
	UPROPERTY(EditDefaultsOnly, Category = "Chain") UNiagaraSystem* LightningVFX;
	UPROPERTY(EditDefaultsOnly, Category = "Chain") float BaseDamage = 20.f;
	UPROPERTY(EditDefaultsOnly, Category = "Chain") float DamageFalloff = 0.8f;
	UPROPERTY(EditDefaultsOnly, Category = "Chain") int MaxBounces = 4;
	UPROPERTY(EditDefaultsOnly, Category = "Chain") float BounceDelay = 0.1f;
	UPROPERTY(EditDefaultsOnly, Category = "Chain") float BounceRadius = 800.f;

private:
	UFUNCTION() void DoBounce();
	bool ApplyLightningDamage(AActor* Target, bool bCanProc) const;
	AActor* FindNextTarget();
	void Finish();

	UPROPERTY()
	TWeakObjectPtr<AActor> From;
	TArray<TWeakObjectPtr<AActor>> AlreadyHit;

	int LeftBounces = 0;
	float CurrentDamage = 0;
};
