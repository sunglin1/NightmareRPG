
#pragma once

#include "CoreMinimal.h"
#include "EnemyBase.h"
#include "BossEnemy.generated.h"

class UAnimMontage;
class UAnimSequenceBase;
class ABossTelegraphZone;
class UStaticMeshComponent;
class UPointLightComponent;
class UAudioComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class USoundBase;
class UCameraShakeBase;

// 보스가 실행 중인 특수 행동 (None이 아니면 AI 이동/공격과 장판 패턴이 멈춤)
UENUM(BlueprintType)
enum class EBossAction : uint8
{
    None,
    RushWindup,
    Rushing,
    Stunned,
    ShockwaveCharge
};

UCLASS()
class NIGHTMARERPG_API ABossEnemy : public AEnemyBase
{
    GENERATED_BODY()

public:
    ABossEnemy();

    virtual void Attack(AActor* Target) override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsAttackInProgress() const override { return CurrentAction != EBossAction::None; }

    UFUNCTION(BlueprintPure, Category = "Boss Combat")
    EBossAction GetCurrentAction() const { return CurrentAction; }

    UFUNCTION(BlueprintPure, Category = "Boss Combat")
    bool IsStunned() const { return CurrentAction == EBossAction::Stunned; }

    virtual float TakeDamage(
        float DamageAmount,
        const FDamageEvent& DamageEvent,
        AController* EventInstigator,
        AActor* DamageCauser
    ) override;

    // 방어 또는 회피 성공 시 호출
    UFUNCTION(BlueprintCallable, Category = "Boss Daydream")
    void AddLucidityStack();

    UFUNCTION(BlueprintPure, Category = "Boss Daydream")
    bool IsDaydreamActive() const
    {
        return bIsDaydreamPhase;
    }

    UFUNCTION(BlueprintPure, Category = "Boss Daydream")
    bool IsPlayerAwakened() const
    {
        return bIsPlayerAwakened;
    }

    // 감지 거리와 관계없이 즉시 플레이어 추적 시작 (아레나 문이 닫힐 때 등)
    UFUNCTION(BlueprintCallable, Category = "Boss Combat")
    void ForceAggro();

protected:
    virtual void BeginPlay() override;
    virtual void Die(const FVector& ShotDirection = FVector::ZeroVector) override;

    // ===== 컴포넌트: 돌진 경로 경고 / 충격파 붉은 발광 =====
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<UStaticMeshComponent> RushLaneRing;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<UStaticMeshComponent> RushLaneFill;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<UPointLightComponent> ChargeLight;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph")
    TObjectPtr<UMaterialInterface> TelegraphMaterial;

    // 공용: 기둥 충돌 / 슬롯 애니메이션
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Combat")
    FName PatternSlotName = TEXT("DefaultSlot");

    // ===== Phantom Rush (돌진) =====
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss Rush")
    bool bEnablePhantomRush = true;

    // 빨간 돌진 경로 경고 시간
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush", meta = (ClampMin = "0.1"))
    float RushWindupTime = 0.9f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush")
    float RushSpeed = 2000.f;

    // 이 거리 범위에 플레이어가 있을 때만 돌진
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush")
    float RushMinDistance = 500.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush")
    float RushMaxDistance = 2200.f;

    // 플레이어 위치를 지나 더 달려가는 거리 (기둥 뒤에 숨으면 기둥에 박도록)
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush")
    float RushOvershoot = 500.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush")
    float RushLaneWidth = 260.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush")
    float RushCooldownMin = 8.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush")
    float RushCooldownMax = 11.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush")
    float RushDamage = 30.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush")
    float RushKnockback = 900.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush")
    TObjectPtr<UAnimSequenceBase> RushWindupAnim;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush")
    TObjectPtr<USoundBase> RushLaunchSound;

    // 기둥/벽 충돌
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush|Crash")
    float CrashStunDuration = 2.5f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush|Crash")
    TObjectPtr<UAnimSequenceBase> StunStartAnim;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush|Crash")
    TObjectPtr<UAnimSequenceBase> StunLoopAnim;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush|Crash")
    TObjectPtr<UAnimSequenceBase> StunEndAnim;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush|Crash")
    TObjectPtr<USoundBase> CrashImpactSound;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush|Crash")
    TObjectPtr<USoundBase> CrashPainSound;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush|Crash")
    TSubclassOf<UCameraShakeBase> CrashCameraShake;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Rush|Crash")
    float CrashShakeScale = 1.2f;

    // ===== 시야 차단 충격파 (기둥 엄폐) =====
    // 이 HP 비율 이하로 처음 내려갈 때마다 1회씩 발동
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Shockwave")
    TArray<float> ShockwaveHPThresholds = { 0.65f, 0.30f };

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Shockwave")
    float ShockwaveChargeTime = 2.5f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Shockwave")
    float ShockwaveDamage = 35.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Shockwave")
    float ShockwaveKnockback = 1100.f;

    // 충전 중 보스 주변에 표시되는 붉은 원 (시각 연출 전용, 데미지 없음)
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Shockwave")
    float ShockwaveVisualRadius = 650.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Shockwave")
    float ChargeLightMaxIntensity = 3000.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Shockwave")
    TObjectPtr<UAnimSequenceBase> ShockwaveChargeAnim;

    // 충전 중 피치가 올라가는 경고음 (루프 사운드 권장)
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Shockwave")
    TObjectPtr<USoundBase> ShockwaveChargeSound;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Shockwave")
    TObjectPtr<USoundBase> ShockwaveVoiceSound;

    // ===== 빨간 장판(텔레그래프) 패턴 =====

    // 스폰할 경고 장판 클래스 (BP_BossTelegraphZone 지정 권장, 비어 있으면 C++ 기본 클래스)
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph")
    TSubclassOf<ABossTelegraphZone> TelegraphZoneClass;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss Telegraph")
    bool bEnableTelegraphPatterns = true;

    // 패턴 C 장판을 흩뿌릴 아레나 중심 (비어 있으면 보스 스폰 위치)
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Boss Telegraph")
    TObjectPtr<AActor> ArenaCenterActor;

    // --- 패턴 A: 플레이어 위치 원형 장판 ---
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|A Targeted Circles")
    TObjectPtr<UAnimMontage> CircleCastMontage;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|A Targeted Circles", meta = (ClampMin = "0.5"))
    float CircleIntervalMin = 4.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|A Targeted Circles", meta = (ClampMin = "0.5"))
    float CircleIntervalMax = 5.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|A Targeted Circles")
    float CircleRadius = 220.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|A Targeted Circles")
    float CircleTelegraphDuration = 1.3f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|A Targeted Circles")
    float CircleDamage = 22.f;

    // 플레이어 이동 방향으로 이만큼(초) 앞을 예측해 배치
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|A Targeted Circles", meta = (ClampMin = "0"))
    float CirclePredictionTime = 0.35f;

    // 2페이즈 연속 장판 개수 / 간격
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|A Targeted Circles", meta = (ClampMin = "1"))
    int32 CirclePhase2Count = 3;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|A Targeted Circles", meta = (ClampMin = "0.05"))
    float CirclePhase2Spacing = 0.45f;

    // --- 패턴 B: 근접 유지 시 보스 중심 노바 ---
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|B Close Nova")
    TObjectPtr<UAnimMontage> NovaMontage;

    // 이 거리 안에 플레이어가 머무는 시간을 잰다
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|B Close Nova")
    float NovaTriggerDistance = 350.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|B Close Nova")
    float NovaHugTime = 3.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|B Close Nova")
    float NovaRadius = 420.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|B Close Nova")
    float NovaTelegraphDuration = 1.4f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|B Close Nova")
    float NovaDamage = 25.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|B Close Nova")
    float NovaCooldown = 6.f;

    // --- 패턴 C: 2페이즈 다중 장판 ---
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|C Phase2 Barrage")
    float BarrageInterval = 7.f;

    // 2페이즈 시작 연출(포효) 후 첫 발동까지
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|C Phase2 Barrage")
    float BarrageFirstDelay = 3.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|C Phase2 Barrage", meta = (ClampMin = "1"))
    int32 BarrageMinCount = 3;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|C Phase2 Barrage", meta = (ClampMin = "1"))
    int32 BarrageMaxCount = 4;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|C Phase2 Barrage")
    float BarrageRadius = 250.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|C Phase2 Barrage")
    float BarrageTelegraphDuration = 1.5f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|C Phase2 Barrage")
    float BarrageDamage = 20.f;

    // 아레나 중심에서 이 반경 안에 흩뿌림
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|C Phase2 Barrage")
    float BarrageSpreadRadius = 1100.f;

    // 장판끼리 최소 간격 (사이에 안전 지대가 생기도록)
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Telegraph|C Phase2 Barrage")
    float BarrageMinSeparation = 560.f;

    // 플레이어가 이 액터(예: BossArena_EncounterTrigger)에 겹치면 AggroDelay 후 ForceAggro
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Boss Combat")
    TObjectPtr<AActor> AggroTriggerActor;

    // 트리거 진입 후 추적 시작까지 대기 (기본: 아레나 문 닫힘 시간 1.2초)
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss Combat", meta = (ClampMin = "0"))
    float AggroDelay = 1.2f;

    // 백일몽 중 자각 스택이 자동으로 1씩 오르는 간격 (MaxLucidityStacks 도달 시 백일몽 종료)
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Daydream", meta = (ClampMin = "1"))
    float LucidityStackInterval = 30.f;

    // 특수 공격
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Combat")
    TObjectPtr<UAnimMontage> SpecialAttackMontage;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Combat")
    float SpecialAttackDamage = 60.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Combat")
    float SpecialAttackCooldown = 10.f;

    // 백일몽
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss Daydream")
    bool bIsDaydreamPhase = false;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Daydream")
    float DaydreamHPThreshold = 0.5f;

    // 자각 스택
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss Daydream")
    int32 LucidityStacks = 0;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss Daydream")
    int32 MaxLucidityStacks = 3;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss Daydream")
    bool bIsPlayerAwakened = false;

    // 백일몽 시작 이벤트
    UFUNCTION(BlueprintImplementableEvent, Category = "Boss Daydream")
    void OnDaydreamStarted();

    // 스택 변경 이벤트
    UFUNCTION(BlueprintImplementableEvent, Category = "Boss Daydream")
    void OnLucidityStackChanged(int32 NewStacks);

    // 3스택 달성 이벤트
    UFUNCTION(BlueprintImplementableEvent, Category = "Boss Daydream")
    void OnPlayerAwakened();

	// 백일몽 종료 이벤트
	UFUNCTION(BlueprintImplementableEvent, Category = "Boss Daydream")
	void OnDaydreamEnded();


private:
    float LastSpecialAttackTime = 0.f;
    bool bHasTriggeredDaydream = false;

    void SpecialAttack(AActor* Target);
    void StartDaydreamPhase();

	FTimerHandle LucidityTimerHandle;

	void GainTimedLucidityStack();

	void EndDaydreamPhase();

    UFUNCTION()
    void OnAggroTriggerBeginOverlap(AActor* OverlappedActor, AActor* OtherActor);

    // ----- 장판 패턴 내부 -----
    void UpdateTelegraphPatterns();
    void CastTargetedCircles(bool bPhase2);
    void SpawnNextSequencedCircle();
    void SpawnCircleAtPlayer();
    void CastNova();
    void CastBarrage();
    void PlayPatternMontage(UAnimMontage* Montage);
    void ClearTelegraphs();
    ABossTelegraphZone* SpawnTelegraph(const FVector& Location, float InRadius, float Duration, float InDamage);
    bool FindFloorPoint(const FVector& Around, FVector& OutPoint) const;

    FTimerHandle TelegraphUpdateHandle;

    // ----- Phantom Rush / 기절 / 충격파 내부 -----
    void StartPhantomRush();
    void LaunchPhantomRush();
    void TickRush(float DeltaTime);
    void EndRush();
    void CrashIntoObstacle(const FHitResult& Hit);
    void EndStun();
    void StartShockwave();
    void DetonateShockwave();
    void SetRushLaneVisible(bool bVisible);
    void UpdateRushLane(float Length, float FillAlpha);
    void FacePlayer(float DeltaTime, float InterpSpeed);
    void PlaySlotAnim(UAnimSequenceBase* Anim, float Duration, float PlayRate = 1.f);
    void StopPatternAudioAndGlow();
    void CheckShockwaveThresholds();

    UPROPERTY(Transient)
    EBossAction CurrentAction = EBossAction::None;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> LaneRingMID;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> LaneFillMID;

    UPROPERTY(Transient)
    TObjectPtr<UAudioComponent> ChargeAudio;

    FTimerHandle ActionTimerHandle;
    float ActionElapsed = 0.f;
    float NextRushTime = 0.f;
    FVector RushDirection = FVector::ForwardVector;
    float RushRemaining = 0.f;
    float RushLaneLength = 1000.f;
    int32 PendingShockwaves = 0;
    TArray<bool> ShockwaveThresholdsFired;
    FTimerHandle CircleSequenceHandle;

    TArray<TWeakObjectPtr<ABossTelegraphZone>> ActiveTelegraphs;

    FVector SpawnLocation = FVector::ZeroVector;
    bool bTelegraphEngaged = false;
    bool bBarrageStarted = false;
    int32 CirclesRemaining = 0;
    float NextCircleTime = 0.f;
    float NextNovaTime = 0.f;
    float NextBarrageTime = 0.f;
    float HugTime = 0.f;

    FTimerHandle AggroTimerHandle;
};
