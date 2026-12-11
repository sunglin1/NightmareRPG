
#include "BossEnemy.h"
#include "Animation/AnimMontage.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/DamageType.h"
#include "BossTelegraphZone.h"
#include "BelicaCharacter.h"
#include "Animation/AnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "UObject/ConstructorHelpers.h"
#include "AIController.h"
#include "Animation/AnimSequenceBase.h"
#include "Camera/CameraShakeBase.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"

ABossEnemy::ABossEnemy()
{
    MaxHP = 1000.f;
    AttackDamage = 30.f;
    AttackRange = 200.f;
    AttackCooldown = 2.5f;

    TelegraphZoneClass = ABossTelegraphZone::StaticClass();

    PrimaryActorTick.bCanEverTick = true;

    // 슈퍼아머: 총알은 데미지/피격 사운드/이펙트만, 경직·피격 모션·넉백 없음
    bHitReactsEnabled = false;

    // 돌진 경로 경고 (타원형 빨간 장판, 보스 앞쪽 바닥)
    static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMesh(TEXT("/Engine/BasicShapes/Plane.Plane"));
    UStaticMesh* PlaneMeshAsset = PlaneMesh.Succeeded() ? PlaneMesh.Object : nullptr;
    auto MakeLane = [this, PlaneMeshAsset](const TCHAR* Name) -> UStaticMeshComponent*
    {
        UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Mesh->SetupAttachment(GetRootComponent());
        Mesh->SetUsingAbsoluteScale(true);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCastShadow(false);
        Mesh->bReceivesDecals = false;
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetHiddenInGame(true);
        if (PlaneMeshAsset)
        {
            Mesh->SetStaticMesh(PlaneMeshAsset);
        }
        return Mesh;
    };
    RushLaneFill = MakeLane(TEXT("RushLaneFill"));
    RushLaneRing = MakeLane(TEXT("RushLaneRing"));

    ChargeLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("ChargeLight"));
    ChargeLight->SetupAttachment(GetRootComponent());
    ChargeLight->SetRelativeLocation(FVector(0.f, 0.f, 80.f));
    ChargeLight->SetLightColor(FLinearColor(1.f, 0.05f, 0.02f));
    ChargeLight->SetIntensityUnits(ELightUnits::Candelas);
    ChargeLight->SetIntensity(0.f);
    ChargeLight->SetAttenuationRadius(900.f);
    ChargeLight->SetCastShadows(false);
    ChargeLight->SetVisibility(false);

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> TeleMat(
        TEXT("/Game/Enemy/BossEnemy_Sevarog/Telegraph/M_BossTelegraph.M_BossTelegraph"));
    if (TeleMat.Succeeded())
    {
        TelegraphMaterial = TeleMat.Object;
    }

    static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> CastAnim(
        TEXT("/Game/Enemy/ParagonSevarog/Characters/Heroes/Sevarog/Animations/Cast.Cast"));
    if (CastAnim.Succeeded())
    {
        RushWindupAnim = CastAnim.Object;
    }
    static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> StunStart(
        TEXT("/Game/Enemy/ParagonSevarog/Characters/Heroes/Sevarog/Animations/Stun_Start.Stun_Start"));
    if (StunStart.Succeeded())
    {
        StunStartAnim = StunStart.Object;
    }
    static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> StunLoop(
        TEXT("/Game/Enemy/ParagonSevarog/Characters/Heroes/Sevarog/Animations/Stun_Loop.Stun_Loop"));
    if (StunLoop.Succeeded())
    {
        StunLoopAnim = StunLoop.Object;
    }
    static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> StunEnd(
        TEXT("/Game/Enemy/ParagonSevarog/Characters/Heroes/Sevarog/Animations/Stun_End.Stun_End"));
    if (StunEnd.Succeeded())
    {
        StunEndAnim = StunEnd.Object;
    }
    static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> TargetLoop(
        TEXT("/Game/Enemy/ParagonSevarog/Characters/Heroes/Sevarog/Animations/Ultimate_Targeting_Loop.Ultimate_Targeting_Loop"));
    if (TargetLoop.Succeeded())
    {
        ShockwaveChargeAnim = TargetLoop.Object;
    }

    static ConstructorHelpers::FObjectFinder<USoundBase> CollapseSound(
        TEXT("/Game/_Reference/StarterContent/Audio/Collapse_Cue.Collapse_Cue"));
    if (CollapseSound.Succeeded())
    {
        CrashImpactSound = CollapseSound.Object;
    }
    static ConstructorHelpers::FObjectFinder<USoundBase> PainSound(
        TEXT("/Game/Enemy/ParagonSevarog/Characters/Heroes/Sevarog/Sounds/SoundCues/Sevarog_Effort_Pain.Sevarog_Effort_Pain"));
    if (PainSound.Succeeded())
    {
        CrashPainSound = PainSound.Object;
    }
    static ConstructorHelpers::FObjectFinder<USoundBase> LaunchSound(
        TEXT("/Game/Enemy/ParagonSevarog/Characters/Heroes/Sevarog/Sounds/SoundCues/Sevarog_Effort_Ability_RMB.Sevarog_Effort_Ability_RMB"));
    if (LaunchSound.Succeeded())
    {
        RushLaunchSound = LaunchSound.Object;
    }
    static ConstructorHelpers::FObjectFinder<USoundBase> ChargeSound(
        TEXT("/Game/_Reference/StarterContent/Audio/Fire01_Cue.Fire01_Cue"));
    if (ChargeSound.Succeeded())
    {
        ShockwaveChargeSound = ChargeSound.Object;
    }
    static ConstructorHelpers::FObjectFinder<USoundBase> UltVoice(
        TEXT("/Game/Enemy/ParagonSevarog/Characters/Heroes/Sevarog/Sounds/SoundCues/Sevarog_Effort_Ability_Ultimate.Sevarog_Effort_Ability_Ultimate"));
    if (UltVoice.Succeeded())
    {
        ShockwaveVoiceSound = UltVoice.Object;
    }
    static ConstructorHelpers::FClassFinder<UCameraShakeBase> Shake(
        TEXT("/Game/_Reference/Variant_Combat/Blueprints/BP_CameraShake_Hit_Player"));
    if (Shake.Succeeded())
    {
        CrashCameraShake = Shake.Class;
    }

    static ConstructorHelpers::FObjectFinder<UAnimMontage> CircleMontage(
        TEXT("/Game/Enemy/BossEnemy_Sevarog/Swing2_Slow_Montage.Swing2_Slow_Montage"));
    if (CircleMontage.Succeeded())
    {
        CircleCastMontage = CircleMontage.Object;
    }
    static ConstructorHelpers::FObjectFinder<UAnimMontage> SlamMontage(
        TEXT("/Game/Enemy/BossEnemy_Sevarog/Ultimate_Swing_120fps_Montage.Ultimate_Swing_120fps_Montage"));
    if (SlamMontage.Succeeded())
    {
        NovaMontage = SlamMontage.Object;
    }
}

void ABossEnemy::BeginPlay()
{
    Super::BeginPlay();

    if (AggroTriggerActor)
    {
        AggroTriggerActor->OnActorBeginOverlap.AddDynamic(this, &ABossEnemy::OnAggroTriggerBeginOverlap);
    }

    SpawnLocation = GetActorLocation();
    ShockwaveThresholdsFired.Init(false, ShockwaveHPThresholds.Num());

    if (TelegraphMaterial)
    {
        LaneRingMID = UMaterialInstanceDynamic::Create(TelegraphMaterial, this);
        LaneRingMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.02f, 0.f));
        LaneRingMID->SetScalarParameterValue(TEXT("InnerRadius"), 0.93f);
        LaneRingMID->SetScalarParameterValue(TEXT("Opacity"), 0.85f);
        LaneRingMID->SetScalarParameterValue(TEXT("Glow"), 8.f);
        RushLaneRing->SetMaterial(0, LaneRingMID);
        RushLaneRing->SetTranslucentSortPriority(2);

        LaneFillMID = UMaterialInstanceDynamic::Create(TelegraphMaterial, this);
        LaneFillMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.02f, 0.f));
        LaneFillMID->SetScalarParameterValue(TEXT("InnerRadius"), 0.f);
        LaneFillMID->SetScalarParameterValue(TEXT("Opacity"), 0.35f);
        LaneFillMID->SetScalarParameterValue(TEXT("Glow"), 3.f);
        RushLaneFill->SetMaterial(0, LaneFillMID);
        RushLaneFill->SetTranslucentSortPriority(1);
    }
    GetWorldTimerManager().SetTimer(
        TelegraphUpdateHandle, this, &ABossEnemy::UpdateTelegraphPatterns, 0.1f, true);
}

void ABossEnemy::OnAggroTriggerBeginOverlap(AActor* OverlappedActor, AActor* OtherActor)
{
    if (IsDead || bProvoked || !OtherActor || OtherActor != UGameplayStatics::GetPlayerPawn(this, 0))
    {
        return;
    }
    if (GetWorldTimerManager().IsTimerActive(AggroTimerHandle))
    {
        return;
    }

    if (AggroDelay > 0.f)
    {
        GetWorldTimerManager().SetTimer(AggroTimerHandle, this, &ABossEnemy::ForceAggro, AggroDelay, false);
    }
    else
    {
        ForceAggro();
    }
}

void ABossEnemy::ForceAggro()
{
    if (IsDead)
    {
        return;
    }

    // EnemyAIController는 bProvoked면 감지 거리 밖에서도 추적
    bProvoked = true;
    SetHasAggro(true);

    UE_LOG(LogTemp, Log, TEXT("Boss %s: forced aggro"), *GetName());
}

void ABossEnemy::Attack(AActor* Target)
{
    if (!Target || IsDead)
    {
        return;
    }

    const float CurrentTime = GetWorld()->GetTimeSeconds();

    if (SpecialAttackMontage &&
        CurrentTime - LastSpecialAttackTime >= SpecialAttackCooldown)
    {
        SpecialAttack(Target);
        LastSpecialAttackTime = CurrentTime;
    }
    else
    {
        Super::Attack(Target);
    }
}


void ABossEnemy::SpecialAttack(AActor* Target)
{
    if (!Target || IsDead)
    {
        return;
    }

    // 특수 공격 애니메이션 재생
    if (SpecialAttackMontage)
    {
        PlayAnimMontage(SpecialAttackMontage);
    }

    // 공격 범위 확인
    const float Distance = FVector::Dist(
        GetActorLocation(),
        Target->GetActorLocation()
    );

    if (Distance > AttackRange)
    {
        return;
    }

    // 특수 공격 데미지 적용
    UGameplayStatics::ApplyDamage(
        Target,
        SpecialAttackDamage,
        GetController(),
        this,
        UDamageType::StaticClass()
    );

    UE_LOG(
        LogTemp,
        Warning,
        TEXT("Boss Special Attack Damage: %.1f"),
        SpecialAttackDamage
    );
}


float ABossEnemy::TakeDamage(
    float DamageAmount,
    const FDamageEvent& DamageEvent,
    AController* EventInstigator,
    AActor* DamageCauser
)
{
    const float ActualDamage = Super::TakeDamage(
        DamageAmount,
        DamageEvent,
        EventInstigator,
        DamageCauser
    );

    if (!IsDead)
    {
        CheckShockwaveThresholds();
    }

    if (IsDead || bHasTriggeredDaydream)
    {
        return ActualDamage;
    }

    if (MaxHP > 0.f &&
        CurrentHP / MaxHP <= DaydreamHPThreshold)
    {
        StartDaydreamPhase();
    }

    return ActualDamage;
}

void ABossEnemy::StartDaydreamPhase()
{
    if (bHasTriggeredDaydream || IsDead)
    {
        return;
    }

    bHasTriggeredDaydream = true;
    bIsDaydreamPhase = true;

    LucidityStacks = 0;
    bIsPlayerAwakened = false;

    UE_LOG(
        LogTemp,
        Warning,
        TEXT("Boss Daydream Phase Started!")
    );

    OnDaydreamStarted();
    OnLucidityStackChanged(LucidityStacks);

    // 방어/회피 입력이 없어도 백일몽이 끝나도록 자동 자각 스택 타이머 시작
    // (기존에는 AddLucidityStack 안에서만 시작되어, 아무도 호출하지 않으면 영구히 지속됨)
    GetWorldTimerManager().SetTimer(
        LucidityTimerHandle,
        this,
        &ABossEnemy::GainTimedLucidityStack,
        LucidityStackInterval,
        true
    );
}

void ABossEnemy::AddLucidityStack()
{
    // 백일몽 중이 아니거나 보스가 죽었다면 무시
    if (!bIsDaydreamPhase || IsDead)
    {
        return;
    }

    // 이미 자각 상태라면 추가 증가하지 않음
    if (bIsPlayerAwakened)
    {
        return;
    }

    LucidityStacks = FMath::Clamp(
        LucidityStacks + 1,
        0,
        FMath::Max(1, MaxLucidityStacks)
    );

    UE_LOG(
        LogTemp,
        Warning,
        TEXT("Lucidity Stack: %d / %d"),
        LucidityStacks,
        MaxLucidityStacks
    );

    OnLucidityStackChanged(LucidityStacks);


    // 스택을 얻을 때마다 자동 스택 타이머를 다시 시작
    GetWorldTimerManager().SetTimer(
        LucidityTimerHandle,
        this,
        &ABossEnemy::GainTimedLucidityStack,
        LucidityStackInterval,
        true
    );

    // 최대 스택 달성
    if (LucidityStacks >= FMath::Max(1, MaxLucidityStacks))
    {
        bIsPlayerAwakened = true;

        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Lucidity Complete! Daydream Ending!")
        );

        OnPlayerAwakened();
        EndDaydreamPhase();
    }

}


void ABossEnemy::GainTimedLucidityStack()
{
    if (IsDead || !bIsDaydreamPhase || bIsPlayerAwakened)
    {
        GetWorldTimerManager().ClearTimer(LucidityTimerHandle);
        return;
    }

    AddLucidityStack();

    // 3스택이 되면 타이머 종료
    if (bIsPlayerAwakened)
    {
        GetWorldTimerManager().ClearTimer(LucidityTimerHandle);
    }
}


void ABossEnemy::EndDaydreamPhase()
{
    if (!bIsDaydreamPhase)
    {
        return;
    }

    bIsDaydreamPhase = false;

    // 30초마다 증가하는 스택 타이머 종료
    GetWorldTimerManager().ClearTimer(LucidityTimerHandle);

    UE_LOG(
        LogTemp,
        Warning,
        TEXT("Boss Daydream Phase Ended!")
    );

    OnDaydreamEnded();
}


// ===================== 빨간 장판 패턴 =====================

void ABossEnemy::UpdateTelegraphPatterns()
{
    const float Step = 0.1f; // 타이머 주기

    if (IsDead)
    {
        GetWorldTimerManager().ClearTimer(TelegraphUpdateHandle);
        GetWorldTimerManager().ClearTimer(CircleSequenceHandle);
        ClearTelegraphs();
        return;
    }

    APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    const ABelicaCharacter* Belica = Cast<ABelicaCharacter>(Player);
    if (!bEnableTelegraphPatterns || !Player || (Belica && Belica->IsPlayerDead()) || !(bProvoked || bHasAggro))
    {
        HugTime = 0.f;
        return;
    }

    const float Now = GetWorld()->GetTimeSeconds();
    const bool bPhase2 = bHasTriggeredDaydream;

    // 첫 교전: 바로 쏟아지지 않도록 약간의 유예
    if (!bTelegraphEngaged)
    {
        bTelegraphEngaged = true;
        NextCircleTime = Now + 3.f;
        NextNovaTime = Now;
        NextRushTime = Now + 6.f;
    }

    // 돌진/기절/충격파 중에는 다른 패턴을 시작하지 않음
    if (CurrentAction != EBossAction::None)
    {
        HugTime = 0.f;
        return;
    }

    // --- HP 구간 충격파 (기둥 엄폐) : 최우선 ---
    if (PendingShockwaves > 0)
    {
        --PendingShockwaves;
        StartShockwave();
        return;
    }

    // --- Phantom Rush ---
    const float RushDist = FVector::Dist2D(GetActorLocation(), Player->GetActorLocation());
    if (bEnablePhantomRush && Now >= NextRushTime && CirclesRemaining <= 0
        && RushDist >= RushMinDistance && RushDist <= RushMaxDistance)
    {
        NextRushTime = Now + FMath::FRandRange(RushCooldownMin, FMath::Max(RushCooldownMin, RushCooldownMax));
        StartPhantomRush();
        return;
    }

    // --- 패턴 B: 근접 유지 처벌 노바 ---
    const float Dist = FVector::Dist2D(GetActorLocation(), Player->GetActorLocation());
    HugTime = (Dist <= NovaTriggerDistance) ? HugTime + Step : 0.f;
    if (HugTime >= NovaHugTime && Now >= NextNovaTime)
    {
        CastNova();
        HugTime = 0.f;
        NextNovaTime = Now + NovaCooldown;
        // 노바 직후 원형 장판이 겹치지 않도록 밀어줌
        NextCircleTime = FMath::Max(NextCircleTime, Now + NovaTelegraphDuration + 0.8f);
        return;
    }

    // --- 패턴 C: 2페이즈 다중 장판 ---
    if (bPhase2)
    {
        if (!bBarrageStarted)
        {
            bBarrageStarted = true;
            NextBarrageTime = Now + BarrageFirstDelay;
        }
        else if (Now >= NextBarrageTime)
        {
            CastBarrage();
            NextBarrageTime = Now + BarrageInterval;
            NextCircleTime = FMath::Max(NextCircleTime, Now + BarrageTelegraphDuration + 0.8f);
            return;
        }
    }

    // --- 패턴 A: 플레이어 위치 원형 장판 ---
    if (Now >= NextCircleTime && CirclesRemaining <= 0)
    {
        CastTargetedCircles(bPhase2);
        NextCircleTime = Now + FMath::FRandRange(CircleIntervalMin, FMath::Max(CircleIntervalMin, CircleIntervalMax));
    }
}

void ABossEnemy::CastTargetedCircles(bool bPhase2)
{
    PlayPatternMontage(CircleCastMontage);

    CirclesRemaining = bPhase2 ? FMath::Max(1, CirclePhase2Count) : 1;
    SpawnNextSequencedCircle();
    if (CirclesRemaining > 0)
    {
        GetWorldTimerManager().SetTimer(
            CircleSequenceHandle, this, &ABossEnemy::SpawnNextSequencedCircle, CirclePhase2Spacing, true);
    }
}

void ABossEnemy::SpawnNextSequencedCircle()
{
    if (IsDead || CirclesRemaining <= 0)
    {
        CirclesRemaining = 0;
        GetWorldTimerManager().ClearTimer(CircleSequenceHandle);
        return;
    }

    SpawnCircleAtPlayer();
    if (--CirclesRemaining <= 0)
    {
        GetWorldTimerManager().ClearTimer(CircleSequenceHandle);
    }
}

void ABossEnemy::SpawnCircleAtPlayer()
{
    ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (!Player)
    {
        return;
    }

    // 현재 이동 방향으로 약간 앞을 예측 (최대 300cm)
    FVector Lead = Player->GetVelocity();
    Lead.Z = 0.f;
    Lead = (Lead * CirclePredictionTime).GetClampedToMaxSize(300.f);

    const float HalfHeight = Player->GetCapsuleComponent() ? Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
    const FVector Feet = Player->GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
    SpawnTelegraph(Feet + Lead, CircleRadius, CircleTelegraphDuration, CircleDamage);
}

void ABossEnemy::CastNova()
{
    PlayPatternMontage(NovaMontage);

    const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
    SpawnTelegraph(GetActorLocation() - FVector(0.f, 0.f, HalfHeight), NovaRadius, NovaTelegraphDuration, NovaDamage);
}

void ABossEnemy::CastBarrage()
{
    PlayPatternMontage(CircleCastMontage);

    const FVector Center = ArenaCenterActor ? ArenaCenterActor->GetActorLocation() : SpawnLocation;
    const int32 Count = FMath::RandRange(BarrageMinCount, FMath::Max(BarrageMinCount, BarrageMaxCount));

    // 아레나 바닥 높이 (기계/탱크 위에 장판이 생기지 않도록 같은 높이의 바닥만 허용)
    FVector CenterFloor = Center;
    const bool bHasCenterFloor = FindFloorPoint(Center, CenterFloor);

    TArray<FVector> Points;

    // 첫 장판은 플레이어 근처에 떨어뜨려 이동을 강제
    if (const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
    {
        const FVector2D Offset = FMath::RandPointInCircle(BarrageRadius * 0.5f);
        FVector Floor;
        if (FindFloorPoint(Player->GetActorLocation() + FVector(Offset, 0.f), Floor))
        {
            Points.Add(Floor);
        }
    }

    for (int32 Attempt = 0; Attempt < 40 && Points.Num() < Count; ++Attempt)
    {
        const FVector2D Rand = FMath::RandPointInCircle(BarrageSpreadRadius);
        const FVector Candidate = Center + FVector(Rand, 0.f);

        bool bTooClose = false;
        for (const FVector& P : Points)
        {
            if (FVector::DistSquared2D(P, Candidate) < FMath::Square(BarrageMinSeparation))
            {
                bTooClose = true;
                break;
            }
        }
        if (bTooClose)
        {
            continue;
        }

        FVector Floor;
        if (FindFloorPoint(Candidate, Floor)
            && FMath::Abs(Floor.Z - (bHasCenterFloor ? CenterFloor.Z : Center.Z)) < (bHasCenterFloor ? 120.f : 400.f))
        {
            Points.Add(Floor);
        }
    }

    for (const FVector& P : Points)
    {
        SpawnTelegraph(P, BarrageRadius, BarrageTelegraphDuration, BarrageDamage);
    }

    UE_LOG(LogTemp, Log, TEXT("Boss Barrage: %d zones"), Points.Num());
}

bool ABossEnemy::FindFloorPoint(const FVector& Around, FVector& OutPoint) const
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BossTelegraphFloor), false, this);
    if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
    {
        Params.AddIgnoredActor(Player);
    }
    const FVector Start(Around.X, Around.Y, Around.Z + 300.f);
    const FVector End(Around.X, Around.Y, Around.Z - 1000.f);
    if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
    {
        OutPoint = Hit.ImpactPoint;
        return true;
    }
    return false;
}

ABossTelegraphZone* ABossEnemy::SpawnTelegraph(const FVector& Location, float InRadius, float Duration, float InDamage)
{
    UClass* ZoneClass = TelegraphZoneClass ? TelegraphZoneClass.Get() : ABossTelegraphZone::StaticClass();

    ABossTelegraphZone* Zone = GetWorld()->SpawnActorDeferred<ABossTelegraphZone>(
        ZoneClass, FTransform(Location), this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Zone)
    {
        return nullptr;
    }

    Zone->Radius = InRadius;
    Zone->TelegraphDuration = Duration;
    Zone->Damage = InDamage;
    UGameplayStatics::FinishSpawningActor(Zone, FTransform(Location));

    ActiveTelegraphs.RemoveAll([](const TWeakObjectPtr<ABossTelegraphZone>& Z) { return !Z.IsValid(); });
    ActiveTelegraphs.Add(Zone);
    return Zone;
}

void ABossEnemy::PlayPatternMontage(UAnimMontage* Montage)
{
    if (!Montage || IsDead)
    {
        return;
    }
    // 2페이즈 포효 등 다른 몽타주를 끊지 않음 (장판은 몽타주와 무관하게 생성)
    if (const UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
    {
        if (Anim->IsAnyMontagePlaying())
        {
            return;
        }
    }
    PlayAnimMontage(Montage);
}

void ABossEnemy::ClearTelegraphs()
{
    for (const TWeakObjectPtr<ABossTelegraphZone>& Zone : ActiveTelegraphs)
    {
        if (Zone.IsValid())
        {
            Zone->Destroy();
        }
    }
    ActiveTelegraphs.Reset();
    CirclesRemaining = 0;
}


// ===================== Phantom Rush / 기둥 충돌 기절 / 시야 차단 충격파 =====================

void ABossEnemy::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    if (IsDead)
    {
        return;
    }

    switch (CurrentAction)
    {
    case EBossAction::RushWindup:
    {
        ActionElapsed += DeltaTime;
        FacePlayer(DeltaTime, 10.f);

        if (const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
        {
            const float Dist = FVector::Dist2D(GetActorLocation(), Player->GetActorLocation());
            RushLaneLength = FMath::Clamp(Dist + RushOvershoot, RushMinDistance, RushMaxDistance + RushOvershoot);
        }
        UpdateRushLane(RushLaneLength, ActionElapsed / FMath::Max(RushWindupTime, 0.1f));

        if (ActionElapsed >= RushWindupTime)
        {
            LaunchPhantomRush();
        }
        break;
    }
    case EBossAction::Rushing:
        TickRush(DeltaTime);
        break;

    case EBossAction::ShockwaveCharge:
    {
        ActionElapsed += DeltaTime;
        const float Alpha = FMath::Clamp(ActionElapsed / FMath::Max(ShockwaveChargeTime, 0.1f), 0.f, 1.f);
        FacePlayer(DeltaTime, 3.f);

        // 붉은 발광: 점점 강해지며 끝으로 갈수록 빠르게 깜빡임
        if (ChargeLight)
        {
            const float Flicker = 0.8f + 0.2f * FMath::Sin(ActionElapsed * FMath::Lerp(8.f, 40.f, Alpha));
            ChargeLight->SetIntensity(ChargeLightMaxIntensity * Alpha * Alpha * Flicker);
        }
        // 경고음: 피치/볼륨 상승
        if (ChargeAudio)
        {
            ChargeAudio->SetPitchMultiplier(FMath::Lerp(0.6f, 2.0f, Alpha));
            ChargeAudio->SetVolumeMultiplier(FMath::Lerp(0.5f, 1.5f, Alpha));
        }

        if (ActionElapsed >= ShockwaveChargeTime)
        {
            DetonateShockwave();
        }
        break;
    }
    default:
        break;
    }
}

void ABossEnemy::FacePlayer(float DeltaTime, float InterpSpeed)
{
    const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    if (!Player)
    {
        return;
    }
    const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
    if (ToPlayer.IsNearlyZero())
    {
        return;
    }
    const FRotator Target(0.f, ToPlayer.Rotation().Yaw, 0.f);
    const FRotator NewRot = FMath::RInterpTo(GetActorRotation(), Target, DeltaTime, InterpSpeed);
    SetActorRotation(NewRot);
    if (AController* C = GetController())
    {
        C->SetControlRotation(NewRot);
    }
}

void ABossEnemy::PlaySlotAnim(UAnimSequenceBase* Anim, float Duration, float PlayRate)
{
    if (!Anim || IsDead)
    {
        return;
    }
    UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
    if (!AnimInstance)
    {
        return;
    }
    const float Len = FMath::Max(Anim->GetPlayLength() / FMath::Max(PlayRate, 0.01f), 0.01f);
    const int32 Loops = FMath::Max(1, FMath::CeilToInt(Duration / Len));
    AnimInstance->PlaySlotAnimationAsDynamicMontage(Anim, PatternSlotName, 0.15f, 0.25f, PlayRate, Loops);
}

void ABossEnemy::SetRushLaneVisible(bool bVisible)
{
    if (RushLaneRing)
    {
        RushLaneRing->SetHiddenInGame(!bVisible);
    }
    if (RushLaneFill)
    {
        RushLaneFill->SetHiddenInGame(!bVisible);
    }
}

void ABossEnemy::UpdateRushLane(float Length, float FillAlpha)
{
    FillAlpha = FMath::Clamp(FillAlpha, 0.f, 1.f);

    const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
    const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
    const FVector Base = GetActorLocation() - FVector(0.f, 0.f, HalfHeight - 3.f);
    const FRotator Yaw(0.f, GetActorRotation().Yaw, 0.f);

    // Plane 메시는 100x100. 머티리얼의 원형 마스크가 늘어나 타원형 돌진 경로가 됨
    if (RushLaneRing)
    {
        RushLaneRing->SetWorldLocationAndRotation(Base + Forward * (Length * 0.5f) + FVector(0.f, 0.f, 0.5f), Yaw);
        RushLaneRing->SetWorldScale3D(FVector(Length / 100.f, RushLaneWidth / 100.f, 1.f));
    }
    if (RushLaneFill)
    {
        const float FillLen = FMath::Max(Length * FillAlpha, 10.f);
        RushLaneFill->SetWorldLocationAndRotation(Base + Forward * (FillLen * 0.5f), Yaw);
        RushLaneFill->SetWorldScale3D(FVector(FillLen / 100.f, RushLaneWidth * 0.9f / 100.f, 1.f));
    }
    if (LaneFillMID)
    {
        LaneFillMID->SetScalarParameterValue(TEXT("Opacity"), FMath::Lerp(0.25f, 0.65f, FillAlpha));
        LaneFillMID->SetScalarParameterValue(TEXT("Glow"), FMath::Lerp(2.f, 10.f, FillAlpha));
    }
    if (LaneRingMID)
    {
        const float Pulse = 0.5f + 0.5f * FMath::Sin(ActionElapsed * FMath::Lerp(8.f, 30.f, FillAlpha));
        LaneRingMID->SetScalarParameterValue(TEXT("Glow"), FMath::Lerp(6.f, 14.f, FillAlpha) * FMath::Lerp(0.7f, 1.f, Pulse));
    }
}

void ABossEnemy::StartPhantomRush()
{
    CurrentAction = EBossAction::RushWindup;
    ActionElapsed = 0.f;

    if (AAIController* AI = Cast<AAIController>(GetController()))
    {
        AI->StopMovement();
    }
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->StopMovementImmediately();
    }

    PlaySlotAnim(RushWindupAnim, RushWindupTime);
    SetRushLaneVisible(true);
    UpdateRushLane(RushLaneLength, 0.f);

    UE_LOG(LogTemp, Log, TEXT("Boss Phantom Rush: wind-up"));
}

void ABossEnemy::LaunchPhantomRush()
{
    SetRushLaneVisible(false);

    // 경고가 끝난 순간의 플레이어 위치를 향해 직선 돌진 (돌진 중에는 방향 고정)
    const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    FVector Dir = GetActorForwardVector().GetSafeNormal2D();
    float Dist = RushLaneLength - RushOvershoot;
    if (Player)
    {
        const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
        if (!ToPlayer.IsNearlyZero())
        {
            Dir = ToPlayer.GetSafeNormal2D();
            Dist = ToPlayer.Size2D();
        }
    }
    RushDirection = Dir;
    RushRemaining = FMath::Clamp(Dist + RushOvershoot, 0.f, RushMaxDistance + RushOvershoot);
    SetActorRotation(FRotator(0.f, Dir.Rotation().Yaw, 0.f));

    CurrentAction = EBossAction::Rushing;
    ActionElapsed = 0.f;

    // 이동 컴포넌트는 정지시키고 직접 스윕 이동 (Velocity는 애니메이션용으로만 설정)
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->StopMovementImmediately();
        Move->SetMovementMode(MOVE_None);
        Move->Velocity = RushDirection * RushSpeed;
    }
    // 바닥과의 초기 겹침으로 스윕이 막히지 않도록 살짝 띄움
    AddActorWorldOffset(FVector(0.f, 0.f, 4.f), true);

    if (RushLaunchSound)
    {
        UGameplayStatics::PlaySoundAtLocation(this, RushLaunchSound, GetActorLocation());
    }
    UE_LOG(LogTemp, Log, TEXT("Boss Phantom Rush: launch (%.0f cm)"), RushRemaining);
}

void ABossEnemy::TickRush(float DeltaTime)
{
    ActionElapsed += DeltaTime;

    ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));

    // 플레이어 몸에 닿았는지 (캡슐 채널 설정과 무관하게 거리로도 판정)
    auto TryHitPlayer = [this, Player]() -> bool
    {
        if (!Player)
        {
            return false;
        }
        const float MyRadius = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleRadius() : 50.f;
        const float PlayerRadius = Player->GetCapsuleComponent() ? Player->GetCapsuleComponent()->GetScaledCapsuleRadius() : 40.f;
        if (FVector::DistSquared2D(GetActorLocation(), Player->GetActorLocation()) > FMath::Square(MyRadius + PlayerRadius + 30.f)
            || FMath::Abs(GetActorLocation().Z - Player->GetActorLocation().Z) > 200.f)
        {
            return false;
        }
        UGameplayStatics::ApplyDamage(Player, RushDamage, GetController(), this, UDamageType::StaticClass());
        Player->LaunchCharacter(RushDirection * RushKnockback + FVector(0.f, 0.f, 350.f), true, true);
        UE_LOG(LogTemp, Log, TEXT("Boss Phantom Rush: hit player"));
        EndRush();
        return true;
    };

    if (TryHitPlayer())
    {
        return;
    }

    const float Step = FMath::Min(RushSpeed * DeltaTime, RushRemaining);
    const FVector Delta = RushDirection * Step;

    FHitResult Hit;
    AddActorWorldOffset(Delta, true, &Hit);
    RushRemaining -= Step * (Hit.bBlockingHit ? Hit.Time : 1.f);

    if (Hit.bBlockingHit)
    {
        AActor* Other = Hit.GetActor();
        if (Other && Other == Player)
        {
            // 스윕으로 플레이어 캡슐에 막힘 → 근접 판정으로 처리
            if (!TryHitPlayer())
            {
                EndRush();
            }
            return;
        }
        if (Cast<APawn>(Other) || Hit.bStartPenetrating)
        {
            // 다른 폰에 막히거나 겹친 상태로 시작 → 기절 없이 돌진만 종료
            EndRush();
            return;
        }
        if (Hit.ImpactNormal.Z > 0.7f)
        {
            // 경사/바닥 턱: 면을 따라 남은 이동 계속
            const FVector Slide = FVector::VectorPlaneProject(Delta * (1.f - Hit.Time), Hit.Normal);
            FHitResult SlideHit;
            AddActorWorldOffset(Slide, true, &SlideHit);
            if (SlideHit.bBlockingHit && SlideHit.ImpactNormal.Z <= 0.7f && !Cast<APawn>(SlideHit.GetActor()))
            {
                CrashIntoObstacle(SlideHit);
                return;
            }
        }
        else
        {
            // 기둥/벽 정면 충돌 → 기절
            CrashIntoObstacle(Hit);
            return;
        }
    }

    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->Velocity = RushDirection * RushSpeed;
    }

    if (RushRemaining <= 1.f || ActionElapsed > 3.f)
    {
        EndRush();
    }
}

void ABossEnemy::EndRush()
{
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->Velocity = FVector::ZeroVector;
        Move->SetMovementMode(MOVE_Walking);
    }
    SetRushLaneVisible(false);
    CurrentAction = EBossAction::None;
    ActionElapsed = 0.f;
}

void ABossEnemy::CrashIntoObstacle(const FHitResult& Hit)
{
    EndRush();

    CurrentAction = EBossAction::Stunned;
    const float Now = GetWorld()->GetTimeSeconds();
    StaggerEndTime = Now + CrashStunDuration; // AI 이동/공격 정지

    UE_LOG(LogTemp, Warning, TEXT("Boss Phantom Rush: crashed into %s → stunned %.1fs"),
        Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("obstacle"), CrashStunDuration);

    const FVector ImpactPoint = Hit.ImpactPoint;
    if (CrashImpactSound)
    {
        UGameplayStatics::PlaySoundAtLocation(this, CrashImpactSound, ImpactPoint, 1.5f);
    }
    if (CrashPainSound)
    {
        UGameplayStatics::PlaySoundAtLocation(this, CrashPainSound, GetActorLocation());
    }
    if (CrashCameraShake && CrashShakeScale > 0.f)
    {
        if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
        {
            const APawn* ViewPawn = PC->GetPawn();
            const float Dist = ViewPawn ? FVector::Dist(ViewPawn->GetActorLocation(), ImpactPoint) : 0.f;
            const float Falloff = 1.f - FMath::Clamp((Dist - 1500.f) / 2500.f, 0.f, 1.f);
            if (Falloff > 0.f)
            {
                PC->ClientStartCameraShake(CrashCameraShake, CrashShakeScale * Falloff);
            }
        }
    }

    // 기절 모션: Stun_Start → Stun_Loop → Stun_End (총 CrashStunDuration)
    StopAnimMontage();
    const float StartLen = StunStartAnim ? StunStartAnim->GetPlayLength() : 0.f;
    const float EndLen = StunEndAnim ? StunEndAnim->GetPlayLength() : 0.f;
    const float LoopTime = FMath::Max(CrashStunDuration - StartLen - EndLen, 0.3f);

    if (StunStartAnim)
    {
        PlaySlotAnim(StunStartAnim, StartLen);
        FTimerHandle LoopHandle;
        GetWorldTimerManager().SetTimer(LoopHandle, FTimerDelegate::CreateWeakLambda(this, [this, LoopTime]()
        {
            if (CurrentAction == EBossAction::Stunned)
            {
                PlaySlotAnim(StunLoopAnim, LoopTime);
            }
        }), FMath::Max(StartLen - 0.1f, 0.05f), false);
    }
    else
    {
        PlaySlotAnim(StunLoopAnim, LoopTime);
    }

    if (StunEndAnim && CrashStunDuration - EndLen > 0.1f)
    {
        FTimerHandle EndAnimHandle;
        GetWorldTimerManager().SetTimer(EndAnimHandle, FTimerDelegate::CreateWeakLambda(this, [this, EndLen]()
        {
            if (CurrentAction == EBossAction::Stunned)
            {
                PlaySlotAnim(StunEndAnim, EndLen);
            }
        }), CrashStunDuration - EndLen, false);
    }

    GetWorldTimerManager().SetTimer(ActionTimerHandle, this, &ABossEnemy::EndStun, CrashStunDuration, false);
}

void ABossEnemy::EndStun()
{
    if (CurrentAction != EBossAction::Stunned)
    {
        return;
    }
    CurrentAction = EBossAction::None;
    StaggerEndTime = -1.f;
}

void ABossEnemy::CheckShockwaveThresholds()
{
    if (MaxHP <= 0.f)
    {
        return;
    }
    if (ShockwaveThresholdsFired.Num() != ShockwaveHPThresholds.Num())
    {
        ShockwaveThresholdsFired.SetNum(ShockwaveHPThresholds.Num());
    }

    const float Ratio = CurrentHP / MaxHP;
    for (int32 i = 0; i < ShockwaveHPThresholds.Num(); ++i)
    {
        if (!ShockwaveThresholdsFired[i] && Ratio <= ShockwaveHPThresholds[i])
        {
            ShockwaveThresholdsFired[i] = true;
            ++PendingShockwaves;
            UE_LOG(LogTemp, Warning, TEXT("Boss HP %.0f%% → arena shockwave queued"), ShockwaveHPThresholds[i] * 100.f);
        }
    }
}

void ABossEnemy::StartShockwave()
{
    CurrentAction = EBossAction::ShockwaveCharge;
    ActionElapsed = 0.f;

    if (AAIController* AI = Cast<AAIController>(GetController()))
    {
        AI->StopMovement();
    }
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->StopMovementImmediately();
    }

    PlaySlotAnim(ShockwaveChargeAnim, ShockwaveChargeTime);

    if (ShockwaveVoiceSound)
    {
        UGameplayStatics::PlaySoundAtLocation(this, ShockwaveVoiceSound, GetActorLocation());
    }
    if (ShockwaveChargeSound)
    {
        ChargeAudio = UGameplayStatics::SpawnSoundAttached(ShockwaveChargeSound, GetRootComponent());
        if (ChargeAudio)
        {
            ChargeAudio->SetPitchMultiplier(0.6f);
            ChargeAudio->SetVolumeMultiplier(0.5f);
        }
    }
    if (ChargeLight)
    {
        ChargeLight->SetIntensity(0.f);
        ChargeLight->SetVisibility(true);
    }

    // 보스 주변 붉은 에너지 원 (시각/폭발 연출 전용, 데미지 0 — 실제 판정은 시야 트레이스)
    const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
    SpawnTelegraph(GetActorLocation() - FVector(0.f, 0.f, HalfHeight), ShockwaveVisualRadius, ShockwaveChargeTime, 0.f);

    UE_LOG(LogTemp, Warning, TEXT("Boss Shockwave: charging %.1fs — hide behind a pillar!"), ShockwaveChargeTime);
}

void ABossEnemy::DetonateShockwave()
{
    StopPatternAudioAndGlow();
    if (UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
    {
        Anim->StopSlotAnimation(0.25f, PatternSlotName);
    }
    CurrentAction = EBossAction::None;
    ActionElapsed = 0.f;

    ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (!Player || (Cast<ABelicaCharacter>(Player) && Cast<ABelicaCharacter>(Player)->IsPlayerDead()))
    {
        return;
    }

    // 보스 → 플레이어 가시선 (몸통 / 머리). 하나라도 뚫려 있으면 노출
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BossShockwaveLOS), false, this);
    for (const TWeakObjectPtr<ABossTelegraphZone>& Zone : ActiveTelegraphs)
    {
        if (Zone.IsValid())
        {
            Params.AddIgnoredActor(Zone.Get());
        }
    }

    const FVector Eye = GetActorLocation() + FVector(0.f, 0.f, 60.f);
    const float HalfHeight = Player->GetCapsuleComponent() ? Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
    const FVector Targets[] = {
        Player->GetActorLocation(),
        Player->GetActorLocation() + FVector(0.f, 0.f, HalfHeight * 0.75f)
    };

    bool bExposed = false;
    AActor* Blocker = nullptr;
    for (const FVector& Target : Targets)
    {
        FHitResult Hit;
        const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Eye, Target, ECC_Visibility, Params);
        if (!bHit || Hit.GetActor() == Player)
        {
            bExposed = true;
            break;
        }
        Blocker = Hit.GetActor();
    }

    if (bExposed)
    {
        UGameplayStatics::ApplyDamage(Player, ShockwaveDamage, GetController(), this, UDamageType::StaticClass());
        const FVector Away = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
        Player->LaunchCharacter(Away * ShockwaveKnockback + FVector(0.f, 0.f, 400.f), true, true);
        UE_LOG(LogTemp, Warning, TEXT("Boss Shockwave: player EXPOSED → %.0f damage"), ShockwaveDamage);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("Boss Shockwave: blocked by %s → 0 damage"),
            Blocker ? *Blocker->GetName() : TEXT("cover"));
    }
}

void ABossEnemy::StopPatternAudioAndGlow()
{
    if (ChargeAudio)
    {
        ChargeAudio->FadeOut(0.15f, 0.f);
        ChargeAudio = nullptr;
    }
    if (ChargeLight)
    {
        ChargeLight->SetIntensity(0.f);
        ChargeLight->SetVisibility(false);
    }
}

void ABossEnemy::Die(const FVector& ShotDirection)
{
    StopPatternAudioAndGlow();
    SetRushLaneVisible(false);
    if (CurrentAction == EBossAction::Rushing)
    {
        if (UCharacterMovementComponent* Move = GetCharacterMovement())
        {
            Move->Velocity = FVector::ZeroVector;
            Move->SetMovementMode(MOVE_Walking);
        }
    }
    CurrentAction = EBossAction::None;
    PendingShockwaves = 0;
    ClearTelegraphs();

    Super::Die(ShotDirection);
}
