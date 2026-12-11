// Copyright Epic Games, Inc. All Rights Reserved.


#include "CombatCheckpointVolume.h"
#include "CombatCharacter.h"
#include "CombatPlayerController.h"
#include "BelicaCharacter.h"
#include "Engine/World.h"

ACombatCheckpointVolume::ACombatCheckpointVolume()
{
	// create the box volume
	RootComponent = Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	check(Box);

	// set the box's extent
	Box->SetBoxExtent(FVector(500.0f, 500.0f, 500.0f));

	// set the default collision profile to overlap all dynamic
	Box->SetCollisionProfileName(FName("OverlapAllDynamic"));

	// bind the begin overlap 
	Box->OnComponentBeginOverlap.AddDynamic(this, &ACombatCheckpointVolume::OnOverlap);
}

void ACombatCheckpointVolume::OnOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{		
	// has the player entered this volume?
	ACombatCharacter* PlayerCharacter = Cast<ACombatCharacter>(OtherActor);

	if (PlayerCharacter)
	{
		if (ACombatPlayerController* PC = Cast<ACombatPlayerController>(PlayerCharacter->GetController()))
		{
			// update the player's respawn checkpoint
			PC->SetRespawnTransform(PlayerCharacter->GetActorTransform());
		}

	}

	// Belica (LV_2 player): remember this checkpoint for death restarts
	if (ABelicaCharacter* Belica = Cast<ABelicaCharacter>(OtherActor))
	{
		Belica->SetCheckpoint(this);
	}
}

FTransform ACombatCheckpointVolume::GetPlayerSpawnTransform() const
{
	FVector Location = GetActorLocation();

	// snap to the floor below the volume center so the capsule doesn't spawn in the air or the floor
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CheckpointFloor), false, this);
	const FVector Start = Location + FVector(0.0f, 0.0f, 50.0f);
	const FVector End = Location - FVector(0.0f, 0.0f, Box->GetScaledBoxExtent().Z + 500.0f);
	if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
	{
		Location = Hit.ImpactPoint + FVector(0.0f, 0.0f, 100.0f);
	}

	return FTransform(FRotator(0.0f, GetActorRotation().Yaw, 0.0f), Location);
}

void ACombatCheckpointVolume::HandlePlayerRestored()
{
	for (AActor* Actor : ActorsToRemoveOnRestore)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
}
