// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Items/RuneBase.h"
#include "RunePoison.generated.h"

/**
 * 
 */
UCLASS()
class THEHUNT_API URunePoison : public URuneBase
{
	GENERATED_BODY()
	
	UPROPERTY(EditDefaultsOnly)
	TSubclassOf<UGameplayEffect> PoisonEffect;

};
