// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/BoxComponent.h"
#include "CombatCheckpointVolume.generated.h"

UCLASS(abstract)
class ACombatCheckpointVolume : public AActor
{
	GENERATED_BODY()
	
	/** Collision box volume */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Components, meta = (AllowPrivateAccess = "true"))
	UBoxComponent* Box;

public:	
	
	/** Constructor */
	ACombatCheckpointVolume();

	/** Where a Belica player respawns when restarting from this checkpoint (floor under the volume center, volume yaw) */
	FTransform GetPlayerSpawnTransform() const;

	/** Called after a Belica player was restored at this checkpoint (removes ActorsToRemoveOnRestore) */
	void HandlePlayerRestored();

protected:

	/** Actors removed when the level is restarted from this checkpoint (e.g. enemies already cleared before it) */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Checkpoint")
	TArray<TObjectPtr<AActor>> ActorsToRemoveOnRestore;

	/** Handles overlaps with the box volume */
	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
};
