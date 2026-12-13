#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "StaminaModel.h"
#include "HomeworkCharacter.generated.h"

class UInputAction;
class UPointLightComponent;
class UMaterialInstanceDynamic;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FHomeworkInteractionSignature);

/** Reparent the Blueprint Third Person character to this class.
 * Its existing movement, jumping, camera and mesh remain in the template Blueprint.
 */
UCLASS(Blueprintable)
class MECHANICSHOMEWORK_API AHomeworkCharacter : public ACharacter
{
    GENERATED_BODY()

public:
    AHomeworkCharacter();
    virtual void Tick(float DeltaSeconds) override;
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
    virtual void UnPossessed() override;

    UPROPERTY(BlueprintAssignable, Category = "Homework|Interaction")
    FHomeworkInteractionSignature OnInteraction;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Torch")
    TObjectPtr<UPointLightComponent> TorchLight;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Torch")
    TObjectPtr<UStaticMeshComponent> TorchTip;
    UPROPERTY(BlueprintReadOnly, Category="Torch")
    float Fuel = 60.f;
    UPROPERTY(BlueprintReadOnly, Category="Torch")
    bool bTorchLit = false;

    bool Illuminates(const AActor& Target) const;

    UPROPERTY(BlueprintReadOnly, Category = "Homework|Sprint")
    bool bIsSprinting = false;

    UPROPERTY(BlueprintReadOnly, Category = "Homework|Stamina")
    float Stamina = 100.0f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Homework|Input")
    TObjectPtr<UInputAction> SprintAction;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Homework|Input")
    TObjectPtr<UInputAction> InteractionAction;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Homework|Sprint", meta = (ClampMin = "1.0"))
    float SprintSpeed = 900.0f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Homework|Stamina", meta = (ClampMin = "1.0"))
    float MaxStamina = 100.0f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Homework|Stamina", meta = (ClampMin = "0.0"))
    float StaminaDrainPerSecond = 25.0f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Homework|Stamina", meta = (ClampMin = "0.0"))
    float StaminaRecoveryPerSecond = 20.0f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Homework|Stamina")
    bool bShowStamina = true;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    static constexpr float Capacity = 60.f;
    UPROPERTY() TObjectPtr<USceneComponent> TorchPivot;
    UPROPERTY() TObjectPtr<UInputAction> TorchAction;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Ember;
    UFUNCTION() void RefillTorch();
    void ToggleTorch();
    void UpdateTorch();
    void StartSprint();
    void StopSprint();
    void Interact();
    void SynchronizeSprintState();
    void DrawStamina() const;

    float NoiseCooldown = 0.0f;
    float WalkSpeedBeforeSprint = 500.0f;
    FHomeworkStaminaModel StaminaModel;
};
