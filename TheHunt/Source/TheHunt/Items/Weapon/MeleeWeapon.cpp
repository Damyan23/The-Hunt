// Fill out your copyright notice in the Description page of Project Settings.


#include "Items/Weapon/MeleeWeapon.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "Characters/BaseCharacter.h"
#include "GameplayAbilitySystem/Abilities/Common/BasicAttackAbility.h"
#include "GameplayAbilitySystem/Abilities/Player/ChainLightning.h"
#include "Items/ItemDefinition.h"
#include "Runes/RuneBase.h"
#include "Kismet/GameplayStatics.h"

// Sets default values
AMeleeWeapon::AMeleeWeapon()
{
    PrimaryActorTick.bCanEverTick = true;

    // Scene root so the mesh can have its own relative rotation
    USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(SceneRoot);

    ItemMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMesh"));
    ItemMesh->SetupAttachment(SceneRoot);

    // Now you can rotate the mesh freely relative to the root
    ItemMesh->SetRelativeRotation(FRotator(0.f, 0.f, 0.f));

    if (GetOwner())
    {
        ItemMesh->IgnoreActorWhenMoving(GetOwner(), true);
        TArray<UPrimitiveComponent*> OwnerComponents;
        GetOwner()->GetComponents<UPrimitiveComponent>(OwnerComponents);
        for (UPrimitiveComponent* Comp : OwnerComponents)
        {
            ItemMesh->IgnoreComponentWhenMoving(Comp, true);
            Comp->IgnoreComponentWhenMoving(ItemMesh, true);
        }
    }

    ItemMesh->OnComponentBeginOverlap.AddDynamic(this, &AMeleeWeapon::OnSwordHit);
    Runes.SetNum(3);
}

// Called when the game starts or when spawned
void AMeleeWeapon::BeginPlay()
{
    Super::BeginPlay();

    // Copy the runes saved on the item definition onto this weapon's rune slots
    if (ItemDefinition)
    {
        for (URuneBase* Rune : ItemDefinition->WeaponData.Runes)
        {
            if (Rune)
            {
                EquipRune(Rune);
            }
        }

        UE_LOG(LogTemp, Log, TEXT("Weapon %s spawned with %d rune(s) on its definition"),
            *ItemDefinition->GetName(), ItemDefinition->WeaponData.Runes.Num());
    }
}

void AMeleeWeapon::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
}

void AMeleeWeapon::PostInitializeComponents()
{
    Super::PostInitializeComponents();

    if (Runes.IsEmpty())
    {
        // Only fill if blueprint didn't set any
        Runes.Add(NewObject<URuneBase>(this));
        Runes.Add(NewObject<URuneBase>(this));
        Runes.Add(NewObject<URuneBase>(this));
    }
}

// Called every frame
void AMeleeWeapon::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

    if (TimeStopEndTime > 0.f &&
        GetWorld()->GetRealTimeSeconds() >= TimeStopEndTime)
    {
        RestoreGlobalTimeDilation();
        TimeStopEndTime = 0.f;
        SetActorTickEnabled(false);
    }
}

void AMeleeWeapon::EnableAttackHitbox()
{
    // Called by the EnableHitbox anim notify: the blade only overlaps during the swing window
    ItemMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
}

void AMeleeWeapon::DisableAttackHitbox() const
{
    // Called by the DisableHitbox anim notify, and after every hit so one swing only hits once
    ItemMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

/*
 * Entry point for every blade overlap.
 * Flow: validate attacker/target -> block or parry? -> otherwise apply damage + stagger.
 */
void AMeleeWeapon::OnSwordHit(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
    UPrimitiveComponent* OtherComp, int32 OtherBodyIndex,
    bool bFromSweep, const FHitResult& SweepResult)
{
    if (!OtherActor) return;

    ABaseCharacter* Attacker = Cast<ABaseCharacter>(GetOwner());
    ABaseCharacter* Target = Cast<ABaseCharacter>(OtherActor);

    // Ignore self hits and enemy-on-enemy hits (only player <-> enemy counts)
    if (!Target || !Attacker || Target == Attacker) return;
    if (!Target->IsPlayerControlled() && !Attacker->IsPlayerControlled()) return;

    UE_LOG(LogTemp, Log, TEXT("OnSwordHit: %s hit %s"), *Attacker->GetName(), *Target->GetName());

    UAbilitySystemComponent* AttackerASC = Attacker->GetAbilitySystemComponent();
    UAbilitySystemComponent* TargetASC = Target->GetAbilitySystemComponent();
    if (!AttackerASC || !TargetASC) return;

    const FVector HitLocation = GetHitLocation(Target, bFromSweep, SweepResult);
    UCombatAbilityBase* AttackAbility = FindCombatAbility(AttackerASC);

    // Blocked or parried: no damage, HandleBlockedHit already disabled the hitbox
    if (HandleBlockedHit(Attacker, Target, AttackerASC, TargetASC, AttackAbility, HitLocation))
    {
        return;
    }

    ApplyHitDamage(Attacker, Target, AttackerASC, TargetASC, AttackAbility, HitLocation);
}

FVector AMeleeWeapon::GetHitLocation(const AActor* Target, bool bFromSweep, const FHitResult& SweepResult) const
{
    // Prefer the exact impact point; overlaps without a sweep fall back to the target's location
    if (bFromSweep && !SweepResult.ImpactPoint.IsZero())
    {
        return SweepResult.ImpactPoint;
    }
    return Target->GetActorLocation();
}

UCombatAbilityBase* AMeleeWeapon::FindCombatAbility(UAbilitySystemComponent* AttackerASC) const
{
    // The damage / stagger effects live on the attacker's combat ability (first one found)
    for (const FGameplayAbilitySpec& Spec : AttackerASC->GetActivatableAbilities())
    {
        if (UCombatAbilityBase* AttackAbility = Cast<UCombatAbilityBase>(Spec.Ability))
        {
            return AttackAbility;
        }
    }
    return nullptr;
}

void AMeleeWeapon::PlayHitCue(UAbilitySystemComponent* TargetASC, UNiagaraSystem* VFX, const FVector& Location) const
{
    if (!VFX) return;

    // The HitImpact gameplay cue reads the Niagara system from SourceObject and spawns it at Location
    FGameplayCueParameters CueParams;
    CueParams.Location = Location;
    CueParams.SourceObject = TWeakObjectPtr<UObject>(VFX);
    CueParams.RawMagnitude = 20.f;
    TargetASC->ExecuteGameplayCue(FGameplayTag::RequestGameplayTag("GameplayCue.Hit.Impact"), CueParams);
}

bool AMeleeWeapon::HandleBlockedHit(ABaseCharacter* Attacker, ABaseCharacter* Target,
    UAbilitySystemComponent* AttackerASC, UAbilitySystemComponent* TargetASC,
    UCombatAbilityBase* AttackAbility, const FVector& HitLocation)
{
    if (!TargetASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag("State.Blocking")))
    {
        return false;   // not blocking: normal hit
    }

    const FCombatSoundData WeaponSoundData = Target->Weapon->ItemDefinition->WeaponData.SoundData;

    // Perfect parry: target is in its parry window AND the attack is parryable -> stagger the attacker
    const bool bParrying = TargetASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag("State.Parrying"));
    const bool bParryable = AttackerASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag("State.Parryable"));
    if (bParrying && bParryable)
    {
        UE_LOG(LogTemp, Log, TEXT("PARRY SUCCESS: %s parried %s"), *Target->GetName(), *Attacker->GetName());

        AttackerASC->AddLooseGameplayTag(FGameplayTag::RequestGameplayTag("State.Staggered"));
        UGameplayStatics::PlaySoundAtLocation(this, WeaponSoundData.ParrySound, GetActorLocation());
        PlayHitCue(TargetASC, Target->ParryVFX, HitLocation);

        DisableAttackHitbox();
        return true;
    }

    // Normal block: no damage, but the blocker still takes guard (stagger) damage
    UGameplayStatics::PlaySoundAtLocation(this, WeaponSoundData.BlockSound, GetActorLocation());

    if (AttackAbility && AttackAbility->StaggerEffect)
    {
        FGameplayEffectContextHandle Context = AttackerASC->MakeEffectContext();
        Context.AddSourceObject(Attacker);
        FGameplayEffectSpecHandle SpecStagger = AttackerASC->MakeOutgoingSpec(AttackAbility->StaggerEffect, 1.f, Context);
        AttackerASC->ApplyGameplayEffectSpecToTarget(*SpecStagger.Data.Get(), TargetASC);
    }

    PlayHitCue(TargetASC, Target->BlockVFX, HitLocation);

    DisableAttackHitbox();
    return true;
}

void AMeleeWeapon::ApplyHitDamage(ABaseCharacter* Attacker, ABaseCharacter* Target,
    UAbilitySystemComponent* AttackerASC, UAbilitySystemComponent* TargetASC,
    UCombatAbilityBase* AttackAbility, const FVector& HitLocation)
{
    if (!AttackAbility || !AttackAbility->DamageEffect) return;

    FGameplayEffectContextHandle Context = AttackerASC->MakeEffectContext();
    Context.AddSourceObject(Attacker);

    // Damage.CanProc lets on-hit runes (OnHitBase) trigger from this hit
    FGameplayEffectSpecHandle SpecDamage = AttackerASC->MakeOutgoingSpec(AttackAbility->DamageEffect, 1.f, Context);
    SpecDamage.Data->AddDynamicAssetTag(FGameplayTag::RequestGameplayTag("Damage.CanProc"));

    FGameplayEffectSpecHandle SpecStagger = AttackerASC->MakeOutgoingSpec(AttackAbility->StaggerEffect, 1.f, Context);

    AttackerASC->ApplyGameplayEffectSpecToTarget(*SpecDamage.Data.Get(), TargetASC);
    AttackerASC->ApplyGameplayEffectSpecToTarget(*SpecStagger.Data.Get(), TargetASC);

    PlayHitCue(TargetASC, Target->HitVFX, HitLocation);

    // Legacy event: on-hit runes now trigger from Event.Hit.Player (sent by the attribute set).
    // Kept so nothing that might still listen for this tag breaks.
    FGameplayEventData Payload;
    Payload.Instigator = Attacker;
    Payload.Target = Target;
    UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(Attacker, FGameplayTag::RequestGameplayTag("Ability.ChainLightning"), Payload);

    DisableAttackHitbox();
}

void AMeleeWeapon::OnSwordBlocked(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
    UPrimitiveComponent* OtherComp, int32 OtherBodyIndex,
    bool bFromSweep, const FHitResult& SweepResult)
{

}

bool AMeleeWeapon::EquipRune(URuneBase* Rune)
{
    if (!Rune) return false;

    // Find first empty rune slot (null entry)
    for (int32 i = 0; i < Runes.Num(); i++)
    {
        if (!Runes[i])
        {
            Runes[i] = Rune;
            return true;
        }
    }

    UE_LOG(LogTemp, Warning, TEXT("No empty rune slots available"));
    return false;
}

void AMeleeWeapon::ApplyTimeStop(float Duration, float TimeDilation)
{
    if (!GetWorld()) return;

    PreviousGlobalTimeDilation = UGameplayStatics::GetGlobalTimeDilation(GetWorld());

    const float EffectiveDilation = FMath::Max(TimeDilation, 0.001f);

    UGameplayStatics::SetGlobalTimeDilation(GetWorld(), EffectiveDilation);

    TimeStopEndTime = GetWorld()->GetRealTimeSeconds() + Duration;

    SetActorTickEnabled(true);
}

void AMeleeWeapon::RestoreGlobalTimeDilation()
{
    if (!GetWorld()) return;

    UGameplayStatics::SetGlobalTimeDilation(GetWorld(), PreviousGlobalTimeDilation);

    // Clear the handle
    GetWorld()->GetTimerManager().ClearTimer(TimeStopTimerHandle);
}
