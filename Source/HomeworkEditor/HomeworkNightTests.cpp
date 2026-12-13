#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "HomeworkGuard.h"
#include "HomeworkCharacter.h"
#include "HomeworkBrazier.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BTCompositeNode.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavigationSystem.h"
#include "PCGVolume.h"
#include "UnrealClient.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHomeworkNightTest, "Homework.Night.TorchAndShelter",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

class FHomeworkNightCommand : public IAutomationLatentCommand
{
public:
    explicit FHomeworkNightCommand(FAutomationTestBase* InTest) : Test(InTest) {}
    bool Update() override
    {
        if (FPlatformTime::Seconds() - Start > 90)
        { Test->AddError(TEXT("Night test timed out")); return true; }
        UWorld* World = GEditor->PlayWorld;
        if (!World || World->GetTimeSeconds() < NextTime) return false;
        auto* PC = World->GetFirstPlayerController();
        auto* Player = PC ? Cast<AHomeworkCharacter>(PC->GetPawn()) : nullptr;
        auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
        if (!Player || !Nav || Nav->IsNavigationBuildInProgress()) return false;
        if (Stage == 0)
        {
            TActorIterator<AHomeworkGuard> It(World);
            if (!It) return false;
            Ghost = *It;
        }
        if (Stage == 12)
        {
            Test->TestFalse(TEXT("Ghost is removed after dissolve"), Ghost.IsValid());
            return true;
        }
        if (!Ghost.IsValid()) { Test->AddError(TEXT("Premature destruction")); return true; }
        auto* AI = Cast<AHomeworkGuardController>(Ghost->GetController());
        auto* BB = AI ? AI->GetBlackboardComponent() : nullptr;
        if (!BB) return false;
        auto Branch = [AI](const TCHAR* Name)
        {
            auto* BT = Cast<UBehaviorTreeComponent>(AI->BrainComponent);
            const UBTNode* Active = BT ? BT->GetActiveNode() : nullptr;
            while (Active && Active->GetNodeName() != Name) Active = Active->GetParentNode();
            return Active != nullptr;
        };
        auto Wait = [this, World](float Seconds) { NextTime = World->GetTimeSeconds() + Seconds; ++Stage; };
        auto Key = [PC](FKey Button, bool Down)
        {
            PC->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Button,
                Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
        };
        auto Capture = [](const TCHAR* Name)
        {
            if (FParse::Param(FCommandLine::Get(), TEXT("HomeworkScreenshots")))
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots") / Name, false, false);
        };
        const FVector NearFire(-3100,-1010,98);
        const FVector Lane(-3300,0,98);
        const FVector Enemy(-3020,-470,98);
        switch (Stage)
        {
        case 0:
        {
            int32 Fires = 0;
            for (TActorIterator<AHomeworkBrazier> It(World); It; ++It)
            {
                ++Fires;
                FNavLocation Point;
                Test->TestFalse(TEXT("Brazier excluded from navigation"),
                    Nav->ProjectPointToNavigation(It->GetActorLocation(), Point, FVector(300,300,200)));
            }
            Test->TestEqual(TEXT("Three braziers"), Fires, 3);
            Test->TestTrue(TEXT("Character has a torch attachment bone"), Player->GetMesh()->DoesSocketExist(TEXT("hand_r")));
            Test->TestFalse(TEXT("Starts dark"), Player->TorchLight->IsVisible());
            Player->SetActorLocation(NearFire);
            Ghost->SetActorLocation(Enemy);
            PC->SetControlRotation(FRotator(-15,-48,0));
            Wait(.55f); break;
        }
        case 1:
            Test->TestTrue(TEXT("Safe zone interrupts pursuit"), Branch(TEXT("Retreat from safe zone")));
            Test->TestTrue(TEXT("Ghost moves away from fire"), Ghost->GetActorLocation().Y > Enemy.Y + 20);
            Test->TestNull(TEXT("Sheltered player is not targeted"), BB->GetValueAsObject(TEXT("TargetActor")));
            Player->SetActorLocationAndRotation(Lane, FRotator(0,-60,0));
            Ghost->SetActorLocation(Enemy);
            PC->SetControlRotation(FRotator(-12,-37,0));
            Key(EKeys::F, true); Wait(.65f); break;
        case 2:
            Key(EKeys::F, false);
            Test->TestTrue(TEXT("F lights the point light"), Player->TorchLight->IsVisible());
            Test->TestTrue(TEXT("Torch consumes fuel and shrinks"), Player->Fuel < 60 && Player->TorchLight->AttenuationRadius < 700);
            Test->TestTrue(TEXT("Actual freeze branch is active"), Branch(TEXT("Freeze in torchlight")));
            Test->TestTrue(TEXT("Health and material react"), Ghost->Health < 100.f && Ghost->GhostMaterial &&
                Ghost->GhostMaterial->K2_GetScalarParameterValue(TEXT("Damage")) > 0.f);
            Still = Ghost->GetActorLocation();
            Capture(TEXT("05-torch.png"));
            Wait(.55f); break;
        case 3:
            Test->TestTrue(TEXT("Ghost stands still"), FVector::Dist2D(Still, Ghost->GetActorLocation()) < 8);
            Capture(TEXT("06-damage.png"));
            Key(EKeys::F, true); Wait(.35f); break;
        case 4:
            Key(EKeys::F, false);
            Test->TestTrue(TEXT("Chase resumes without torch"), !Player->bTorchLit && Branch(TEXT("Chase visible player")));
            Fuel = Player->Fuel;
            Health = Ghost->Health;
            Key(EKeys::E, true); Wait(.25f); break;
        case 5:
            Key(EKeys::E, false);
            Test->TestEqual(TEXT("No burn or remote refill"), Player->Fuel, Fuel);
            Test->TestEqual(TEXT("No damage in darkness"), Ghost->Health, Health);
            Player->Fuel = .08f;
            Player->SetActorLocation(NearFire);
            Key(EKeys::F, true); Wait(.4f); break;
        case 6:
            Key(EKeys::F, false);
            Test->TestTrue(TEXT("Fuel runs out and light goes out"), !Player->TorchLight->IsVisible() && Player->Fuel == 0);
            Key(EKeys::E, true); Wait(.25f); break;
        case 7:
            Key(EKeys::E, false);
            Test->TestEqual(TEXT("E refills at a brazier"), Player->Fuel, 60.f);
            Key(EKeys::F, true); Wait(.3f); break;
        case 8:
        {
            Key(EKeys::F, false);
            bool bBlocked = false;
            for (TActorIterator<APCGVolume> It(World); It; ++It)
            {
                auto* Props = It->FindComponentByClass<UInstancedStaticMeshComponent>();
                if (!Props || !Props->GetInstanceCount()) continue;
                FTransform Prop;
                Props->GetInstanceTransform(0, Prop, true);
                const FVector Center = Prop.GetLocation();
                Player->SetActorLocationAndRotation(Center - FVector(245,43,0), FRotator::ZeroRotator);
                Ghost->SetActorLocation(Center + FVector(245,0,0));
                bBlocked = Player->bTorchLit &&
                    FVector::Dist(Player->TorchLight->GetComponentLocation(), Ghost->GetActorLocation()) <
                    Player->TorchLight->AttenuationRadius && !Player->Illuminates(*Ghost);
                break;
            }
            Test->TestTrue(TEXT("PCG obstacle blocks torch exposure"), bBlocked);
            Player->SetActorLocationAndRotation(Lane, FRotator(0,-60,0));
            Ghost->SetActorLocation(Enemy);
            PC->SetControlRotation(FRotator(-9,-42,0));
            Wait(.8f); break;
        }
        case 9:
            Capture(TEXT("07-burning.png"));
            Wait(.1f); break;
        case 10:
            if (Ghost->Health > 0.f) return false;
            Test->TestFalse(TEXT("Death disables collision"), Ghost->GetActorEnableCollision());
            Wait(.46f); break;
        case 11:
            Test->TestTrue(TEXT("Dissolve progresses before removal"), Ghost->GhostMaterial &&
                Ghost->GhostMaterial->K2_GetScalarParameterValue(TEXT("Dissolve")) > .2f);
            Capture(TEXT("08-dissolve.png"));
            Wait(.85f); break;
        }
        return false;
    }
private:
    FAutomationTestBase* Test;
    TWeakObjectPtr<AHomeworkGuard> Ghost;
    FVector Still;
    double Start = FPlatformTime::Seconds();
    float NextTime = 2.f, Health = 0.f, Fuel = 0.f;
    int32 Stage = 0;
};

bool FHomeworkNightTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Homework2/Lvl_PCGPatrol")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FHomeworkNightCommand>(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
