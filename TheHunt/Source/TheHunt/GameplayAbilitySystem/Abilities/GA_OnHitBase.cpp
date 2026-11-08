// Fill out your copyright notice in the Description page of Project Settings.

#include "GameplayAbilitySystem/Abilities/GA_OnHitBase.h"
#include "NativeGameplayTags.h"


UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Event_Hit_Player, "Event.Hit.Player")

UGA_OnHitBase::UGA_OnHitBase()
{
	FAbilityTriggerData Trigger;
	Trigger.TriggerTag = TAG_Event_Hit_Player;
	Trigger.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
	AbilityTriggers.Add(Trigger);
}

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Damage_CanProc, "Damage.CanProc")

bool UGA_OnHitBase::ShouldAbilityRespondToEvent(const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayEventData* Payload) const
{
	if (!Super::ShouldAbilityRespondToEvent(ActorInfo, Payload)) return false;
	// only proc from hits flagged as proc-able (melee, lightning bounces), not poison/bleed ticks
	return Payload && Payload->InstigatorTags.HasTagExact(TAG_Damage_CanProc);
}
