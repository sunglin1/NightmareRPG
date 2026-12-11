#include "BossTelegraphZone.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Particles/ParticleSystem.h"
#include "Sound/SoundBase.h"
#include "Camera/CameraShakeBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// /Engine/BasicShapes/Plane 은 100x100 (반경 50)
	constexpr float PlaneHalfSize = 50.f;
	// 바닥과 겹쳐 깜빡이지 않도록 살짝 띄움
	constexpr float FloorOffset = 3.f;
}

ABossTelegraphZone::ABossTelegraphZone()
{
	PrimaryActorTick.bCanEverTick = true;
	InitialLifeSpan = 15.f; // 안전장치

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMesh(TEXT("/Engine/BasicShapes/Plane.Plane"));

	auto MakeMesh = [this](const TCHAR* Name, float Z) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(Root);
		Mesh->SetRelativeLocation(FVector(0.f, 0.f, Z));
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCastShadow(false);
		Mesh->bReceivesDecals = false;
		Mesh->SetCanEverAffectNavigation(false);
		return Mesh;
	};
	FillMesh = MakeMesh(TEXT("FillMesh"), FloorOffset);
	RingMesh = MakeMesh(TEXT("RingMesh"), FloorOffset + 0.5f);
	if (PlaneMesh.Succeeded())
	{
		FillMesh->SetStaticMesh(PlaneMesh.Object);
		RingMesh->SetStaticMesh(PlaneMesh.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(
		TEXT("/Game/Enemy/BossEnemy_Sevarog/Telegraph/M_BossTelegraph.M_BossTelegraph"));
	if (Mat.Succeeded())
	{
		TelegraphMaterial = Mat.Object;
	}

	static ConstructorHelpers::FObjectFinder<UParticleSystem> Blast(
		TEXT("/Game/Enemy/ParagonSevarog/FX/Particles/Abilities/Subjugate/FX/P_Sevarog_Subjugate_Blast.P_Sevarog_Subjugate_Blast"));
	if (Blast.Succeeded())
	{
		ImpactParticle = Blast.Object;
	}

	static ConstructorHelpers::FObjectFinder<USoundBase> Boom(
		TEXT("/Game/_Reference/StarterContent/Audio/Explosion_Cue.Explosion_Cue"));
	if (Boom.Succeeded())
	{
		ImpactSound = Boom.Object;
	}

	static ConstructorHelpers::FClassFinder<UCameraShakeBase> Shake(
		TEXT("/Game/_Reference/Variant_Combat/Blueprints/BP_CameraShake_Hit_Player"));
	if (Shake.Succeeded())
	{
		ImpactCameraShake = Shake.Class;
	}
}

void ABossTelegraphZone::BeginPlay()
{
	Super::BeginPlay();

	if (bSnapToFloor)
	{
		const FVector Loc = GetActorLocation();
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BossTelegraphFloor), false, this);
		Params.AddIgnoredActor(GetOwner());
		if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			Params.AddIgnoredActor(Player);
		}
		if (GetWorld()->LineTraceSingleByChannel(Hit, Loc + FVector(0.f, 0.f, 150.f),
			Loc - FVector(0.f, 0.f, 1000.f), ECC_Visibility, Params))
		{
			SetActorLocation(Hit.ImpactPoint);
		}
	}

	const float Scale = Radius / PlaneHalfSize;
	RingMesh->SetRelativeScale3D(FVector(Scale, Scale, 1.f));
	FillMesh->SetRelativeScale3D(FVector(Scale * 0.1f, Scale * 0.1f, 1.f));

	SetupMesh(RingMesh, RingMID, 1.f - RingThickness, 2.f);
	SetupMesh(FillMesh, FillMID, 0.f, 1.f);

	if (RingMID)
	{
		RingMID->SetScalarParameterValue(TEXT("Opacity"), 0.85f);
		RingMID->SetScalarParameterValue(TEXT("Glow"), 6.f);
	}
	if (FillMID)
	{
		FillMID->SetScalarParameterValue(TEXT("Opacity"), 0.2f);
		FillMID->SetScalarParameterValue(TEXT("Glow"), 1.5f);
	}
}

void ABossTelegraphZone::SetupMesh(UStaticMeshComponent* Mesh, TObjectPtr<UMaterialInstanceDynamic>& OutMID,
	float InnerRadius, float SortPriority)
{
	if (!Mesh || !TelegraphMaterial)
	{
		return;
	}
	OutMID = UMaterialInstanceDynamic::Create(TelegraphMaterial, this);
	OutMID->SetVectorParameterValue(TEXT("Color"), TelegraphColor);
	OutMID->SetScalarParameterValue(TEXT("InnerRadius"), InnerRadius);
	Mesh->SetMaterial(0, OutMID);
	Mesh->SetTranslucentSortPriority(static_cast<int32>(SortPriority));
}

void ABossTelegraphZone::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (bDetonated)
	{
		return;
	}

	Elapsed += DeltaTime;
	const float Alpha = FMath::Clamp(Elapsed / FMath::Max(TelegraphDuration, 0.1f), 0.f, 1.f);

	// 안쪽 원: 중심에서 외곽 링까지 커지며 점점 진하고 밝아짐 → 꽉 차는 순간 폭발
	const float FillScale = (Radius / PlaneHalfSize) * FMath::Lerp(0.1f, 1.f, Alpha);
	FillMesh->SetRelativeScale3D(FVector(FillScale, FillScale, 1.f));
	if (FillMID)
	{
		FillMID->SetScalarParameterValue(TEXT("Opacity"), FMath::Lerp(0.2f, 0.65f, Alpha));
		FillMID->SetScalarParameterValue(TEXT("Glow"), FMath::Lerp(1.5f, 10.f, Alpha * Alpha));
	}

	// 외곽 링: 끝이 가까울수록 빠르게 깜빡임
	if (RingMID)
	{
		const float PulseSpeed = FMath::Lerp(6.f, 30.f, Alpha);
		const float Pulse = 0.5f + 0.5f * FMath::Sin(Elapsed * PulseSpeed);
		RingMID->SetScalarParameterValue(TEXT("Glow"), FMath::Lerp(5.f, 14.f, Alpha) * FMath::Lerp(0.7f, 1.f, Pulse));
	}

	if (Alpha >= 1.f)
	{
		Detonate();
	}
}

void ABossTelegraphZone::Detonate()
{
	if (bDetonated)
	{
		return;
	}
	bDetonated = true;

	const FVector Center = GetActorLocation();
	bool bHitPlayer = false;

	if (ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		const FVector PlayerLoc = Player->GetActorLocation();
		const float CapsuleRadius = Player->GetCapsuleComponent() ? Player->GetCapsuleComponent()->GetScaledCapsuleRadius() : 0.f;
		// 캡슐 일부라도 원 안에 걸치면 적중 (가장자리에 걸치는 판정은 반만 인정)
		const float HitRadius = Radius + CapsuleRadius * 0.5f;
		const bool bInside = FVector::DistSquared2D(PlayerLoc, Center) <= FMath::Square(HitRadius)
			&& FMath::Abs(PlayerLoc.Z - Center.Z) <= HitHeight;

		if (bInside && Damage > 0.f)
		{
			AController* InstigatorController = GetInstigatorController();
			AActor* Causer = GetOwner() ? GetOwner() : this;
			UGameplayStatics::ApplyDamage(Player, Damage, InstigatorController, Causer, UDamageType::StaticClass());
			bHitPlayer = true;
		}
	}

	if (ImpactParticle)
	{
		const float FXScale = Radius / FMath::Max(ImpactParticleBaseRadius, 1.f);
		UGameplayStatics::SpawnEmitterAtLocation(this, ImpactParticle, Center, FRotator::ZeroRotator, FVector(FXScale));
	}
	if (ImpactSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ImpactSound, Center, FMath::Clamp(Radius / 300.f, 0.6f, 1.2f));
	}
	if (ImpactCameraShake && ImpactShakeScale > 0.f)
	{
		// 은은한 흔들림: 원 안에서 최대(ImpactShakeScale), 반경 4배 거리에서 0
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			const APawn* ViewPawn = PC->GetPawn();
			const float Dist = ViewPawn ? FVector::Dist2D(ViewPawn->GetActorLocation(), Center) : 0.f;
			const float Falloff = 1.f - FMath::Clamp((Dist - Radius) / FMath::Max(Radius * 3.f, 1.f), 0.f, 1.f);
			if (Falloff > 0.f)
			{
				PC->ClientStartCameraShake(ImpactCameraShake, ImpactShakeScale * Falloff);
			}
		}
	}

	OnDetonated(bHitPlayer);
	Destroy();
}
