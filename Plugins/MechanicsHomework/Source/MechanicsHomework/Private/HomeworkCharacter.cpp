#include "HomeworkCharacter.h"
#include "HomeworkBrazier.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

#include "EnhancedInputComponent.h"
#include "Engine/Engine.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputAction.h"
#include "Perception/AISense_Hearing.h"

DEFINE_LOG_CATEGORY_STATIC(LogMechanicsHomework, Log, All);

AHomeworkCharacter::AHomeworkCharacter()
{
    PrimaryActorTick.bCanEverTick = true;
    static ConstructorHelpers::FObjectFinder<UInputAction> Action(TEXT("/Game/Input/Actions/IA_Torch"));
    TorchAction = Action.Object;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Flame(TEXT("/Engine/BasicShapes/Cone"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Fire(TEXT("/Game/Homework3/M_Ember"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Grip(
        TEXT("/Game/LevelPrototyping/Materials/MI_PrototypeGrid_TopDark"));
    // Follow the hand, but keep the fire upright during the running animation.
    TorchPivot = CreateDefaultSubobject<USceneComponent>(TEXT("TorchPivot"));
    TorchPivot->SetupAttachment(RootComponent);
    TorchPivot->SetAbsolute(false, true, true);
    auto* Handle = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TorchHandle"));
    Handle->SetupAttachment(TorchPivot);
    Handle->SetRelativeLocation(FVector(0,0,15));
    Handle->SetRelativeScale3D(FVector(.05,.05,.67));
    Handle->SetStaticMesh(Cylinder.Object);
    Handle->SetMaterial(0, Grip.Object);
    Handle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Handle->SetCastShadow(false);
    auto* Cup = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TorchCup"));
    Cup->SetupAttachment(TorchPivot);
    Cup->SetRelativeLocation(FVector(0,0,49));
    Cup->SetRelativeScale3D(FVector(.135,.135,.13));
    Cup->SetStaticMesh(Cylinder.Object);
    Cup->SetMaterial(0, Grip.Object);
    Cup->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Cup->SetCastShadow(false);
    TorchTip = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TorchTip"));
    TorchTip->SetupAttachment(TorchPivot);
    TorchTip->SetRelativeLocation(FVector(0,0,64));
    TorchTip->SetRelativeScale3D(FVector(.14,.14,.21));
    TorchTip->SetStaticMesh(Flame.Object);
    TorchTip->SetMaterial(0, Fire.Object);
    TorchTip->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    TorchTip->SetCastShadow(false);
    TorchLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("TorchLight"));
    TorchLight->SetupAttachment(TorchPivot);
    TorchLight->SetRelativeLocation(FVector(0,0,66));
    TorchLight->SetLightColor(FLinearColor(1.f,.48f,.16f));
    TorchLight->SetIntensityUnits(ELightUnits::Lumens);
    TorchLight->SetSourceRadius(9.f);
    TorchLight->SetVisibility(false);
}

void AHomeworkCharacter::BeginPlay()
{
    Super::BeginPlay();
    // The Blueprint assigns the skeletal mesh after native component construction.
    if (GetMesh()->DoesSocketExist(TEXT("hand_r")))
    {
        TorchPivot->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_r"));
    }
    else
    {
        TorchPivot->SetRelativeLocation(FVector(15, 34, 0));
    }
    Ember = TorchTip->CreateDynamicMaterialInstance(0);
    OnInteraction.AddUniqueDynamic(this, &AHomeworkCharacter::RefillTorch);
    UpdateTorch();
    StaminaModel.Configure(MaxStamina, StaminaDrainPerSecond, StaminaRecoveryPerSecond);
    Stamina = StaminaModel.GetValue();
    bIsSprinting = false;
    WalkSpeedBeforeSprint = GetCharacterMovement()->MaxWalkSpeed;
}

void AHomeworkCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);
    UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
    if (!Input)
    {
        UE_LOG(LogMechanicsHomework, Error, TEXT("HomeworkCharacter requires EnhancedInputComponent."));
        return;
    }

    if (ensureMsgf(SprintAction, TEXT("Assign IA_Sprint in BP_ThirdPersonCharacter Class Defaults.")))
    {
        Input->BindAction(SprintAction, ETriggerEvent::Started, this, &AHomeworkCharacter::StartSprint);
        Input->BindAction(SprintAction, ETriggerEvent::Completed, this, &AHomeworkCharacter::StopSprint);
        Input->BindAction(SprintAction, ETriggerEvent::Canceled, this, &AHomeworkCharacter::StopSprint);
    }
    if (ensureMsgf(InteractionAction, TEXT("Assign IA_Interact in BP_ThirdPersonCharacter Class Defaults.")))
    {
        Input->BindAction(InteractionAction, ETriggerEvent::Started, this, &AHomeworkCharacter::Interact);
    }
    if (TorchAction) Input->BindAction(TorchAction, ETriggerEvent::Started, this, &AHomeworkCharacter::ToggleTorch);
}

void AHomeworkCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    TorchPivot->SetWorldRotation(FRotator(-12.f, GetActorRotation().Yaw, 20.f));
    if (bTorchLit)
    {
        Fuel = FMath::Max(0.f, Fuel - DeltaSeconds);
        if (Fuel <= 0.f) bTorchLit = false;
        UpdateTorch();
    }
    StaminaModel.Advance(DeltaSeconds);
    SynchronizeSprintState();
    DrawStamina();
    NoiseCooldown -= DeltaSeconds;
    // Footsteps only when actually running on the ground, never while standing/jumping.
    if (HasAuthority() && bIsSprinting && GetVelocity().SizeSquared2D() > FMath::Square(100.f)
        && GetCharacterMovement()->IsMovingOnGround() && NoiseCooldown <= 0.f)
    {
        UAISense_Hearing::ReportNoiseEvent(this, GetActorLocation(), 1.f, this, 1800.f, TEXT("Sprint"));
        NoiseCooldown = 0.4f;
    }
}

void AHomeworkCharacter::StartSprint()
{
    StaminaModel.Press();
    SynchronizeSprintState();
}

void AHomeworkCharacter::StopSprint()
{
    StaminaModel.Release();
    SynchronizeSprintState();
}

void AHomeworkCharacter::SynchronizeSprintState()
{
    const bool bNewSprintState = StaminaModel.IsSprinting();
    if (bNewSprintState != bIsSprinting)
    {
        UCharacterMovementComponent* Movement = GetCharacterMovement();
        if (bNewSprintState)
        {
            WalkSpeedBeforeSprint = Movement->MaxWalkSpeed;
            Movement->MaxWalkSpeed = FMath::Max(SprintSpeed, WalkSpeedBeforeSprint);
        }
        else
        {
            Movement->MaxWalkSpeed = WalkSpeedBeforeSprint;
        }
        bIsSprinting = bNewSprintState;
    }
    Stamina = StaminaModel.GetValue();
}

void AHomeworkCharacter::Interact()
{
    OnInteraction.Broadcast();
}

void AHomeworkCharacter::ToggleTorch()
{
    bTorchLit = !bTorchLit && Fuel > 0.f;
    UpdateTorch();
}

void AHomeworkCharacter::RefillTorch()
{
    if (!AHomeworkBrazier::FindNearby(*this, AHomeworkBrazier::RefillRadius)) return;
    Fuel = Capacity;
    UpdateTorch();
}

void AHomeworkCharacter::UpdateTorch()
{
    const float Fraction = Fuel / Capacity;
    TorchLight->SetVisibility(bTorchLit);
    TorchTip->SetVisibility(bTorchLit);
    TorchLight->SetAttenuationRadius(320.f + 380.f * Fraction);
    TorchLight->SetIntensity(bTorchLit ? 240.f + 1050.f * Fraction : 0.f);
    if (Ember) Ember->SetScalarParameterValue(TEXT("Glow"), bTorchLit ? 3.f + 10.f * Fraction : 0.f);
}

bool AHomeworkCharacter::Illuminates(const AActor& Target) const
{
    const FVector Origin = TorchLight->GetComponentLocation();
    if (!bTorchLit || FVector::DistSquared(Origin, Target.GetActorLocation()) >
        FMath::Square(TorchLight->AttenuationRadius)) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(TorchVisibility), false, this);
    Query.AddIgnoredActor(&Target);
    return !GetWorld()->LineTraceTestByChannel(Origin, Target.GetActorLocation(), ECC_Visibility, Query);
}

void AHomeworkCharacter::DrawStamina() const
{
    if (bShowStamina && IsLocallyControlled() && GEngine)
    {
        // A stable per-character key updates one line instead of adding a line every frame.
        GEngine->AddOnScreenDebugMessage(
            static_cast<uint64>(GetUniqueID()), 0.25f,
            bIsSprinting ? FColor::Yellow : FColor::Green,
            FString::Printf(TEXT("Stamina: %.0f / %.0f    [F] Torch: %s  %.1fs%s"), Stamina, StaminaModel.GetMaximum(),
                bTorchLit ? TEXT("ON") : TEXT("OFF"), Fuel,
                AHomeworkBrazier::FindNearby(*this, AHomeworkBrazier::RefillRadius) ? TEXT("    [E] Refill") : TEXT("")));
    }
}

void AHomeworkCharacter::UnPossessed()
{
    StopSprint();
    Super::UnPossessed();
}

void AHomeworkCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    StopSprint();
    OnInteraction.RemoveDynamic(this, &AHomeworkCharacter::RefillTorch);
    if (GEngine)
    {
        GEngine->RemoveOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()));
    }
    Super::EndPlay(EndPlayReason);
}
