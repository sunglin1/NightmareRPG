#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BossTelegraphZone.generated.h"

class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UParticleSystem;
class USoundBase;
class UCameraShakeBase;

/**
 * 보스 장판 공격 경고 영역.
 * 바닥에 빨간 외곽 링 + 안쪽 원(점점 커지고 밝아짐)을 TelegraphDuration 동안 보여준 뒤
 * 폭발하여 반경 안의 플레이어에게 데미지를 주고 스스로 제거된다.
 * BP_BossTelegraphZone이 이 클래스를 상속해 이펙트/사운드/수치를 조정한다.
 */
UCLASS(Blueprintable)
class NIGHTMARERPG_API ABossTelegraphZone : public AActor
{
	GENERATED_BODY()

public:
	ABossTelegraphZone();

	virtual void Tick(float DeltaTime) override;

	// 경고 반경 (cm)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Telegraph", meta = (ExposeOnSpawn = "true", ClampMin = "10"))
	float Radius = 220.f;

	// 경고 표시 후 폭발까지 시간 (초)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Telegraph", meta = (ExposeOnSpawn = "true", ClampMin = "0.1"))
	float TelegraphDuration = 1.3f;

	// 폭발 시 반경 안의 플레이어에게 주는 데미지
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Telegraph", meta = (ExposeOnSpawn = "true", ClampMin = "0"))
	float Damage = 22.f;

	// 스폰 위치에서 바닥을 찾아 붙일지 여부
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Telegraph")
	bool bSnapToFloor = true;

	// 경고 장판 색
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Telegraph|Visual")
	FLinearColor TelegraphColor = FLinearColor(1.f, 0.02f, 0.f, 1.f);

	// 반투명 발광 원형 마스크 머티리얼 (파라미터: Color, Glow, Opacity, InnerRadius)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Telegraph|Visual")
	TObjectPtr<UMaterialInterface> TelegraphMaterial;

	// 외곽 링 두께 (반경 대비 비율, 0~1)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Telegraph|Visual", meta = (ClampMin = "0.01", ClampMax = "0.5"))
	float RingThickness = 0.07f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Telegraph|Impact")
	TObjectPtr<UParticleSystem> ImpactParticle;

	// 파티클 크기 = Radius / ImpactParticleBaseRadius
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Telegraph|Impact", meta = (ClampMin = "1"))
	float ImpactParticleBaseRadius = 250.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Telegraph|Impact")
	TObjectPtr<USoundBase> ImpactSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Telegraph|Impact")
	TSubclassOf<UCameraShakeBase> ImpactCameraShake;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Telegraph|Impact", meta = (ClampMin = "0"))
	float ImpactShakeScale = 0.5f;

	// 폭발 높이 판정 (플레이어가 점프로 피할 수 없게 넉넉하게)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Telegraph|Impact", meta = (ClampMin = "0"))
	float HitHeight = 250.f;

	// 폭발 시 블루프린트 추가 연출용
	UFUNCTION(BlueprintImplementableEvent, Category = "Telegraph")
	void OnDetonated(bool bHitPlayer);

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> RingMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> FillMesh;

private:
	void Detonate();
	void SetupMesh(UStaticMeshComponent* Mesh, TObjectPtr<UMaterialInstanceDynamic>& OutMID, float InnerRadius, float SortPriority);

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> RingMID;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> FillMID;

	float Elapsed = 0.f;
	bool bDetonated = false;
};
