#pragma once

#include "CoreMinimal.h"
#include "EnemyBase.h"
#include "TeuthisanEnemy.generated.h"

class UAnimMontage;

// 공격 패턴을 구성하는 한 동작 (몽타주 1개 + 타격 시점)
USTRUCT(BlueprintType)
struct FTeuthisanAttackStep
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack")
    TObjectPtr<UAnimMontage> Montage = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.1"))
    float PlayRate = 1.f;

    // 몽타주 시작 후 타격 판정 시점 (몽타주 시간 기준, PlayRate로 자동 보정)
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack")
    float HitTime = 0.6f;

    // 0이면 타격 판정 없음 (위협/도발 모션)
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack")
    float Damage = 15.f;

    // > 0 이면 타격 직전에 대상 방향으로 도약 (루트 모션이 없는 애니메이션의 돌진 보정)
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack")
    float LungeMaxSpeed = 0.f;

    // 도약 시작 = HitTime - LungeLeadTime (몽타주 시간 기준)
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack")
    float LungeLeadTime = 0.16f;

    // 다음 동작으로 이어지는 시점 (몽타주 시간 기준). < 0 이면 몽타주 블렌드아웃 시점
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack")
    float NextStepTime = -1.f;
};

// 거리/쿨다운/가중치로 선택되는 공격 패턴 (단타, 강타, 콤보, 돌진, 도발)
USTRUCT(BlueprintType)
struct FTeuthisanAttackPattern
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack")
    FName Name;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack")
    float MinRange = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack")
    float MaxRange = 175.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0"))
    float Weight = 1.f;

    // 같은 패턴 재사용 대기 시간 (초)
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack")
    float Cooldown = 0.f;

    // 타격 시점에 대상이 이 거리 / 전방 각도 안에 있어야 명중 (회피 가능)
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack")
    float HitReach = 180.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack")
    float HitHalfAngleDeg = 70.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack")
    TArray<FTeuthisanAttackStep> Steps;
};

/**
 * Teuthisan 전용 적. EnemyBase / EnemyAIController의 확장 훅만 재정의하므로
 * Whisper / Sevarog(BossEnemy)의 동작에는 영향이 없다.
 *  - 거리 기반 + 가중치 랜덤 공격 패턴 (Bite / RearSlam / DoubleStrike / Pounce / Taunt)
 *  - 측정된 타격 프레임에 맞춘 데미지 판정 (즉시 데미지 X)
 *  - 첫 감지 시 포효(Roar), 방향별 피격 모션, 사망 모션 2종 랜덤
 */
UCLASS()
class NIGHTMARERPG_API ATeuthisanEnemy : public AEnemyBase
{
    GENERATED_BODY()

public:
    ATeuthisanEnemy();

    virtual void Attack(AActor* Target) override;
    virtual bool CanAttackAtDistance(float Distance) const override;
    virtual bool IsAttackInProgress() const override;

    UFUNCTION(BlueprintPure, Category = "Teuthisan")
    FName GetCurrentPatternName() const;

protected:
    virtual void OnAggroAcquired() override;
    virtual void PlayHitReaction(const FVector& ShotDirection) override;
    virtual void Die(const FVector& ShotDirection = FVector::ZeroVector) override;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Teuthisan|Attack")
    TArray<FTeuthisanAttackPattern> AttackPatterns;

    // 공격이 끝난 뒤 다음 행동까지의 숨 고르기 (초)
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Teuthisan|Attack")
    float PostAttackRecovery = 0.25f;

    // 도약 시 대상 앞에서 멈출 거리
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Teuthisan|Attack")
    float LungeStopDistance = 95.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Teuthisan|Aggro")
    TObjectPtr<UAnimMontage> RoarMontage;

    // 감지를 잃었다가 다시 얻었을 때 포효를 반복하기까지 최소 간격
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Teuthisan|Aggro")
    float RoarCooldown = 12.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Teuthisan|Hit React")
    TObjectPtr<UAnimMontage> HitFrontMontage;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Teuthisan|Hit React")
    TObjectPtr<UAnimMontage> HitBackMontage;

    // 왼쪽에서 맞음 (오른쪽으로 젖혀짐)
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Teuthisan|Hit React")
    TObjectPtr<UAnimMontage> HitLeftMontage;

    // 오른쪽에서 맞음 (왼쪽으로 젖혀짐)
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Teuthisan|Hit React")
    TObjectPtr<UAnimMontage> HitRightMontage;

    // 비어 있지 않으면 사망 시 이 중 하나를 DeathMontage로 사용
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Teuthisan|Death")
    TArray<TObjectPtr<UAnimMontage>> DeathMontageVariants;

private:
    int32 ChoosePattern(float Distance) const;
    bool IsPatternReady(int32 Index, float Distance) const;
    void StartStep(int32 StepIndex);
    void ExecuteStepHit();
    void ExecuteLunge();
    void AdvanceStep();
    void FinishAttack();
    void CancelAttack();
    void FaceTarget();
    float MontageDuration(const UAnimMontage* Montage, float PlayRate) const;

    TWeakObjectPtr<AActor> CurrentTarget;
    int32 ActivePattern = INDEX_NONE;
    int32 ActiveStep = INDEX_NONE;
    int32 LastPattern = INDEX_NONE;
    TArray<float> PatternLastUsedTime;
    float BusyUntil = -1.f;
    float LastRoarTime = -1000.f;

    FTimerHandle StepHitTimer;
    FTimerHandle LungeTimer;
    FTimerHandle AimTimer;
    FTimerHandle NextStepTimer;
};
