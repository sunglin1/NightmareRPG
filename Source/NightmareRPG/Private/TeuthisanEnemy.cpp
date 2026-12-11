#include "TeuthisanEnemy.h"

#include "EnemyAIController.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    FTeuthisanAttackStep MakeStep(UAnimMontage* Montage, float PlayRate, float HitTime, float Damage,
                                  float LungeMaxSpeed = 0.f, float NextStepTime = -1.f)
    {
        FTeuthisanAttackStep Step;
        Step.Montage = Montage;
        Step.PlayRate = PlayRate;
        Step.HitTime = HitTime;
        Step.Damage = Damage;
        Step.LungeMaxSpeed = LungeMaxSpeed;
        Step.NextStepTime = NextStepTime;
        return Step;
    }

    FTeuthisanAttackPattern MakePattern(FName Name, float MinRange, float MaxRange, float Weight, float Cooldown,
                                        float HitReach, float HitHalfAngleDeg, TArray<FTeuthisanAttackStep> Steps)
    {
        FTeuthisanAttackPattern Pattern;
        Pattern.Name = Name;
        Pattern.MinRange = MinRange;
        Pattern.MaxRange = MaxRange;
        Pattern.Weight = Weight;
        Pattern.Cooldown = Cooldown;
        Pattern.HitReach = HitReach;
        Pattern.HitHalfAngleDeg = HitHalfAngleDeg;
        Pattern.Steps = MoveTemp(Steps);
        return Pattern;
    }
}

ATeuthisanEnemy::ATeuthisanEnemy()
{
    // 모든 공격/추격 로직은 AEnemyAIController::Tick에서 구동된다.
    // 기본 AIController로 빙의되면 아무 행동도 하지 않으므로 명시적으로 지정.
    AIControllerClass = AEnemyAIController::StaticClass();
    AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

    // 몽타주는 모두 ASCTeuthisan/anim 의 stand / death 시퀀스에서 잘라낸 것.
    // 타격 시점은 stand 시퀀스 본 속도 측정값(돌진 임팩트 5.62s) 기준.
    static ConstructorHelpers::FObjectFinder<UAnimMontage> BiteFinder(
        TEXT("/Game/Enemy/NormalEnemy_Teuthisan/Montages/AM_Teuthisan_Bite.AM_Teuthisan_Bite"));
    static ConstructorHelpers::FObjectFinder<UAnimMontage> RearSlamFinder(
        TEXT("/Game/Enemy/ASCTeuthisan/anim/Tattack.Tattack"));
    static ConstructorHelpers::FObjectFinder<UAnimMontage> PounceFinder(
        TEXT("/Game/Enemy/NormalEnemy_Teuthisan/Montages/AM_Teuthisan_Pounce.AM_Teuthisan_Pounce"));
    static ConstructorHelpers::FObjectFinder<UAnimMontage> TauntFinder(
        TEXT("/Game/Enemy/NormalEnemy_Teuthisan/Montages/AM_Teuthisan_Taunt.AM_Teuthisan_Taunt"));
    static ConstructorHelpers::FObjectFinder<UAnimMontage> RoarFinder(
        TEXT("/Game/Enemy/NormalEnemy_Teuthisan/Montages/AM_Teuthisan_Roar.AM_Teuthisan_Roar"));
    static ConstructorHelpers::FObjectFinder<UAnimMontage> HitFrontFinder(
        TEXT("/Game/Enemy/NormalEnemy_Teuthisan/Montages/AM_Teuthisan_Hit_Front.AM_Teuthisan_Hit_Front"));
    static ConstructorHelpers::FObjectFinder<UAnimMontage> HitBackFinder(
        TEXT("/Game/Enemy/NormalEnemy_Teuthisan/Montages/AM_Teuthisan_Hit_Back.AM_Teuthisan_Hit_Back"));
    static ConstructorHelpers::FObjectFinder<UAnimMontage> HitLeftFinder(
        TEXT("/Game/Enemy/NormalEnemy_Teuthisan/Montages/AM_Teuthisan_Hit_Left.AM_Teuthisan_Hit_Left"));
    static ConstructorHelpers::FObjectFinder<UAnimMontage> HitRightFinder(
        TEXT("/Game/Enemy/NormalEnemy_Teuthisan/Montages/AM_Teuthisan_Hit_Right.AM_Teuthisan_Hit_Right"));
    static ConstructorHelpers::FObjectFinder<UAnimMontage> DeathFullFinder(
        TEXT("/Game/Enemy/ASCTeuthisan/anim/Tdeath.Tdeath"));
    static ConstructorHelpers::FObjectFinder<UAnimMontage> DeathQuickFinder(
        TEXT("/Game/Enemy/NormalEnemy_Teuthisan/Montages/AM_Teuthisan_Death_Quick.AM_Teuthisan_Death_Quick"));

    UAnimMontage* Bite = BiteFinder.Object;
    UAnimMontage* RearSlam = RearSlamFinder.Object;
    UAnimMontage* Pounce = PounceFinder.Object;

    MaxHP = 100.f;
    AttackDamage = 18.f;
    AttackRange = 175.f;
    AttackCooldown = 2.0f;
    HitStaggerTime = 0.25f;    // 0.4 -> 0.25 (경직 -37.5%)
    HitReactCooldown = 0.6f;   // 연사 중 피격 모션/경직 재발동 최소 간격

    //                         Name             Min   Max   Weight Cooldown Reach Angle
    AttackPatterns.Add(MakePattern(TEXT("Bite"),         0.f, 175.f, 3.f,  0.f, 175.f, 65.f,
        { MakeStep(Bite, 1.15f, 0.62f, 14.f) }));
    AttackPatterns.Add(MakePattern(TEXT("RearSlam"),     0.f, 175.f, 2.f,  4.f, 195.f, 75.f,
        { MakeStep(RearSlam, 1.0f, 1.62f, 30.f) }));
    AttackPatterns.Add(MakePattern(TEXT("DoubleStrike"), 0.f, 175.f, 2.f,  6.f, 175.f, 65.f,
        { MakeStep(Bite, 1.25f, 0.62f, 11.f, 0.f, 1.05f), MakeStep(Bite, 1.15f, 0.62f, 13.f) }));
    AttackPatterns.Add(MakePattern(TEXT("Pounce"),     175.f, 430.f, 3.f,  5.f, 210.f, 60.f,
        { MakeStep(Pounce, 1.0f, 1.02f, 22.f, 1400.f) }));
    AttackPatterns.Add(MakePattern(TEXT("Taunt"),      260.f, 700.f, 1.f, 14.f,   0.f,  0.f,
        { MakeStep(TauntFinder.Object, 1.0f, 0.f, 0.f) }));

    RoarMontage = RoarFinder.Object;
    HitFrontMontage = HitFrontFinder.Object;
    HitBackMontage = HitBackFinder.Object;
    HitLeftMontage = HitLeftFinder.Object;
    HitRightMontage = HitRightFinder.Object;

    // ShotDirection이 없는 데미지(폭발 등)에서 쓰는 랜덤 피격 / 기본 사망
    HitMontages = { HitFrontMontage, HitLeftMontage, HitRightMontage, HitBackMontage };
    AttackMontages = { Bite, RearSlam, Pounce };
    DeathMontage = DeathFullFinder.Object;
    DeathMontageVariants = { DeathFullFinder.Object, DeathQuickFinder.Object };
}

FName ATeuthisanEnemy::GetCurrentPatternName() const
{
    return AttackPatterns.IsValidIndex(ActivePattern) ? AttackPatterns[ActivePattern].Name : NAME_None;
}

float ATeuthisanEnemy::MontageDuration(const UAnimMontage* Montage, float PlayRate) const
{
    if (!Montage)
    {
        return 0.f;
    }
    return Montage->GetPlayLength() / FMath::Max(PlayRate * Montage->RateScale, 0.01f);
}

bool ATeuthisanEnemy::IsAttackInProgress() const
{
    const UWorld* World = GetWorld();
    return World && World->GetTimeSeconds() < BusyUntil;
}

bool ATeuthisanEnemy::IsPatternReady(int32 Index, float Distance) const
{
    const FTeuthisanAttackPattern& Pattern = AttackPatterns[Index];
    if (Pattern.Weight <= 0.f || Pattern.Steps.IsEmpty() || !Pattern.Steps[0].Montage)
    {
        return false;
    }
    if (Distance < Pattern.MinRange || Distance > Pattern.MaxRange)
    {
        return false;
    }
    if (Pattern.Cooldown > 0.f && PatternLastUsedTime.IsValidIndex(Index))
    {
        return GetWorld()->GetTimeSeconds() - PatternLastUsedTime[Index] >= Pattern.Cooldown;
    }
    return true;
}

int32 ATeuthisanEnemy::ChoosePattern(float Distance) const
{
    TArray<int32, TInlineAllocator<8>> Candidates;
    for (int32 i = 0; i < AttackPatterns.Num(); ++i)
    {
        if (IsPatternReady(i, Distance))
        {
            Candidates.Add(i);
        }
    }
    if (Candidates.IsEmpty())
    {
        return INDEX_NONE;
    }

    // 직전 패턴은 가중치를 낮춰 같은 공격의 연속 반복을 줄임
    auto WeightOf = [&](int32 Index)
    {
        const float W = AttackPatterns[Index].Weight;
        return (Index == LastPattern && Candidates.Num() > 1) ? W * 0.35f : W;
    };

    float Total = 0.f;
    for (int32 Index : Candidates)
    {
        Total += WeightOf(Index);
    }

    float Roll = FMath::FRandRange(0.f, Total);
    for (int32 Index : Candidates)
    {
        Roll -= WeightOf(Index);
        if (Roll <= 0.f)
        {
            return Index;
        }
    }
    return Candidates.Last();
}

bool ATeuthisanEnemy::CanAttackAtDistance(float Distance) const
{
    return !IsDead && ChoosePattern(Distance) != INDEX_NONE;
}

void ATeuthisanEnemy::Attack(AActor* Target)
{
    if (!Target || IsDead || IsAttackInProgress())
    {
        return;
    }

    const float Distance = FVector::Dist(GetActorLocation(), Target->GetActorLocation());
    const int32 PatternIndex = ChoosePattern(Distance);
    if (PatternIndex == INDEX_NONE)
    {
        return;
    }

    CurrentTarget = Target;
    ActivePattern = PatternIndex;
    LastPattern = PatternIndex;
    if (PatternLastUsedTime.Num() < AttackPatterns.Num())
    {
        PatternLastUsedTime.Init(-1000.f, AttackPatterns.Num());
    }
    PatternLastUsedTime[PatternIndex] = GetWorld()->GetTimeSeconds();

    UE_LOG(LogTemp, Log, TEXT("Teuthisan %s: pattern %s (dist %.0f)"),
        *GetName(), *AttackPatterns[PatternIndex].Name.ToString(), Distance);

    FaceTarget();
    StartStep(0);
}

void ATeuthisanEnemy::StartStep(int32 StepIndex)
{
    if (IsDead || !AttackPatterns.IsValidIndex(ActivePattern)
        || !AttackPatterns[ActivePattern].Steps.IsValidIndex(StepIndex))
    {
        FinishAttack();
        return;
    }

    const TArray<FTeuthisanAttackStep>& Steps = AttackPatterns[ActivePattern].Steps;
    const FTeuthisanAttackStep& Step = Steps[StepIndex];
    ActiveStep = StepIndex;

    const float Rate = FMath::Max(Step.PlayRate, 0.1f);
    if (!Step.Montage || PlayAnimMontage(Step.Montage, Rate) <= 0.f)
    {
        FinishAttack();
        return;
    }

    const float Duration = MontageDuration(Step.Montage, Rate);
    BusyUntil = GetWorld()->GetTimeSeconds() + Duration + PostAttackRecovery;

    FTimerManager& Timers = GetWorldTimerManager();
    Timers.ClearTimer(StepHitTimer);
    Timers.ClearTimer(LungeTimer);
    Timers.ClearTimer(AimTimer);
    Timers.ClearTimer(NextStepTimer);

    if (Step.Damage > 0.f)
    {
        Timers.SetTimer(StepHitTimer, this, &ATeuthisanEnemy::ExecuteStepHit, FMath::Max(Step.HitTime / Rate, 0.01f), false);

        // 타격 직전 재조준 (마지막 0.3초 동안 옆으로 피하면 빗나감)
        const float AimDelay = (Step.HitTime - 0.3f) / Rate;
        if (AimDelay > 0.02f)
        {
            Timers.SetTimer(AimTimer, this, &ATeuthisanEnemy::FaceTarget, AimDelay, false);
        }
    }

    if (Step.LungeMaxSpeed > 0.f)
    {
        Timers.SetTimer(LungeTimer, this, &ATeuthisanEnemy::ExecuteLunge,
            FMath::Max((Step.HitTime - Step.LungeLeadTime) / Rate, 0.01f), false);
    }

    if (Steps.IsValidIndex(StepIndex + 1))
    {
        const float NextDelay = Step.NextStepTime >= 0.f
            ? Step.NextStepTime / Rate
            : Duration - Step.Montage->BlendOut.GetBlendTime();
        Timers.SetTimer(NextStepTimer, this, &ATeuthisanEnemy::AdvanceStep, FMath::Max(NextDelay, 0.05f), false);
    }
    else
    {
        Timers.SetTimer(NextStepTimer, this, &ATeuthisanEnemy::FinishAttack, Duration + PostAttackRecovery, false);
    }
}

void ATeuthisanEnemy::AdvanceStep()
{
    StartStep(ActiveStep + 1);
}

void ATeuthisanEnemy::ExecuteStepHit()
{
    AActor* Target = CurrentTarget.Get();
    if (IsDead || !Target || !AttackPatterns.IsValidIndex(ActivePattern)
        || !AttackPatterns[ActivePattern].Steps.IsValidIndex(ActiveStep))
    {
        return;
    }

    const FTeuthisanAttackPattern& Pattern = AttackPatterns[ActivePattern];
    const FTeuthisanAttackStep& Step = Pattern.Steps[ActiveStep];

    const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
    float TargetRadius = 0.f;
    if (const ACharacter* TargetCharacter = Cast<ACharacter>(Target))
    {
        TargetRadius = TargetCharacter->GetCapsuleComponent()->GetScaledCapsuleRadius();
    }

    const bool bInReach = (ToTarget.Size2D() - TargetRadius) <= Pattern.HitReach && FMath::Abs(ToTarget.Z) <= 200.f;
    const float MinDot = FMath::Cos(FMath::DegreesToRadians(Pattern.HitHalfAngleDeg));
    const bool bInFront = FVector::DotProduct(GetActorForwardVector().GetSafeNormal2D(), ToTarget.GetSafeNormal2D()) >= MinDot;

    if (bInReach && bInFront)
    {
        UGameplayStatics::ApplyDamage(Target, Step.Damage, GetController(), this, UDamageType::StaticClass());
        UE_LOG(LogTemp, Warning, TEXT("Teuthisan %s hit (%s step %d): %.0f damage"),
            *GetName(), *Pattern.Name.ToString(), ActiveStep, Step.Damage);
    }
    else
    {
        UE_LOG(LogTemp, Log, TEXT("Teuthisan %s missed (%s step %d)"), *GetName(), *Pattern.Name.ToString(), ActiveStep);
    }
}

void ATeuthisanEnemy::ExecuteLunge()
{
    AActor* Target = CurrentTarget.Get();
    if (IsDead || !Target || !AttackPatterns.IsValidIndex(ActivePattern)
        || !AttackPatterns[ActivePattern].Steps.IsValidIndex(ActiveStep))
    {
        return;
    }

    const FTeuthisanAttackStep& Step = AttackPatterns[ActivePattern].Steps[ActiveStep];
    FaceTarget();

    const float Travel = FVector::Dist2D(GetActorLocation(), Target->GetActorLocation()) - LungeStopDistance;
    if (Travel <= 20.f)
    {
        return;
    }

    // 낮은 포물선 도약: Z 125 → 체공 약 0.26초, 그 동안 Travel 만큼 이동
    constexpr float LaunchZ = 125.f;
    const float Gravity = FMath::Max(FMath::Abs(GetCharacterMovement()->GetGravityZ()), 1.f);
    const float AirTime = 2.f * LaunchZ / Gravity;
    const float Speed = FMath::Min(Travel / AirTime, Step.LungeMaxSpeed);

    LaunchCharacter(GetActorForwardVector().GetSafeNormal2D() * Speed + FVector(0.f, 0.f, LaunchZ), true, true);
}

void ATeuthisanEnemy::FinishAttack()
{
    ActivePattern = INDEX_NONE;
    ActiveStep = INDEX_NONE;
    if (const UWorld* World = GetWorld())
    {
        BusyUntil = FMath::Min(BusyUntil, World->GetTimeSeconds());
    }
}

void ATeuthisanEnemy::CancelAttack()
{
    FTimerManager& Timers = GetWorldTimerManager();
    Timers.ClearTimer(StepHitTimer);
    Timers.ClearTimer(LungeTimer);
    Timers.ClearTimer(AimTimer);
    Timers.ClearTimer(NextStepTimer);
    ActivePattern = INDEX_NONE;
    ActiveStep = INDEX_NONE;
    BusyUntil = -1.f;
}

void ATeuthisanEnemy::FaceTarget()
{
    const AActor* Target = CurrentTarget.Get();
    if (IsDead || !Target)
    {
        return;
    }

    const FVector Dir = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
    if (!Dir.IsNearlyZero())
    {
        SetActorRotation(FRotator(0.f, Dir.Rotation().Yaw, 0.f));
    }
}

void ATeuthisanEnemy::OnAggroAcquired()
{
    const float Now = GetWorld()->GetTimeSeconds();
    if (!RoarMontage || IsAttackInProgress() || Now - LastRoarTime < RoarCooldown)
    {
        return;
    }

    LastRoarTime = Now;
    CurrentTarget = UGameplayStatics::GetPlayerPawn(this, 0);
    FaceTarget();

    if (PlayAnimMontage(RoarMontage) > 0.f)
    {
        // 포효 동안 AI는 제자리 (블렌드아웃 직전에 추격 재개)
        BusyUntil = Now + MontageDuration(RoarMontage, 1.f) - RoarMontage->BlendOut.GetBlendTime();
        UE_LOG(LogTemp, Log, TEXT("Teuthisan %s roars (aggro acquired)"), *GetName());
    }
}

void ATeuthisanEnemy::PlayHitReaction(const FVector& ShotDirection)
{
    // 피격은 진행 중인 공격을 끊음 (대기 중인 타격/도약 취소 → 카운터 기회)
    CancelAttack();

    UAnimMontage* Montage = nullptr;
    const FVector FromDir = (-ShotDirection).GetSafeNormal2D();
    if (!FromDir.IsNearlyZero())
    {
        const float Front = FVector::DotProduct(FromDir, GetActorForwardVector().GetSafeNormal2D());
        const float Right = FVector::DotProduct(FromDir, GetActorRightVector().GetSafeNormal2D());
        if (FMath::Abs(Front) >= FMath::Abs(Right))
        {
            Montage = Front >= 0.f ? HitFrontMontage : HitBackMontage;
        }
        else
        {
            Montage = Right >= 0.f ? HitRightMontage : HitLeftMontage;
        }
    }

    if (Montage)
    {
        PlayAnimMontage(Montage);
    }
    else
    {
        Super::PlayHitReaction(ShotDirection);
    }
}

void ATeuthisanEnemy::Die(const FVector& ShotDirection)
{
    if (IsDead)
    {
        return;
    }

    CancelAttack();

    TArray<UAnimMontage*, TInlineAllocator<4>> Valid;
    for (UAnimMontage* Variant : DeathMontageVariants)
    {
        if (Variant)
        {
            Valid.Add(Variant);
        }
    }
    if (!Valid.IsEmpty())
    {
        DeathMontage = Valid[FMath::RandRange(0, Valid.Num() - 1)];
    }

    Super::Die(ShotDirection);
}
