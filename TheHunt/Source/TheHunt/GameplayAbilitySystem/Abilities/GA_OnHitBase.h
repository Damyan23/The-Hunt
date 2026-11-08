// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GA_OnHitBase.generated.h"

/**
 * 
 */
UCLASS()
class THEHUNT_API UGA_OnHitBase : public UGameplayAbility
{
	GENERATED_BODY()
	
public:
	UGA_OnHitBase();

	virtual bool ShouldAbilityRespondToEvent(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayEventData* Payload) const override;
};

