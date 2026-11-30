// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"
#include "Abilities/GameplayAbility.h"
#include "OnHitBase.generated.h"

/**
 * 
 */
UCLASS()
class THEHUNT_API UOnHitBase : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UOnHitBase();

	virtual bool ShouldAbilityRespondToEvent(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayEventData* Payload) const override;
};

