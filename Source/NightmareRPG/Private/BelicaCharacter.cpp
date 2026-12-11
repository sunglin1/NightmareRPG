#include "BelicaCharacter.h"
#include "AmmoPickup.h"
#include "EnemyBase.h"
#include "BossEnemy.h"
#include "CombatCheckpointVolume.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/DamageType.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "Blueprint/UserWidget.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Camera/CameraShakeBase.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"
#include "Animation/AnimInstance.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"
#include "Components/CapsuleComponent.h"

// 디버그 보스 워프용 가상 체크포인트 이름 (레벨 재시작 URL 옵션으로 전달)
static const TCHAR* DebugBossWarpCheckpointName = TEXT("DebugBossWarp");

ABelicaCharacter::ABelicaCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->MaxWalkSpeed = 330.0f;
	GetCharacterMovement()->NavAgentProps.bCanCrouch = true;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->SetRelativeLocation(FVector(0.0f, 0.0f, 65.0f));
	CameraBoom->TargetArmLength = 180.0f;
	CameraBoom->SocketOffset = FVector(0.0f, 45.0f, 10.0f);
	CameraBoom->bUsePawnControlRotation = true;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->FieldOfView = 75.0f;
	FollowCamera->bUsePawnControlRotation = false;

	LaserDot = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LaserDot"));
	LaserDot->SetupAttachment(RootComponent);
	LaserDot->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LaserDot->SetVisibility(false);

	// 기본 카메라 흔들림 (BP 디테일 패널에서 교체 가능)
	static ConstructorHelpers::FClassFinder<UCameraShakeBase> EnemyHitShakeClass(
		TEXT("/Game/_Reference/Variant_Combat/Blueprints/BP_CameraShake_Hit_Enemy"));
	if (EnemyHitShakeClass.Succeeded())
	{
		EnemyHitCameraShake = EnemyHitShakeClass.Class;
	}
	static ConstructorHelpers::FClassFinder<UCameraShakeBase> PlayerHurtShakeClass(
		TEXT("/Game/_Reference/Variant_Combat/Blueprints/BP_CameraShake_Hit_Player"));
	if (PlayerHurtShakeClass.Succeeded())
	{
		PlayerHurtCameraShake = PlayerHurtShakeClass.Class;
	}
}

void ABelicaCharacter::BeginPlay()
{
	Super::BeginPlay();

	/// 0. 카메라 컴포넌트 참조 및 3인칭 시점 위치/부착 복구
	if (!CameraBoom)
	{
		CameraBoom = FindComponentByClass<USpringArmComponent>();
		if (!CameraBoom)
		{
			CameraBoom = NewObject<USpringArmComponent>(this, TEXT("CameraBoom_Runtime"));
			CameraBoom->SetupAttachment(RootComponent);
			CameraBoom->RegisterComponent();
		}
	}
	if (CameraBoom)
	{
		CameraBoom->SetRelativeLocation(FVector(0.0f, 0.0f, 65.0f));
		CameraBoom->TargetArmLength = 180.0f;
		CameraBoom->SocketOffset = FVector(0.0f, 45.0f, 10.0f);
		CameraBoom->bUsePawnControlRotation = true;
	}

	if (!FollowCamera)
	{
		FollowCamera = FindComponentByClass<UCameraComponent>();
		if (!FollowCamera)
		{
			FollowCamera = NewObject<UCameraComponent>(this, TEXT("FollowCamera_Runtime"));
			FollowCamera->RegisterComponent();
		}
	}
	if (FollowCamera && CameraBoom)
	{
		FollowCamera->AttachToComponent(CameraBoom, FAttachmentTransformRules::SnapToTargetNotIncludingScale, USpringArmComponent::SocketName);
		FollowCamera->FieldOfView = 75.0f;
		FollowCamera->bUsePawnControlRotation = false;
	}
	if (!LaserDot)
	{
		LaserDot = Cast<UStaticMeshComponent>(GetDefaultSubobjectByName(TEXT("LaserDot")));
	}

	// 0-1. 체력 초기화
	CurrentHealth = MaxHealth;
	bIsPlayerDead = false;

	// 0-2. 체크포인트에서 재시작한 경우 위치/탄약 복원
	RestoreFromCheckpointOption();

	// 1. HUD 생성 및 뷰포트 추가
	if (HUDWidgetClass)
	{
		PlayerHUDWidget = CreateWidget<UUserWidget>(GetWorld(), HUDWidgetClass);
		if (PlayerHUDWidget)
		{
			PlayerHUDWidget->AddToViewport();
			// HUD 생성 전에 설정된 목표가 있으면 반영
			ApplyObjectiveToHUD();
			// 체력바 초기값 / 피격 비네트 숨김
			UpdateHealthBar();
			SetDamageVignetteAlpha(0.0f);
		}
	}

	// 2. Enhanced Input Mapping Context 등록
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		// 카메라 상하 회전 범위 제한 (바이오하자드식 숄더뷰)
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->ViewPitchMin = CameraPitchMin;
			PC->PlayerCameraManager->ViewPitchMax = CameraPitchMax;
		}

		if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
			ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			if (DefaultMappingContext)
			{
				Subsystem->AddMappingContext(DefaultMappingContext, 0);
			}
		}
	}

	// 3. 1초마다 스태미나 회복 타이머
	GetWorldTimerManager().SetTimer(
		StaminaRecoverTimerHandle, this, &ABelicaCharacter::RecoverStamina, 1.0f, true);
}

void ABelicaCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// 1. 조준(ADS) 시 카메라 FOV(75 <-> 60) 및 암 길이(180 <-> 100) 부드럽게 보간
	if (FollowCamera && CameraBoom)
	{
		const float TargetFOV = vIsAiming ? 60.0f : 75.0f;
		const float TargetArm = vIsAiming ? 100.0f : 180.0f;
		FollowCamera->SetFieldOfView(FMath::FInterpTo(FollowCamera->FieldOfView, TargetFOV, DeltaTime, 12.0f));
		CameraBoom->TargetArmLength = FMath::FInterpTo(CameraBoom->TargetArmLength, TargetArm, DeltaTime, 12.0f);
	}

	// 1-1. 앉기/일어서기 시 SpringArm Z 오프셋 부드럽게 보간 (카메라 순간이동 방지)
	if (CameraBoom)
	{
		FVector Loc = CameraBoom->GetRelativeLocation();
		Loc.Z = FMath::FInterpTo(Loc.Z, BoomBaseZ, DeltaTime, BoomZInterpSpeed);
		CameraBoom->SetRelativeLocation(Loc);
	}

	// 1-2. 시선 처리: 마우스로 돌린 카메라 방향을 캐릭터 머리가 따라봄
	if (Controller)
	{
		const FRotator Delta = (Controller->GetControlRotation() - GetActorRotation()).GetNormalized();

		float TargetYaw = Delta.Yaw;
		float TargetPitch = Delta.Pitch;

		// 카메라가 캐릭터 뒤쪽을 보면 고개를 무리하게 꺾지 않고 정면으로 복귀
		if (FMath::Abs(TargetYaw) > LookBehindThreshold)
		{
			TargetYaw = 0.0f;
			TargetPitch = 0.0f;
		}

		TargetYaw = FMath::Clamp(TargetYaw, -MaxLookYaw, MaxLookYaw);
		TargetPitch = FMath::Clamp(TargetPitch, -MaxLookPitch, MaxLookPitch);

		AimYaw = FMath::FInterpTo(AimYaw, TargetYaw, DeltaTime, LookInterpSpeed);
		AimPitch = FMath::FInterpTo(AimPitch, TargetPitch, DeltaTime, LookInterpSpeed);
	}

	// 2. 조준 중일 때 사격과 동일한 카메라 조준선 트레이스로 레이저 도트 위치 갱신
	//    (총구 소켓 기준 평행 트레이스는 숄더 오프셋만큼 실제 탄착점과 어긋났음)
	if (vIsAiming && FollowCamera && LaserDot)
	{
		FHitResult HitResult;
		FVector AimDir;
		const bool bHit = TraceAim(WeaponRange, HitResult, AimDir);
		LaserDot->SetVisibility(bHit);
		if (bHit)
		{
			LaserDot->SetWorldLocation(HitResult.ImpactPoint);
		}
	}

	// 2-1. 적중 피드백 (히트마커 펄스 / 크로스헤어 색 복구)
	UpdateHitFeedback(DeltaTime);

	// 2-2. 피격 시 화면 가장자리 빨간 비네트 페이드아웃
	UpdateDamageVignette(DeltaTime);

	// 3. 질주 중 스태미나 소모 — 무한 질주를 위해 비활성화 (기존: 초당 20 소모, 부족 시 StopSprint)
}

void ABelicaCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	// 캡슐 중심이 내려간 만큼 상대 Z를 올려 월드 높이를 유지 -> Tick에서 서서히 보간
	if (CameraBoom)
	{
		CameraBoom->AddRelativeLocation(FVector(0.0f, 0.0f, HalfHeightAdjust));
	}
}

void ABelicaCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	if (CameraBoom)
	{
		CameraBoom->AddRelativeLocation(FVector(0.0f, 0.0f, -HalfHeightAdjust));
	}
}

void ABelicaCharacter::NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
	bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit)
{
	Super::NotifyHit(MyComp, Other, OtherComp, bSelfMoved, HitLocation, HitNormal, NormalImpulse, Hit);
	TryApplyEnemyContactDamage(Other);
}

void ABelicaCharacter::NotifyActorBeginOverlap(AActor* OtherActor)
{
	Super::NotifyActorBeginOverlap(OtherActor);
	TryApplyEnemyContactDamage(OtherActor);
}

void ABelicaCharacter::TryApplyEnemyContactDamage(AActor* Other)
{
	if (bIsPlayerDead)
	{
		return;
	}

	AEnemyBase* Enemy = Cast<AEnemyBase>(Other);
	if (!Enemy || Enemy->GetIsDead())
	{
		return;
	}

	// 보스는 몸 접촉 데미지 없음 — 실제 공격 스윙/특수 공격으로만 데미지
	if (Enemy->IsA<ABossEnemy>())
	{
		return;
	}

	// 쿨다운 중이면 데미지 이벤트 자체를 만들지 않음 (접촉 중에는 매 프레임 호출됨)
	if (GetWorld()->GetTimeSeconds() - LastDamageTime < DamageCooldown)
	{
		return;
	}

	const float Damage = Enemy->GetAttackDamage() > 0.0f ? Enemy->GetAttackDamage() : EnemyContactDamage;
	UGameplayStatics::ApplyDamage(this, Damage, Enemy->GetController(), Enemy, UDamageType::StaticClass());
}

float ABelicaCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	if (bIsPlayerDead || DamageAmount <= 0.0f)
	{
		return 0.0f;
	}

	// 1.2초 피격 쿨다운 (공격 + 접촉이 같은 프레임에 겹쳐도 한 번만 적용)
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastDamageTime < DamageCooldown)
	{
		return 0.0f;
	}

	DamageAmount = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (DamageAmount <= 0.0f)
	{
		return 0.0f;
	}

	LastDamageTime = Now;

	const float ActualDamage = FMath::Min(CurrentHealth, DamageAmount);
	CurrentHealth = FMath::Clamp(CurrentHealth - ActualDamage, 0.0f, MaxHealth);

	UE_LOG(LogTemp, Warning, TEXT("Belica Hit! HP: %.1f / %.1f"), CurrentHealth, MaxHealth);

	UpdateHealthBar();

	// 피격 연출: 화면 가장자리 빨간 비네트 + 카메라 흔들림 + 효과음
	DamageVignetteRemaining = FMath::Max(DamageVignetteDuration, 0.01f);
	SetDamageVignetteAlpha(1.0f);

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (PlayerHurtCameraShake)
		{
			PC->ClientStartCameraShake(PlayerHurtCameraShake, PlayerHurtShakeScale);
		}
	}
	if (PlayerHurtSound)
	{
		UGameplayStatics::PlaySound2D(this, PlayerHurtSound);
	}

	OnPlayerDamaged(ActualDamage, CurrentHealth);

	if (CurrentHealth <= 0.0f)
	{
		HandlePlayerDeath();
	}

	return ActualDamage;
}

void ABelicaCharacter::HandlePlayerDeath()
{
	if (bIsPlayerDead)
	{
		return;
	}
	bIsPlayerDead = true;

	UE_LOG(LogTemp, Warning, TEXT("Belica Died! Restarting level in %.1fs"), DeathRestartDelay);

	StopSprint();
	StopAim();
	bIsReloading = false;

	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->StopMovementImmediately();
		Move->DisableMovement();
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		DisableInput(PC);
	}

	// 사망 중에는 비네트를 유지
	DamageVignetteRemaining = 0.0f;
	SetDamageVignetteAlpha(0.85f);

	OnPlayerDied();

	GetWorldTimerManager().SetTimer(
		DeathRestartTimerHandle, this, &ABelicaCharacter::RestartCurrentLevel,
		FMath::Max(DeathRestartDelay, 0.01f), false);
}

void ABelicaCharacter::RestartCurrentLevel()
{
	// 현재 레벨(LV_2) 다시 로드. PIE 접두사(UEDPIE_0_)는 제거된 이름 사용
	const FString LevelName = UGameplayStatics::GetCurrentLevelName(this, /*bRemovePrefixString=*/true);

	// 체크포인트를 지났으면 URL 옵션으로 전달 → 새 레벨의 BeginPlay에서 복원
	FString Options;
	if (!CheckpointName.IsEmpty())
	{
		Options = FString::Printf(TEXT("Checkpoint=%s?CpAmmo=%d?CpReserve=%d"),
			*CheckpointName, CheckpointAmmo, CheckpointReserve);
	}
	UGameplayStatics::OpenLevel(this, FName(*LevelName), true, Options);
}

void ABelicaCharacter::SetCheckpoint(AActor* CheckpointActor)
{
	if (!CheckpointActor || bIsPlayerDead)
	{
		return;
	}

	const bool bNewCheckpoint = CheckpointName != CheckpointActor->GetName();
	CheckpointName = CheckpointActor->GetName();
	CheckpointAmmo = CurrentAmmo;
	CheckpointReserve = ReserveAmmo;

	if (bNewCheckpoint)
	{
		UE_LOG(LogTemp, Log, TEXT("Checkpoint reached: %s (Ammo %d / Reserve %d)"),
			*CheckpointName, CheckpointAmmo, CheckpointReserve);
	}
}

void ABelicaCharacter::RestoreFromCheckpointOption()
{
	UWorld* World = GetWorld();
	AGameModeBase* GameMode = World ? World->GetAuthGameMode() : nullptr;
	if (!GameMode)
	{
		return;
	}

	const FString& Options = GameMode->OptionsString;
	const FString SavedName = UGameplayStatics::ParseOption(Options, TEXT("Checkpoint"));
	if (SavedName.IsEmpty())
	{
		return;
	}

	// 디버그 B키 워프 후 사망 → 같은 보스 아레나 앞 지점에서 체력/탄약 보충 후 재시작
	if (SavedName == DebugBossWarpCheckpointName)
	{
		// 컨트롤러 빙의 이후 회전까지 맞도록 다음 틱에 워프
		TWeakObjectPtr<ABelicaCharacter> WeakThis(this);
		GetWorldTimerManager().SetTimerForNextTick([WeakThis]()
		{
			if (WeakThis.IsValid())
			{
				WeakThis->DebugWarpToBossArena();
			}
		});
		return;
	}

	ACombatCheckpointVolume* Checkpoint = nullptr;
	for (TActorIterator<ACombatCheckpointVolume> It(World); It; ++It)
	{
		if (It->GetName() == SavedName)
		{
			Checkpoint = *It;
			break;
		}
	}
	if (!Checkpoint)
	{
		UE_LOG(LogTemp, Warning, TEXT("Checkpoint '%s' not found in level. Starting from level start."), *SavedName);
		return;
	}

	CurrentAmmo = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("CpAmmo"), CurrentAmmo), 0, MaxAmmo);
	ReserveAmmo = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("CpReserve"), ReserveAmmo), 0, MaxReserveAmmo);

	const FTransform Spawn = Checkpoint->GetPlayerSpawnTransform();
	SetActorLocationAndRotation(Spawn.GetLocation(), Spawn.Rotator(), false, nullptr, ETeleportType::TeleportPhysics);

	// 컨트롤러 빙의가 BeginPlay 이후일 수 있으므로 다음 틱에 카메라 방향도 맞춤
	const FRotator SpawnRotation = Spawn.Rotator();
	TWeakObjectPtr<ABelicaCharacter> WeakThis(this);
	GetWorldTimerManager().SetTimerForNextTick([WeakThis, SpawnRotation]()
	{
		if (WeakThis.IsValid() && WeakThis->Controller)
		{
			WeakThis->Controller->SetControlRotation(SpawnRotation);
		}
	});

	Checkpoint->HandlePlayerRestored();
	SetCheckpoint(Checkpoint);

	UE_LOG(LogTemp, Log, TEXT("Restarted at checkpoint %s (Ammo %d / Reserve %d)"), *SavedName, CurrentAmmo, ReserveAmmo);
}

bool ABelicaCharacter::TraceAim(float Range, FHitResult& OutHit, FVector& OutAimDir) const
{
	if (!FollowCamera)
	{
		return false;
	}

	// 숄더뷰 카메라 기준 조준선. 카메라와 캐릭터 사이의 물체(뒤쪽 벽 등)에 맞지 않도록
	// 트레이스 시작점을 캐릭터 위치까지 앞으로 당김
	const FVector CamLoc = FollowCamera->GetComponentLocation();
	OutAimDir = FollowCamera->GetForwardVector();
	const float DistToCharacter = FMath::Max(FVector::DotProduct(GetActorLocation() - CamLoc, OutAimDir), 0.0f);
	const FVector Start = CamLoc + OutAimDir * DistToCharacter;
	const FVector End = CamLoc + OutAimDir * Range;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BelicaAim), /*bTraceComplex=*/false, this);
	return GetWorld()->LineTraceSingleByChannel(OutHit, Start, End, ECC_Visibility, Params);
}

void ABelicaCharacter::UpdateHealthBar()
{
	if (!PlayerHUDWidget)
	{
		return;
	}
	// 좌상단 빨간 체력바(HP_Bar)만 표시/갱신
	if (UProgressBar* HPBar = Cast<UProgressBar>(PlayerHUDWidget->GetWidgetFromName(TEXT("HP_Bar"))))
	{
		HPBar->SetVisibility(ESlateVisibility::Visible);
		HPBar->SetPercent(GetHealthPercent());
	}
	if (UWidget* AmmoText = PlayerHUDWidget->GetWidgetFromName(TEXT("Text_Ammo")))
	{
		AmmoText->SetVisibility(ESlateVisibility::Visible);
	}
	// 좌하단 바(HealthBar) / 목표 패널 / 조작 안내는 항상 숨김
	static const TCHAR* HiddenWidgets[] = { TEXT("HealthBar"), TEXT("Border_Objective"), TEXT("ControlsGuide") };
	for (const TCHAR* Name : HiddenWidgets)
	{
		if (UWidget* W = PlayerHUDWidget->GetWidgetFromName(Name))
		{
			W->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void ABelicaCharacter::SetDamageVignetteAlpha(float Alpha)
{
	if (!PlayerHUDWidget)
	{
		return;
	}
	if (UImage* Vignette = Cast<UImage>(PlayerHUDWidget->GetWidgetFromName(TEXT("DamageVignette"))))
	{
		Vignette->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, FMath::Clamp(Alpha, 0.0f, 1.0f)));
	}
}

void ABelicaCharacter::UpdateDamageVignette(float DeltaTime)
{
	if (bIsPlayerDead || DamageVignetteRemaining <= 0.0f)
	{
		return;
	}

	DamageVignetteRemaining = FMath::Max(DamageVignetteRemaining - DeltaTime, 0.0f);
	const float Alpha = DamageVignetteRemaining / FMath::Max(DamageVignetteDuration, 0.01f);
	// 처음엔 강하게, 끝으로 갈수록 빠르게 사라지도록
	SetDamageVignetteAlpha(Alpha * Alpha);
}

void ABelicaCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		if (MoveAction)
			EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ABelicaCharacter::Move);
		if (LookAction)
			EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &ABelicaCharacter::Look);
		if (JumpAction)
		{
			EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
			EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
		}
		if (CrouchAction)
			EnhancedInput->BindAction(CrouchAction, ETriggerEvent::Started, this, &ABelicaCharacter::ToggleCrouch);
		if (SprintAction)
		{
			EnhancedInput->BindAction(SprintAction, ETriggerEvent::Started, this, &ABelicaCharacter::StartSprint);
			EnhancedInput->BindAction(SprintAction, ETriggerEvent::Completed, this, &ABelicaCharacter::StopSprint);
		}
		if (AimAction)
		{
			EnhancedInput->BindAction(AimAction, ETriggerEvent::Started, this, &ABelicaCharacter::StartAim);
			EnhancedInput->BindAction(AimAction, ETriggerEvent::Completed, this, &ABelicaCharacter::StopAim);
		}
		if (FireAction)
			EnhancedInput->BindAction(FireAction, ETriggerEvent::Started, this, &ABelicaCharacter::Fire);
		if (InteractAction)
			EnhancedInput->BindAction(InteractAction, ETriggerEvent::Started, this, &ABelicaCharacter::Interact);
		if (ReloadAction)
			EnhancedInput->BindAction(ReloadAction, ETriggerEvent::Started, this, &ABelicaCharacter::Reload);
	}

#if !UE_BUILD_SHIPPING
	// 디버그: B키 → 보스 아레나 앞으로 워프 (입력 에셋 없이 키 직접 바인딩)
	PlayerInputComponent->BindKey(EKeys::B, IE_Pressed, this, &ABelicaCharacter::DebugWarpToBossArena);
#endif
}

void ABelicaCharacter::DebugWarpToBossArena()
{
	if (bIsPlayerDead)
	{
		return;
	}

	// 바닥 위로 캡슐 높이만큼 띄워 배치 (바닥 트레이스 실패 시 지정 좌표 그대로)
	FVector Location = DebugBossWarpLocation;
	const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.0f;
	FHitResult FloorHit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DebugBossWarpFloor), false, this);
	if (GetWorld()->LineTraceSingleByChannel(FloorHit, Location + FVector(0.0f, 0.0f, 200.0f),
		Location - FVector(0.0f, 0.0f, 1000.0f), ECC_Visibility, Params))
	{
		Location.Z = FloorHit.ImpactPoint.Z + HalfHeight + 2.0f;
	}

	const FRotator Facing(0.0f, DebugBossWarpYaw, 0.0f);
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->StopMovementImmediately();
	}
	SetActorLocationAndRotation(Location, Facing, false, nullptr, ETeleportType::TeleportPhysics);
	if (Controller)
	{
		Controller->SetControlRotation(Facing);
	}

	// 체력 / 탄약 보충
	CurrentHealth = MaxHealth;
	UpdateHealthBar();
	bIsReloading = false;
	CurrentAmmo = MaxAmmo;
	ReserveAmmo = FMath::Clamp(DebugBossWarpReserveAmmo, 0, MaxReserveAmmo);

	// 보스전에서 사망하면 이 지점에서 재시작 (RestoreFromCheckpointOption에서 처리)
	CheckpointName = DebugBossWarpCheckpointName;
	CheckpointAmmo = CurrentAmmo;
	CheckpointReserve = ReserveAmmo;

	UE_LOG(LogTemp, Log, TEXT("[Debug] Warped to boss arena (Ammo %d / Reserve %d)"), CurrentAmmo, ReserveAmmo);
}

void ABelicaCharacter::Move(const FInputActionValue& Value)
{
	const FVector2D MovementVector = Value.Get<FVector2D>();
	if (Controller)
	{
		const FRotator YawRotation(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
		const FVector ForwardDir = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
		const FVector RightDir = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		AddMovementInput(ForwardDir, MovementVector.Y);
		AddMovementInput(RightDir, MovementVector.X);
	}
}

void ABelicaCharacter::Look(const FInputActionValue& Value)
{
	const FVector2D LookAxis = Value.Get<FVector2D>();
	if (Controller)
	{
		AddControllerYawInput(LookAxis.X);
		AddControllerPitchInput(LookAxis.Y);
	}
}

void ABelicaCharacter::ToggleCrouch()
{
	if (bIsCrouched)
	{
		UnCrouch();
	}
	else
	{
		Crouch();
	}
}

void ABelicaCharacter::StartSprint()
{
	// 무한 질주: 시작 시 스태미나 비용(기존 10) 없이 항상 질주
	IsSprint = true;
	GetCharacterMovement()->MaxWalkSpeed = 500.0f;
}

void ABelicaCharacter::StopSprint()
{
	IsSprint = false;
	GetCharacterMovement()->MaxWalkSpeed = 330.0f;
}

void ABelicaCharacter::StartAim()
{
	vIsAiming = true;
	bUseControllerRotationYaw = true;
	GetCharacterMovement()->bOrientRotationToMovement = false;
}

void ABelicaCharacter::StopAim()
{
	vIsAiming = false;
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	if (LaserDot)
	{
		LaserDot->SetVisibility(false);
	}
}

void ABelicaCharacter::Fire()
{
	if (bIsReloading || CurrentAmmo <= 0 || !FollowCamera)
	{
		return;
	}

	// 비조준(힙파이어) 사격 시 캐릭터를 카메라 방향으로 즉시 회전 → 등 뒤로 쏘는 현상 방지
	if (!vIsAiming)
	{
		SetActorRotation(FRotator(0.0f, FollowCamera->GetForwardVector().Rotation().Yaw, 0.0f));
	}

	CurrentAmmo--;

	if (FireMontage)
	{
		PlayAnimMontage(FireMontage);
	}

	FHitResult HitResult;
	FVector AimDir;
	if (!TraceAim(WeaponRange, HitResult, AimDir))
	{
		return;
	}

	AActor* HitActor = HitResult.GetActor();
	if (!HitActor)
	{
		return;
	}

	// 적(AEnemyBase::TakeDamage)은 피격 위치/본 정보로 피격 리액션 및 헤드샷 판정
	const float Dealt = UGameplayStatics::ApplyPointDamage(
		HitActor, WeaponDamage, AimDir, HitResult, GetController(), this, UDamageType::StaticClass());

	// 적에게 실제로 데미지가 들어갔으면 HUD 적중 피드백 (크로스헤어 빨강 + 히트마커)
	if (AEnemyBase* Enemy = Cast<AEnemyBase>(HitActor))
	{
		if (Dealt > 0.0f)
		{
			const bool bKilled = Enemy->GetIsDead();
			TriggerHitFeedback(bKilled);
			OnEnemyHitConfirmed(Enemy, bKilled);
		}
	}

	// 적이 아닌 곳(벽/바닥)에 맞았을 때의 탄착 이펙트 (적 피격 이펙트는 EnemyBase에서 처리)
	if (!HitActor->IsA<AEnemyBase>() && WorldImpactEffect)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			this, WorldImpactEffect, HitResult.ImpactPoint, HitResult.ImpactNormal.Rotation());
	}
}

void ABelicaCharacter::Interact()
{
	if (!IsValid(OverlappingAmmo))
	{
		return;
	}

	// 예비 탄약이 가득 차 있으면 상자를 남겨둠
	if (ReserveAmmo >= MaxReserveAmmo)
	{
		return;
	}

	AActor* Target = OverlappingAmmo;
	if (AAmmoPickup* Pickup = Cast<AAmmoPickup>(Target))
	{
		// Collect 중 충돌 해제 → EndOverlap에서 겹쳐 있는 다른 픽업으로 대상이 넘어갈 수 있음
		// 일부만 획득해 상자가 남아 있으면(false) 대상을 유지해 다시 F로 주울 수 있게 함
		if (!Pickup->Collect(this))
		{
			return;
		}
	}
	else
	{
		// 레거시 BP 픽업 호환: AmmoAmount 변수를 리플렉션으로 읽음
		int32 PickupAmount = 30;
		if (FIntProperty* IntProp = FindFProperty<FIntProperty>(Target->GetClass(), TEXT("AmmoAmount")))
		{
			PickupAmount = IntProp->GetPropertyValue_InContainer(Target);
		}
		AddReserveAmmo(PickupAmount);
		Target->Destroy();
	}
	// 다른 픽업으로 넘어간 대상은 유지
	if (OverlappingAmmo == Target)
	{
		OverlappingAmmo = nullptr;
	}
}

void ABelicaCharacter::SetObjective(const FText& Title, const FText& Content)
{
	const bool bChanged = !bHasObjective || !ObjectiveTitle.EqualTo(Title) || !ObjectiveContent.EqualTo(Content);

	ObjectiveTitle = Title;
	ObjectiveContent = Content;
	bHasObjective = true;
	ApplyObjectiveToHUD();

	if (bChanged && ObjectiveUpdatedSound)
	{
		UGameplayStatics::PlaySound2D(this, ObjectiveUpdatedSound);
	}
}

void ABelicaCharacter::ApplyObjectiveToHUD()
{
	if (!bHasObjective || !PlayerHUDWidget)
	{
		return;
	}

	if (UTextBlock* TitleText = Cast<UTextBlock>(PlayerHUDWidget->GetWidgetFromName(TEXT("Text_ObjectiveTitle"))))
	{
		TitleText->SetText(ObjectiveTitle);
	}
	if (UTextBlock* ContentText = Cast<UTextBlock>(PlayerHUDWidget->GetWidgetFromName(TEXT("Text_ObjectiveContent"))))
	{
		ContentText->SetText(ObjectiveContent);
	}
	if (UWidget* Border = PlayerHUDWidget->GetWidgetFromName(TEXT("Border_Objective")))
	{
		// 목표 패널은 게임플레이 중 항상 숨김 (HP_Bar / Crosshair / HitMarker / DamageVignette만 표시)
		Border->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ABelicaCharacter::SetCrosshairColor(const FLinearColor& Color)
{
	if (!PlayerHUDWidget)
	{
		return;
	}
	if (UPanelWidget* Crosshair = Cast<UPanelWidget>(PlayerHUDWidget->GetWidgetFromName(TEXT("Crosshair"))))
	{
		for (int32 i = 0; i < Crosshair->GetChildrenCount(); ++i)
		{
			if (UImage* Img = Cast<UImage>(Crosshair->GetChildAt(i)))
			{
				Img->SetColorAndOpacity(Color);
			}
		}
	}
}

void ABelicaCharacter::SetCrosshairScale(float Scale)
{
	if (!PlayerHUDWidget)
	{
		return;
	}
	if (UWidget* Crosshair = PlayerHUDWidget->GetWidgetFromName(TEXT("Crosshair")))
	{
		Crosshair->SetRenderScale(FVector2D(Scale, Scale));
	}
}

void ABelicaCharacter::TriggerHitFeedback(bool bKilled)
{
	HitFeedbackRemaining = FMath::Max(HitMarkerDuration, 0.01f);
	SetCrosshairColor(CrosshairHitColor);
	SetCrosshairScale(CrosshairPulseScale);

	// 약한 카메라 흔들림
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (EnemyHitCameraShake)
		{
			PC->ClientStartCameraShake(EnemyHitCameraShake, bKilled ? EnemyHitShakeScale * 1.5f : EnemyHitShakeScale);
		}
	}

	if (PlayerHUDWidget)
	{
		if (UWidget* HitMarker = PlayerHUDWidget->GetWidgetFromName(TEXT("HitMarker")))
		{
			HitMarker->SetVisibility(ESlateVisibility::HitTestInvisible);
			// 처치 시 조금 더 크게 펄스
			HitPulseStartScale = bKilled ? HitMarkerPulseScale * 1.25f : HitMarkerPulseScale;
			HitMarker->SetRenderScale(FVector2D(HitPulseStartScale, HitPulseStartScale));
		}
	}

	if (HitMarkerSound)
	{
		UGameplayStatics::PlaySound2D(this, HitMarkerSound);
	}
}

void ABelicaCharacter::UpdateHitFeedback(float DeltaTime)
{
	if (HitFeedbackRemaining <= 0.0f)
	{
		return;
	}

	HitFeedbackRemaining -= DeltaTime;
	UWidget* HitMarker = PlayerHUDWidget ? PlayerHUDWidget->GetWidgetFromName(TEXT("HitMarker")) : nullptr;

	if (HitFeedbackRemaining <= 0.0f)
	{
		HitFeedbackRemaining = 0.0f;
		SetCrosshairColor(CrosshairColor);
		SetCrosshairScale(1.0f);
		if (HitMarker)
		{
			HitMarker->SetVisibility(ESlateVisibility::Hidden);
			HitMarker->SetRenderScale(FVector2D(1.0f, 1.0f));
		}
		return;
	}

	// 펄스: 시작 배율 → 1.0 으로 수축 (히트마커 + 크로스헤어)
	const float Alpha = HitFeedbackRemaining / FMath::Max(HitMarkerDuration, 0.01f);
	if (HitMarker)
	{
		const float Scale = FMath::Lerp(1.0f, HitPulseStartScale, Alpha);
		HitMarker->SetRenderScale(FVector2D(Scale, Scale));
	}
	SetCrosshairScale(FMath::Lerp(1.0f, CrosshairPulseScale, Alpha));
}

int32 ABelicaCharacter::AddReserveAmmo(int32 Amount)
{
	const int32 Added = FMath::Clamp(Amount, 0, FMath::Max(0, MaxReserveAmmo - ReserveAmmo));
	ReserveAmmo += Added;
	return Added;
}

void ABelicaCharacter::Reload()
{
	if (bIsReloading || CurrentAmmo >= MaxAmmo || ReserveAmmo <= 0)
	{
		return;
	}

	bIsReloading = true;

	// 질주 중이면 질주 해제 (장전 동작과 겹치지 않게)
	if (IsSprint)
	{
		StopSprint();
	}

	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (ReloadMontage && AnimInstance && PlayAnimMontage(ReloadMontage) > 0.0f)
	{
		FOnMontageEnded EndDelegate;
		EndDelegate.BindUObject(this, &ABelicaCharacter::OnReloadMontageEnded);
		AnimInstance->Montage_SetEndDelegate(EndDelegate, ReloadMontage);
	}
	else
	{
		// 몽타주가 없거나 재생 실패 시 bIsReloading이 영구히 true로 남지 않도록 즉시 완료
		OnReloadMontageEnded(nullptr, false);
	}
}

void ABelicaCharacter::OnReloadMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (!bInterrupted)
	{
		const int32 NeededAmmo = MaxAmmo - CurrentAmmo;
		const int32 AmmoToReload = FMath::Min(NeededAmmo, ReserveAmmo);
		CurrentAmmo += AmmoToReload;
		ReserveAmmo -= AmmoToReload;
	}

	bIsReloading = false;
}

bool ABelicaCharacter::ConsumeStamina(float Cost)
{
	if (CurrentStamina >= Cost)
	{
		CurrentStamina = FMath::Clamp(CurrentStamina - Cost, 0.0f, MaxStamina);
		return true;
	}
	return false;
}

void ABelicaCharacter::RecoverStamina()
{
	if (!IsSprint && CurrentStamina < MaxStamina)
	{
		CurrentStamina = FMath::Clamp(CurrentStamina + 5.0f, 0.0f, MaxStamina);
	}
}