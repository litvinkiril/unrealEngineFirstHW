#include "HomeworkGuard.h"
#include "HomeworkCharacter.h"
#include "HomeworkBrazier.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "BrainComponent.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISense_Hearing.h"
#include "UObject/ConstructorHelpers.h"

AHomeworkGuard::AHomeworkGuard()
{
    AIControllerClass = AHomeworkGuardController::StaticClass();
    PrimaryActorTick.bCanEverTick = true;
    AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
    GetCapsuleComponent()->InitCapsuleSize(42.f, 96.f);
    GetCharacterMovement()->MaxWalkSpeed = 230.f;
    // The template locomotion graph uses acceleration to leave Idle.
    GetCharacterMovement()->GetNavMovementProperties()->bUseAccelerationForPaths = true;
    GetCharacterMovement()->bOrientRotationToMovement = true;
    GetCharacterMovement()->RotationRate = FRotator(0, 480, 0);
    bUseControllerRotationYaw = false;
    static ConstructorHelpers::FObjectFinder<USkeletalMesh> GuardMesh(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"));
    if (GuardMesh.Succeeded()) GetMesh()->SetSkeletalMeshAsset(GuardMesh.Object);
    GetMesh()->SetRelativeLocation(FVector(0, 0, -96));
    GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetMesh()->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Ghost(TEXT("/Game/Homework3/M_Ghost"));
    for (int32 I = 0; I < GetMesh()->GetNumMaterials(); ++I) GetMesh()->SetMaterial(I, Ghost.Object);
}

void AHomeworkGuard::BeginPlay()
{
    Super::BeginPlay();
    GhostMaterial = GetMesh()->CreateDynamicMaterialInstance(0);
    for (int32 I = 1; I < GetMesh()->GetNumMaterials(); ++I) GetMesh()->SetMaterial(I, GhostMaterial);
}

void AHomeworkGuard::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Health <= 0.f)
    {
        DissolveTime += DeltaSeconds;
        if (GhostMaterial) GhostMaterial->SetScalarParameterValue(TEXT("Dissolve"), 1.2f * DissolveTime - .1f);
        if (DissolveTime >= 1.f) Destroy();
        return;
    }
    const auto* Player = Cast<AHomeworkCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (!Player || !Player->Illuminates(*this)) return;
    Health = FMath::Max(0.f, Health - 25.f * DeltaSeconds);
    if (GhostMaterial) GhostMaterial->SetScalarParameterValue(TEXT("Damage"), 1.f - Health / 100.f);
    if (Health <= 0.f)
    {
        if (auto* AI = Cast<AAIController>(GetController()))
        {
            AI->StopMovement();
            if (AI->BrainComponent) AI->BrainComponent->StopLogic(TEXT("Banished"));
        }
        GetCharacterMovement()->DisableMovement();
        SetActorEnableCollision(false);
    }
}

AHomeworkGuardController::AHomeworkGuardController()
{
    auto* Perception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("Hearing"));
    SetPerceptionComponent(*Perception);
    auto* Hearing = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("HearingConfig"));
    Hearing->HearingRange = 1800.f;
    Hearing->SetMaxAge(6.f);
    Hearing->DetectionByAffiliation.bDetectEnemies = true;
    Hearing->DetectionByAffiliation.bDetectFriendlies = true;
    Hearing->DetectionByAffiliation.bDetectNeutrals = true;
    Perception->ConfigureSense(*Hearing);
    Perception->OnTargetPerceptionUpdated.AddDynamic(this, &AHomeworkGuardController::OnHeard);
}

void AHomeworkGuardController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);
    auto* Guard = Cast<AHomeworkGuard>(InPawn);
    if (!Guard || !Guard->BehaviorTree || !Guard->BehaviorTree->BlackboardAsset) return;
    UBlackboardComponent* BB = nullptr;
    if (UseBlackboard(Guard->BehaviorTree->BlackboardAsset, BB))
    {
        BB->SetValueAsVector(TEXT("HomeLocation"), InPawn->GetActorLocation());
        RunBehaviorTree(Guard->BehaviorTree);
    }
}

void AHomeworkGuardController::OnUnPossess()
{
    if (BrainComponent) BrainComponent->StopLogic(TEXT("Unpossessed"));
    Super::OnUnPossess();
}

void AHomeworkGuardController::OnHeard(AActor* Actor, FAIStimulus Stimulus)
{
    auto* Player = Cast<AHomeworkCharacter>(Actor);
    UBlackboardComponent* BB = GetBlackboardComponent();
    if (!BB || !Player || !Player->IsPlayerControlled() || !Stimulus.WasSuccessfullySensed()
        || Stimulus.Type != UAISense::GetSenseID<UAISense_Hearing>()) return;
    if (AHomeworkBrazier::FindNearby(*Player, AHomeworkBrazier::SafeRadius)) return;
    // A noise stores a snapshot, not a live target reference: no tracking through walls.
    auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    FNavLocation Location;
    if (Nav && Nav->ProjectPointToNavigation(Stimulus.StimulusLocation, Location, FVector(180,180,250)))
    {
        BB->SetValueAsVector(TEXT("NoiseLocation"), Location.Location);
        BB->SetValueAsBool(TEXT("HasNoise"), true);
        NoiseExpiresAt = GetWorld()->GetTimeSeconds() + 6.0;
    }
}

void AHomeworkGuardController::ClearNoise()
{
    if (auto* BB = GetBlackboardComponent())
    {
        BB->SetValueAsBool(TEXT("HasNoise"), false);
        BB->ClearValue(TEXT("NoiseLocation"));
    }
    NoiseExpiresAt = 0.0;
}

void AHomeworkGuardController::UpdateAwareness()
{
    auto* Guard = Cast<AHomeworkGuard>(GetPawn());
    auto* BB = GetBlackboardComponent();
    APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    if (!Guard || !BB) return;
    const auto* Hero = Cast<AHomeworkCharacter>(Player);
    const bool bLit = Hero && Hero->Illuminates(*Guard);
    const auto* Shelter = Hero ? AHomeworkBrazier::FindNearby(*Hero, AHomeworkBrazier::SafeRadius) : nullptr;
    BB->SetValueAsBool(TEXT("InTorchLight"), bLit);
    const bool bRetreat = Shelter &&
        FVector::Dist2D(Shelter->GetActorLocation(), Guard->GetActorLocation()) < 1050.f;
    BB->SetValueAsBool(TEXT("Retreat"), bRetreat);
    if (Shelter)
    {
        BB->ClearValue(TEXT("TargetActor"));
        ClearNoise();
        Guard->GetCharacterMovement()->MaxWalkSpeed = bRetreat ? 400.f : 230.f;
        return;
    }
    const bool bTracking = BB->GetValueAsObject(TEXT("TargetActor")) != nullptr;
    const float Radius = bTracking ? FMath::Max(Guard->SightRadius, Guard->LoseSightRadius) : Guard->SightRadius;
    const bool bVisible = IsValid(Player) && FVector::DistSquared(Guard->GetActorLocation(), Player->GetActorLocation()) <= FMath::Square(Radius)
        && LineOfSightTo(Player);
    if (bVisible)
    {
        BB->SetValueAsObject(TEXT("TargetActor"), Player);
        ClearNoise();
    }
    else BB->ClearValue(TEXT("TargetActor"));
    if (BB->GetValueAsBool(TEXT("HasNoise")) && GetWorld()->GetTimeSeconds() >= NoiseExpiresAt) ClearNoise();
    Guard->GetCharacterMovement()->MaxWalkSpeed = bVisible ? 650.f : (BB->GetValueAsBool(TEXT("HasNoise")) ? 360.f : 230.f);
}

UBTService_GuardAwareness::UBTService_GuardAwareness()
{
    NodeName = TEXT("Check torch, shelter, sight and sprint noise");
    Interval = 0.15f;
    RandomDeviation = 0.f;
    bCallTickOnSearchStart = true;
}
void UBTService_GuardAwareness::TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
    Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);
    if (auto* AI = Cast<AHomeworkGuardController>(OwnerComp.GetAIOwner())) AI->UpdateAwareness();
}

UBTTask_GuardPatrolPoint::UBTTask_GuardPatrolPoint() { NodeName = TEXT("Choose reachable point around spawn"); }
EBTNodeResult::Type UBTTask_GuardPatrolPoint::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    auto* AI = OwnerComp.GetAIOwner();
    auto* Guard = AI ? Cast<AHomeworkGuard>(AI->GetPawn()) : nullptr;
    auto* BB = OwnerComp.GetBlackboardComponent();
    auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(OwnerComp.GetWorld());
    if (!Guard || !BB || !Nav) return EBTNodeResult::Failed;
    FNavLocation Point;
    if (!Nav->GetRandomReachablePointInRadius(BB->GetValueAsVector(TEXT("HomeLocation")), Guard->PatrolRadius, Point))
        return EBTNodeResult::Failed;
    BB->SetValueAsVector(TEXT("PatrolLocation"), Point.Location);
    return EBTNodeResult::Succeeded;
}
UBTTask_GuardRetreat::UBTTask_GuardRetreat() { NodeName = TEXT("Choose a point away from the brazier"); }
EBTNodeResult::Type UBTTask_GuardRetreat::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    auto* AI = OwnerComp.GetAIOwner();
    APawn* Guard = AI ? AI->GetPawn() : nullptr;
    auto* BB = OwnerComp.GetBlackboardComponent();
    auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(OwnerComp.GetWorld());
    auto* Player = UGameplayStatics::GetPlayerPawn(&OwnerComp, 0);
    const auto* Fire = Player ? AHomeworkBrazier::FindNearby(*Player, AHomeworkBrazier::SafeRadius) : nullptr;
    if (!Fire || !Nav || !BB || !Guard) return EBTNodeResult::Failed;
    const FVector Origin = Guard->GetActorLocation();
    const FVector Away = (Origin - Fire->GetActorLocation()).GetSafeNormal2D();
    for (float Angle : {0.f, 45.f, -45.f, 85.f, -85.f})
    {
        FNavLocation Point;
        const FVector Goal = Origin + Away.RotateAngleAxis(Angle, FVector::UpVector) * 950.f;
        if (Nav->ProjectPointToNavigation(Goal, Point, FVector(160,160,250)) &&
            FVector::Dist2D(Point.Location, Fire->GetActorLocation()) > FVector::Dist2D(Origin, Fire->GetActorLocation()))
        {
            BB->SetValueAsVector(TEXT("RetreatLocation"), Point.Location);
            return EBTNodeResult::Succeeded;
        }
    }
    return EBTNodeResult::Failed;
}
UBTTask_GuardClearNoise::UBTTask_GuardClearNoise() { NodeName = TEXT("Finish investigation"); }
EBTNodeResult::Type UBTTask_GuardClearNoise::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    auto* AI = Cast<AHomeworkGuardController>(OwnerComp.GetAIOwner());
    if (!AI) return EBTNodeResult::Failed;
    auto* BB = OwnerComp.GetBlackboardComponent();
    if (BB && AI->GetPawn() && FVector::DistSquared2D(AI->GetPawn()->GetActorLocation(),
        BB->GetValueAsVector(TEXT("NoiseLocation"))) <= FMath::Square(250.f))
    {
        AI->ClearNoise();
    }
    // A new footstep during the wait may have moved the investigation destination.
    return EBTNodeResult::Succeeded;
}
