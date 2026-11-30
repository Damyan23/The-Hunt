// Fill out your copyright notice in the Description page of Project Settings.


#include "Runes/RuneBase.h"

void URuneBase::OnEquipped(ABaseCharacter* Owner)
{
    if (UAbilitySystemComponent* ASC = Owner ? Owner->GetAbilitySystemComponent() : nullptr)
            if (Ability) ASC->GiveAbility(FGameplayAbilitySpec(Ability, 1));
}

void URuneBase::OnUnequipped(ABaseCharacter* Owner)
{
    if (UAbilitySystemComponent* ASC = Owner ? Owner->GetAbilitySystemComponent() : nullptr)
            if (FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromClass(Ability))
                ASC->ClearAbility(Spec->Handle);
}

