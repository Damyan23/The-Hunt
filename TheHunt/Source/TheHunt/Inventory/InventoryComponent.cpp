	// Fill out your copyright notice in the Description page of Project Settings.


#include "Inventory/InventoryComponent.h"
#include "Inventory/InventorySubsystem.h"
#include "InventorySlot.h"
#include "Characters/Player/PlayerCharacter.h"
#include "Items/ItemFunctionLibrary.h"
#include "Items/Weapon/MeleeWeapon.h"

// Sets default values for this component's properties
UInventoryComponent::UInventoryComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;

	OnSlotClickedWithKey.AddDynamic(this, &UInventoryComponent::OnSlotKeyBound);
}


// Called when the game starts
void UInventoryComponent::BeginPlay()
{
	Super::BeginPlay();

	UInventorySubsystem* Subsystem = GetWorld()->GetGameInstance()->GetSubsystem<UInventorySubsystem>();
	Subsystem->RegisterInventory(GetOwner(), this);
}

void UInventoryComponent::OnComponentCreated()
{
	Super::OnComponentCreated();

	for (int i = 0; i < NumberOfSlots; i++)
		Slots.Add(FInventorySlot(nullptr, false, i));
}


// Called every frame
void UInventoryComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ...
}

/*
void UInventoryComponent::AddItem(FString ItemID, int32 Amount)
{
	UItemDefinition* ItemDefinition = UItemFunctionLibrary::FindItemById(ItemID);
	if (!ItemDefinition) return;

	int AvailableSlot;
	if (ItemDefinition->bIsStackable)
	{
		int PossibleSlot = CheckForExistingItemInSlot(ItemDefinition);
		AvailableSlot = PossibleSlot >= 0 ? PossibleSlot : CheckForEmptySlots();
	}
	else
	{
		AvailableSlot = CheckForEmptySlots();
	}


	if (AvailableSlot < 0) return;

	FInventorySlot& FreeSlot = Slots[AvailableSlot];
	FreeSlot.AddItem(ItemDefinition, Amount);

	OnItemAdded.Broadcast(FreeSlot);
}
*/
void UInventoryComponent::AddItemUsingItemDefinition(UItemDefinition* ItemDefinition, float Amount)
{
	if (!ItemDefinition) return;
	// No duplication here — the def passed in is already the unique instance
	int AvailableSlot = ItemDefinition->bIsStackable
		? (CheckForExistingItemInSlot(ItemDefinition) >= 0 ? CheckForExistingItemInSlot(ItemDefinition) : CheckForEmptySlots())
		: CheckForEmptySlots();
	if (AvailableSlot < 0) return;
	Slots[AvailableSlot].AddItem(ItemDefinition, Amount);
	OnItemAdded.Broadcast(Slots[AvailableSlot]);
}

void UInventoryComponent::RemoveItem(FInventorySlot* Slot)
{
	if (Slot == nullptr) return;
	int32 Index = Slots.IndexOfByPredicate([Slot](const FInventorySlot& S) { return &S == Slot; });
	Slot->ClearSlot();
	OnSlotUpdated.Broadcast(Index, nullptr);
}

void UInventoryComponent::UseItem(const int32 Index)
{
	if (!Slots.IsValidIndex(Index)) return;
	FInventorySlot& Slot = Slots[Index];
	if (!Slot.bIsOccupied) return;
	UItemDefinition* ItemDef = Slot.ItemDefinition;
	if (!ItemDef) return;

	APlayerCharacter* Player = Cast<APlayerCharacter>(GetWorld()->GetFirstPlayerController()->GetPawn());
	if (ItemDef->ItemType == EItemType::Weapon)
	{
		TSubclassOf<AMeleeWeapon> WeaponClass = ItemDef->GetWeaponClass();
		if (WeaponClass)
		{
			Player->EquipWeapon(WeaponClass, Index, ItemDef);
		}
	}
	RemoveItem(&Slot);
}

/*
 * Puts a rune on the weapon in inventory slot SlotIndex.
 * The rune is always saved on the weapon's item definition; if that weapon is the one
 * currently in the player's hand, it's also added to the live weapon actor.
 */
void UInventoryComponent::EquipRuneToWeapon(URuneBase* Rune, int32 SlotIndex)
{
	if (!Rune)
	{
		UE_LOG(LogTemp, Warning, TEXT("EquipRuneToWeapon FAILED: Rune is null"));
		return;
	}

	UItemDefinition* WeaponDefinition = GetWeaponDefinitionInSlot(SlotIndex);
	if (!WeaponDefinition) return;

	if (!AddRuneToWeaponDefinition(WeaponDefinition, Rune)) return;

	AddRuneToEquippedWeapon(WeaponDefinition, Rune);
}

UItemDefinition* UInventoryComponent::GetWeaponDefinitionInSlot(int32 SlotIndex)
{
	if (!Slots.IsValidIndex(SlotIndex))
	{
		UE_LOG(LogTemp, Warning, TEXT("EquipRuneToWeapon FAILED: SlotIndex %d is out of range (Slots.Num: %d)"), SlotIndex, Slots.Num());
		return nullptr;
	}

	FInventorySlot& Slot = Slots[SlotIndex];
	if (!Slot.bIsOccupied || !Slot.ItemDefinition)
	{
		UE_LOG(LogTemp, Warning, TEXT("EquipRuneToWeapon FAILED: Slot %d not occupied or no item definition"), SlotIndex);
		return nullptr;
	}

	if (Slot.ItemDefinition->ItemType != EItemType::Weapon)
	{
		UE_LOG(LogTemp, Warning, TEXT("EquipRuneToWeapon FAILED: %s is not a weapon"), *Slot.ItemDefinition->GetName());
		return nullptr;
	}

	return Slot.ItemDefinition;
}

bool UInventoryComponent::AddRuneToWeaponDefinition(UItemDefinition* WeaponDefinition, URuneBase* Rune)
{
	// Rune slots are a fixed-size array; an empty slot is a null entry
	auto& DefinitionRunes = WeaponDefinition->WeaponData.Runes;
	for (int32 i = 0; i < DefinitionRunes.Num(); i++)
	{
		if (!DefinitionRunes[i])
		{
			DefinitionRunes[i] = Rune;
			UE_LOG(LogTemp, Log, TEXT("Rune %s placed in rune slot %d of %s"), *Rune->GetName(), i, *WeaponDefinition->GetName());
			return true;
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("EquipRuneToWeapon FAILED: No empty rune slots on %s"), *WeaponDefinition->GetName());
	return false;
}

void UInventoryComponent::AddRuneToEquippedWeapon(UItemDefinition* WeaponDefinition, URuneBase* Rune)
{
	// Only matters if this exact weapon (same definition pointer) is in the owner's hand right now.
	// Otherwise the rune is picked up from the definition next time the weapon spawns (AMeleeWeapon::BeginPlay).
	ABaseCharacter* Owner = Cast<ABaseCharacter>(GetOwner());
	if (!Owner || !Owner->Weapon) return;
	if (Owner->Weapon->ItemDefinition != WeaponDefinition) return;

	if (!Owner->Weapon->EquipRune(Rune))
	{
		UE_LOG(LogTemp, Warning, TEXT("EquipRuneToWeapon: live weapon has no empty rune slots"));
	}
}

void UInventoryComponent::DropItem(UPARAM(ref) FInventorySlot& Slot)
{
	UItemDefinition* ItemDefinition = Slot.ItemDefinition;

	UWorld* World = GetWorld();
	if (!World) return;

	if (!ItemDefinition) return;

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(GetOwner());

	// Trace start above the actor and trace straight down to hit the ground
	const FVector TraceStart = GetOwner()->GetActorLocation() + FVector(0.f, 0.f, 50.f);
	constexpr float TraceDistance = 2000.f;
	const FVector TraceEnd = TraceStart - FVector(0.f, 0.f, TraceDistance);

	FCollisionQueryParams GroundTraceParams;
	GroundTraceParams.AddIgnoredActor(GetOwner());

	FHitResult GroundHit;
	const bool bGroundHit = World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_Visibility, GroundTraceParams);

	if (bGroundHit)
	{
		// Spawn a bit in front of the player (scale the forward vector)
		constexpr float SpawnForwardOffset = 100.f; // how far in front of the player to spawn
		constexpr float SpawnUpOffset = 0.f;        // slight lift to avoid embedding in ground

		const FVector Forward = GetOwner()->GetActorForwardVector(); // unit vector
		const FVector SpawnLocation = GroundHit.Location + Forward * SpawnForwardOffset;
		const FRotator SpawnRotation = FRotator::ZeroRotator;

		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

		AInteractable* Item = World->SpawnActor<AInteractable>(
			ItemDefinition->ItemClass,
			SpawnLocation,
			SpawnRotation,
			SpawnParameters
		);

		if (Item)
		{
			Item->ItemID = ItemDefinition->ItemID;
			Item->ItemDefinition = ItemDefinition;
		}
	}

	Slot.ClearSlot();
	OnItemRemoved.Broadcast(Slot);
}

void UInventoryComponent::OnSlotKeyBound(int32 SlotIndex, int32 HotbarSlot)
{
	if (SlotIndex < 0 || SlotIndex > Slots.Num()) return;
	APlayerCharacter* Player = Cast<APlayerCharacter>(GetOwner());

	if (!Player) return;

	FInventorySlot& SelectedSlot = Slots[SlotIndex];;

	Player->BindItemToSlot(SelectedSlot.ItemDefinition, HotbarSlot);
}

UItemDefinition* UInventoryComponent::GetHoveredSlotItemDefinition(int32 SlotIndex)
{
	if (SlotIndex < 0 || SlotIndex > Slots.Num()) return nullptr;

	return Slots[SlotIndex].ItemDefinition;
}

void UInventoryComponent::UpdateSlotOnDragAndDrop(int32 SourceIndex, int32 TargetIndex)
{
	if (!Slots.IsValidIndex(SourceIndex) || !Slots.IsValidIndex(TargetIndex)) return;
	if (SourceIndex == TargetIndex) return;

	FInventorySlot& Source = Slots[SourceIndex];
	FInventorySlot& Target = Slots[TargetIndex];

	if (!Source.ItemDefinition) return;

	// Rune dropped on a weapon: equip it to that weapon and consume the rune item
	if (Source.ItemDefinition->ItemType == EItemType::Rune
		&& Target.ItemDefinition
		&& Target.ItemDefinition->ItemType == EItemType::Weapon)
	{
		URuneBase* Rune = Source.ItemDefinition->GetRune();
		if (Rune)
			EquipRuneToWeapon(Rune, TargetIndex);     

		Source.ClearSlot();
		OnItemRemoved.Broadcast(Source);
		return;
	}

	if (!Target.bIsOccupied)
	{
		MoveSlot(Source, Target);
	}
	else if (Target.ItemDefinition == Source.ItemDefinition)
	{
		Target.Quantity += Source.Quantity;
		Source.ClearSlot();
		OnItemRemoved.Broadcast(Source);
	}
	else
	{
		SwapSlots(Source, Target);
		OnSlotMoved.Broadcast(Source);
	}

	OnSlotMoved.Broadcast(Target);
}

int32 UInventoryComponent::GetHotbarIndexFromKey(FKey Key)
{
	if (Key == EKeys::One)   return 1;
	if (Key == EKeys::Two)   return 2;
	if (Key == EKeys::Three) return 3;
	if (Key == EKeys::Four)  return 4;
	return -1;
}

void UInventoryComponent::RemoveFromItemQuantity(int SlotIndex, float Amount)
{
	if (!Slots.IsValidIndex(SlotIndex)) return;

	FInventorySlot& Slot = Slots[SlotIndex];
	if (!Slot.bIsOccupied) return;

	Slot.RemoveQuantity(Amount);
	OnItemAdded.Broadcast(Slot);
}

void UInventoryComponent::LoadInventory(const TArray<FInventorySlot>& LoadedSlots)
{
	UE_LOG(LogTemp, Warning, TEXT("Inventory loaded"));
	Slots = LoadedSlots;
	OnInventoryLoaded.Broadcast();
}

void UInventoryComponent::MoveSlot(FInventorySlot& From, FInventorySlot& To)
{
	To.ItemDefinition = From.ItemDefinition;
	To.Quantity = From.Quantity;
	To.bIsOccupied = true;
	From.ClearSlot();
	OnItemRemoved.Broadcast(From);
}

void UInventoryComponent::SwapSlots(FInventorySlot& A, FInventorySlot& B)
{
	FInventorySlot Temp = B;
	B.ItemDefinition = A.ItemDefinition;
	B.Quantity = A.Quantity;
	B.bIsOccupied = true;
	A.ItemDefinition = Temp.ItemDefinition;
	A.Quantity = Temp.Quantity;
	A.bIsOccupied = Temp.bIsOccupied;
}

int UInventoryComponent::CheckForEmptySlots()
{
	for (auto& Slot : Slots)
	{
		if (!Slot.bIsOccupied)
			return Slot.SlotIndex;
	}
	return -1;
}

int UInventoryComponent::CheckForExistingItemInSlot(UItemDefinition* ItemDefinition)
{
	if (!ItemDefinition) return -1;

	for (FInventorySlot& Slot : Slots)
	{
		if (!Slot.ItemDefinition) continue;
		if (Slot.ItemDefinition->ItemID.Equals(ItemDefinition->ItemID))
			return Slot.SlotIndex;
	}
	return -1;
}

