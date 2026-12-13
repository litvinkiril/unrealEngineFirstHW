#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HomeworkBrazier.generated.h"

UCLASS()
class MECHANICSHOMEWORK_API AHomeworkBrazier : public AActor
{
    GENERATED_BODY()

public:
    AHomeworkBrazier();
    static constexpr float SafeRadius = 360.f;
    static constexpr float RefillRadius = 180.f;
    static const AHomeworkBrazier* FindNearby(const AActor& Actor, float Radius);
};
