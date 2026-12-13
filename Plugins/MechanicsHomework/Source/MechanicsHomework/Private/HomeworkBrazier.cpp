#include "HomeworkBrazier.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AHomeworkBrazier::AHomeworkBrazier()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Base")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Ember(TEXT("/Game/Homework3/M_Ember"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Stone(
        TEXT("/Game/LevelPrototyping/Materials/MI_PrototypeGrid_TopDark"));
    auto Part = [&](FName Name, UStaticMesh* Mesh, FVector Position, FVector Scale, bool bHot)
    {
        auto* Piece = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Piece->SetupAttachment(RootComponent);
        Piece->SetStaticMesh(Mesh);
        Piece->SetMaterial(0, bHot ? Ember.Object : Stone.Object);
        Piece->SetRelativeLocation(Position);
        Piece->SetRelativeScale3D(Scale);
        Piece->SetCanEverAffectNavigation(false);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetCastShadow(!bHot);
        return Piece;
    };
    Part(TEXT("Plinth"), Cylinder.Object, {0,0,9}, {.96,.96,.18}, false);
    auto* Pillar = Part(TEXT("Pillar"), Cylinder.Object, {0,0,42}, {.5,.5,.5}, false);
    Pillar->SetCollisionProfileName(TEXT("BlockAll"));
    Part(TEXT("Band"), Cylinder.Object, {0,0,57}, {.53,.53,.04}, true);
    Part(TEXT("Bowl"), Cylinder.Object, {0,0,72}, {.92,.92,.16}, false);
    Part(TEXT("Coals"), Cylinder.Object, {0,0,81}, {.79,.79,.05}, true);
    Part(TEXT("Flame"), Cone.Object, {0,0,119}, {.48,.48,.8}, true);
    for (int32 I = 0; I < 5; ++I)
    {
        const FRotator Rotation(0, 72 * I, 0);
        const double Height = 34 + (I % 3) * 11;
        auto* Tongue = Part(*FString::Printf(TEXT("Flame%d"), I), Cone.Object,
            Rotation.RotateVector({23,0,81 + Height / 2}), {.23,.23,Height / 100}, true);
        Tongue->SetRelativeRotation(FRotator(14, Rotation.Yaw, 0));
    }
    auto* Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Firelight"));
    Light->SetupAttachment(RootComponent);
    Light->SetRelativeLocation(FVector(0,0,150));
    Light->SetLightColor(FLinearColor(1.f,.32f,.065f));
    Light->SetIntensityUnits(ELightUnits::Lumens);
    Light->SetIntensity(3400.f);
    Light->SetAttenuationRadius(850.f);
    Light->SetSourceRadius(22.f);
}

const AHomeworkBrazier* AHomeworkBrazier::FindNearby(const AActor& Actor, float Radius)
{
    for (TActorIterator<AHomeworkBrazier> It(Actor.GetWorld()); It; ++It)
    {
        if (FVector::DistSquared2D(It->GetActorLocation(), Actor.GetActorLocation()) <= FMath::Square(Radius))
            return *It;
    }
    return nullptr;
}
