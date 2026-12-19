#include "HeroMovementExtras.h"
#include "BossAppearance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/UnrealType.h"
#include "UObject/UObjectIterator.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputActionValue.h"

// ---------------------------------------------------------------- counter-dash feel
// One hero only (like the effect state in the anim instance): the state lives in this file.
namespace
{
constexpr float InputBufferTime = .15f;   // a press this shortly before control comes back still counts
constexpr float CounterRecoilSpeed = 450.f; // small push back after the hit (cm/s), friction eats it in a blink

enum class EBuffered : uint8 { None, Jump, Dash, Parry, Counter };
struct FCounterFeel
{
    bool bActive = false, bHit = false;
    float Start = 0.f, Duration = .15f, Speed = 0.f;
    FVector Dir = FVector::ForwardVector;
    EBuffered Buffered = EBuffered::None;
    float BufferedAt = -10.f;
    int32 BufferedJumpCount = 0;
    TWeakObjectPtr<const UInputAction> Actions[5];
    TWeakObjectPtr<UInputComponent> BoundTo;
};
FCounterFeel GFeel;

bool ReadBoolProp(const UObject* O, FName Name)
{
    const FBoolProperty* P = O ? FindFProperty<FBoolProperty>(O->GetClass(), Name) : nullptr;
    return P && P->GetPropertyValue_InContainer(O);
}
float ReadFloatProp(const UObject* O, FName Name)
{
    const FNumericProperty* P = O ? FindFProperty<FNumericProperty>(O->GetClass(), Name) : nullptr;
    return P ? (float)P->GetFloatingPointPropertyValue(P->ContainerPtrToValuePtr<void>(O)) : 0.f;
}
FVector ReadVectorProp(const UObject* O, FName Name)
{
    const FStructProperty* P = O ? FindFProperty<FStructProperty>(O->GetClass(), Name) : nullptr;
    return (P && P->Struct == TBaseStructure<FVector>::Get()) ? *P->ContainerPtrToValuePtr<FVector>(O) : FVector::ZeroVector;
}
int32 ReadArrayNum(const UObject* O, FName Name)
{
    const FArrayProperty* P = O ? FindFProperty<FArrayProperty>(O->GetClass(), Name) : nullptr;
    return P ? FScriptArrayHelper(P, P->ContainerPtrToValuePtr<void>(O)).Num() : 0;
}

// Speed over the dash, as a factor of the average speed (the area under the curve is 1, so distance and duration stay the same):
// a hard snap at the start, then it eases out, so the slash slows down right where the enemy is.
float TempoFactor(float U)
{
    const float X = 1.f - FMath::Clamp(U, 0.f, 1.f);
    return 1.875f * (.2f + X * X);
}

// Listens (next to the Blueprint events) for jump / dash / parry / counter-dash presses made while the counter-dash still flies.
void BindFeelBuffer(ACharacter* H)
{
    UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(H->InputComponent);
    if (!EIC || GFeel.BoundTo.Get() == EIC) return;
    GFeel.BoundTo = EIC;
    struct FDef { const TCHAR* Path; EBuffered Which; };
    const FDef Defs[] = {
        { TEXT("/Game/_Game/Input/IA_Jump.IA_Jump"), EBuffered::Jump },
        { TEXT("/Game/_Game/Input/IA_Dash.IA_Dash"), EBuffered::Dash },
        { TEXT("/Game/_Game/Input/IA_Parry.IA_Parry"), EBuffered::Parry },
        { TEXT("/Game/_Game/Input/IA_CounterDash.IA_CounterDash"), EBuffered::Counter } };
    for (const FDef& D : Defs)
    {
        const UInputAction* A = LoadObject<UInputAction>(nullptr, D.Path);
        if (!A) continue;
        GFeel.Actions[(int32)D.Which] = A;
        const EBuffered Which = D.Which;
        const TWeakObjectPtr<ACharacter> WeakH = H;
        EIC->BindActionInstanceLambda(A, ETriggerEvent::Started, [WeakH, Which](const FInputActionInstance&)
        {
            if (!GFeel.bActive || !WeakH.IsValid()) return;
            GFeel.Buffered = Which;
            GFeel.BufferedAt = WeakH->GetWorld()->GetTimeSeconds();
            GFeel.BufferedJumpCount = WeakH->JumpCurrentCount;
        });
    }
}

// Presses the buffered action once control is back (as if the player had pressed it now).
void ReplayBuffered(ACharacter* H, float Now)
{
    const EBuffered Which = GFeel.Buffered;
    GFeel.Buffered = EBuffered::None;
    if (Which == EBuffered::None || Now - GFeel.BufferedAt > InputBufferTime) return;
    // Skip it if the Blueprint already acted on that press (e.g. a jump that ended the dash).
    switch (Which)
    {
    case EBuffered::Jump: if (H->JumpCurrentCount != GFeel.BufferedJumpCount) return; break;
    case EBuffered::Parry: if (ReadBoolProp(H, TEXT("bIsParrying"))) return; break;
    default: if (ReadBoolProp(H, TEXT("bIsDashing"))) return; break;
    }
    const UInputAction* Action = GFeel.Actions[(int32)Which].Get();
    const APlayerController* PC = Cast<APlayerController>(H->GetController());
    UEnhancedInputLocalPlayerSubsystem* Sub = (PC && PC->GetLocalPlayer()) ? PC->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
    if (Action && Sub) Sub->InjectInputForAction(Action, FInputActionValue(true), {}, {});
}

void UpdateCounterFeel(ACharacter* H, UCharacterMovementComponent* Move, bool bCounterNow, float Now)
{
    BindFeelBuffer(H);
    if (bCounterNow)
    {
        if (!GFeel.bActive)
        {
            GFeel.bActive = true;
            GFeel.bHit = false;
            GFeel.Start = Now;
            GFeel.Speed = ReadFloatProp(H, TEXT("ActiveDashSpeed"));
            const float Dist = ReadFloatProp(H, TEXT("DashDistance"));
            GFeel.Duration = GFeel.Speed > 1.f ? FMath::Max(.02f, Dist / GFeel.Speed) : .15f;
            GFeel.Dir = ReadVectorProp(H, TEXT("DashDir")).GetSafeNormal();
            GFeel.Buffered = EBuffered::None;
            if (Move) Move->MaxFlySpeed = FMath::Max(Move->MaxFlySpeed, GFeel.Speed * 2.6f);
        }
        if (Move && Move->MovementMode == MOVE_Flying && !GFeel.Dir.IsNearlyZero())
            Move->Velocity = GFeel.Dir * (GFeel.Speed * TempoFactor((Now - GFeel.Start) / GFeel.Duration));
        if (ReadArrayNum(H, TEXT("DashHitActors")) > 0) GFeel.bHit = true;
    }
    else if (GFeel.bActive)
    {
        GFeel.bActive = false;
        // The dash makes sure the target is hit at its very end, so look at the hit list once more.
        if (ReadArrayNum(H, TEXT("DashHitActors")) > 0) GFeel.bHit = true;
        // Hit: a short push back out of the cut.
        if (GFeel.bHit && Move)
        {
            FVector Back = -GFeel.Dir; Back.Z = 0.f;
            if (Back.Normalize()) { Move->Velocity.X = Back.X * CounterRecoilSpeed; Move->Velocity.Y = Back.Y * CounterRecoilSpeed; }
        }
        ReplayBuffered(H, Now);
    }
}
}

UHeroMovementExtras::UHeroMovementExtras()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

ACharacter* UHeroMovementExtras::Hero() const { return Cast<ACharacter>(GetOwner()); }

bool UHeroMovementExtras::ReadBool(FName Name) const
{
    const AActor* Owner = GetOwner();
    const FBoolProperty* P = Owner ? FindFProperty<FBoolProperty>(Owner->GetClass(), Name) : nullptr;
    return P && P->GetPropertyValue_InContainer(Owner);
}

void UHeroMovementExtras::BeginPlay()
{
    Super::BeginPlay();
    if (ACharacter* H = Hero())
        if (UCharacterMovementComponent* Move = H->GetCharacterMovement())
        {
            // Read jump/move input before the movement component consumes it.
            Move->AddTickPrerequisiteComponent(this);
            bDefaultOrientToMovement = Move->bOrientRotationToMovement;
            bDefaultControllerRotation = Move->bUseControllerDesiredRotation;
            bHaveDefaults = true;
        }
}

void UHeroMovementExtras::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    ACharacter* H = Hero();
    if (!H) return;
    StateTime += DeltaTime;
    // Test input from the Parry.SimMove console command (lets automated tests "tap" a direction).
    if (GetWorld()->GetTimeSeconds() < SimMoveUntil) H->AddMovementInput(SimMoveDir, 1.f);
    switch (LedgeState)
    {
    case EHeroLedgeState::None: TryGrab(); break;
    case EHeroLedgeState::Grabbing:
    case EHeroLedgeState::Hanging: TickHanging(DeltaTime); break;
    default: TickClimb(DeltaTime); break;
    }
    UpdateLockOn(DeltaTime);
    UpdateTurnInPlace(DeltaTime);
    UpdateAirRules();
    UpdateParryFeel(DeltaTime);
    UpdateHangTilt(DeltaTime);
}

// ---------------------------------------------------------------- parry feel
// Test hook (Parry.FakeHit <delay> <final 0|1>): the next hero that ticks pretends to parry, then gets a parried hit after <delay> seconds.
namespace
{
struct FFakeParry { bool bArmed = false, bFinal = false; float Delay = 1.f, Fire = -1.f; double LogUntil = -1.0; } GFakeParry;
}

void UHeroMovementExtras::NotifyParryHit(AActor* From)
{
    ACharacter* H = Hero();
    if (!H) return;
    const double Now = FPlatformTime::Seconds();
    ++ParryHitCount;
    ParryHitReal = Now;
    ParryHitStopUntil = Now + FMath::Max(0.f, ParryHitStopTime);
    bParryResultPending = true;
    if (From)
    {
        FVector To = From->GetActorLocation() - H->GetActorLocation();
        To.Z = 0.f;
        if (!To.IsNearlyZero())
        {
            ParryTurnYaw = To.Rotation().Yaw;
            const float Delta = FMath::Abs(FRotator::NormalizeAxis(ParryTurnYaw - H->GetActorRotation().Yaw));
            ParryTurnSpeed = Delta / FMath::Max(.01f, ParryTurnTime);
            bParryTurning = Delta > .5f;
        }
    }
}

void UHeroMovementExtras::RemoveParryRecoil()
{
    if (ParryRecoilApplied.IsNearlyZero()) { ParryRecoilApplied = FVector::ZeroVector; return; }
    if (ACharacter* H = Hero())
        if (USkeletalMeshComponent* Mesh = H->GetMesh()) Mesh->AddRelativeLocation(-ParryRecoilApplied);
    ParryRecoilApplied = FVector::ZeroVector;
}

void UHeroMovementExtras::UpdateParryFeel(float Dt)
{
    ACharacter* H = Hero();
    USkeletalMeshComponent* Mesh = H ? H->GetMesh() : nullptr;
    if (!H || !Mesh) return;
    const double Now = FPlatformTime::Seconds();
    const float RealDt = FApp::GetDeltaTime();   // the slow motion of the parry must not slow these down

    if (GFakeParry.bArmed && GetWorld()->IsGameWorld())
    {
        const float WorldNow = GetWorld()->GetTimeSeconds();
        if (GFakeParry.Fire < 0.f)
        {
            GFakeParry.Fire = WorldNow + GFakeParry.Delay;
            if (FBoolProperty* P = FindFProperty<FBoolProperty>(H->GetClass(), TEXT("bIsParrying"))) P->SetPropertyValue_InContainer(H, true);
        }
        // Delay 0 = press and parried hit in the very same frame (the pose must still show).
        if (WorldNow >= GFakeParry.Fire)
        {
            if (GFakeParry.bFinal)
                if (FBoolProperty* P = FindFProperty<FBoolProperty>(H->GetClass(), TEXT("bCounterReady"))) P->SetPropertyValue_InContainer(H, true);
            AActor* Other = nullptr;
            for (TActorIterator<ACharacter> It(GetWorld()); It; ++It) if (*It != H) { Other = *It; break; }
            UHeroParryLibrary::ConsumeParry(H, Other);
            GFakeParry.bArmed = false;
            GFakeParry.LogUntil = Now + .5;
        }
    }
    if (Now < GFakeParry.LogUntil)
        UE_LOG(LogTemp, Display, TEXT("ParryFeel t=%.3f recoil=%.1f animRate=%.2f yaw=%.1f serial=%d partial=%d"), float(Now - ParryHitReal), ParryRecoilApplied.X, Mesh->GlobalAnimRateScale, H->GetActorRotation().Yaw, ParryResultSerial, bLastParryPartial ? 1 : 0);

    // Turn toward the attacker over ParryTurnTime.
    if (bParryTurning)
    {
        FRotator R = H->GetActorRotation();
        R.Yaw = FMath::FixedTurn(R.Yaw, ParryTurnYaw, ParryTurnSpeed * RealDt);
        if (FMath::Abs(FRotator::NormalizeAxis(ParryTurnYaw - R.Yaw)) < .5f) { R.Yaw = ParryTurnYaw; bParryTurning = false; }
        H->SetActorRotation(R);
    }

    // Which kind of parry was it? A final parry opens the counter window (bCounterReady) right away.
    if (bParryResultPending)
    {
        const bool bFinal = ReadBool(TEXT("bCounterReady"));
        if (bFinal || Now - ParryHitReal > .1)
        {
            bLastParryPartial = !bFinal;
            ++ParryResultSerial;
            bParryResultPending = false;
        }
    }

    // Hit stop: the pose freezes for a moment when the hit lands.
    const bool bStop = Now < ParryHitStopUntil;
    if (bStop && !bHitStopActive) { SavedAnimRate = Mesh->GlobalAnimRateScale; Mesh->GlobalAnimRateScale = 0.f; bHitStopActive = true; }
    else if (!bStop && bHitStopActive) { Mesh->GlobalAnimRateScale = SavedAnimRate; bHitStopActive = false; }

    // Recoil: the body is pushed back (mesh only, the capsule stays) and springs back.
    FVector Want = FVector::ZeroVector;
    const double T = Now - ParryHitReal;
    if (!IsOnLedge() && ParryRecoilDistance > 0.f && T >= 0.0 && T < ParryRecoilTime)
    {
        const float Peak = .04f;
        float K;
        if (T < Peak) K = FMath::Sin(float(T) / Peak * HALF_PI);
        else { const float U = FMath::Clamp((float(T) - Peak) / FMath::Max(.01f, ParryRecoilTime - Peak), 0.f, 1.f); K = 1.f - U * U * (3.f - 2.f * U); }
        Want = FVector(-ParryRecoilDistance * K, 0.f, 0.f);   // mesh space of the capsule: -X = away from where the hero looks
    }
    if (!Want.Equals(ParryRecoilApplied, .01f))
    {
        Mesh->AddRelativeLocation(Want - ParryRecoilApplied);
        ParryRecoilApplied = Want;
    }
}

// Parry.SimMove <X> <Y> <Seconds>: pushes movement input (world direction) on every playing hero for a while.
static void SimMove(const TArray<FString>& Args, UWorld* World)
{
    if (Args.Num() < 3) return;
    const FVector Dir(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), 0.f);
    for (TObjectIterator<UHeroMovementExtras> It; It; ++It)
    {
        UWorld* W = It->GetWorld();
        if (!W || !W->IsGameWorld()) continue;
        It->SimMoveDir = Dir.GetSafeNormal();
        It->SimMoveUntil = W->GetTimeSeconds() + FCString::Atof(*Args[2]);
        UE_LOG(LogTemp, Display, TEXT("ParrySim move %s dir=%s until=%.2f (now %.2f)"), *It->GetPathName(), *It->SimMoveDir.ToString(), It->SimMoveUntil, W->GetTimeSeconds());
    }
}
static FAutoConsoleCommandWithWorldAndArgs SimMoveCmd(TEXT("Parry.SimMove"), TEXT("Test: push movement input X Y for Seconds."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SimMove));

static void FakeHit(const TArray<FString>& Args, UWorld* World)
{
    GFakeParry.Delay = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 1.f;
    GFakeParry.bFinal = Args.Num() > 1 && FCString::Atoi(*Args[1]) != 0;
    GFakeParry.Fire = -1.f;
    GFakeParry.bArmed = true;
}
static FAutoConsoleCommandWithWorldAndArgs FakeHitCmd(TEXT("Parry.FakeHit"), TEXT("Test: next play session fakes a parried hit after <delay> s (<final> 1 = final parry)."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&FakeHit));

// ---------------------------------------------------------------- turn in place
void UHeroMovementExtras::UpdateTurnInPlace(float Dt)
{
    ACharacter* H = Hero();
    UCharacterMovementComponent* Move = H->GetCharacterMovement();
    if (!Move) return;
    const float Now = GetWorld()->GetTimeSeconds();
    const float Speed = FVector(H->GetVelocity().X, H->GetVelocity().Y, 0.f).Size();
    if (Speed < 20.f) LastStandTime = Now;
    const bool bAllowed = !bStrafing && !IsOnLedge() && !ReadBool(TEXT("bIsDashing")) && Move->IsMovingOnGround();

    FVector Input = H->GetPendingMovementInputVector();
    if (Input.IsNearlyZero()) Input = H->GetLastMovementInputVector();
    Input.Z = 0.f;

    if (!bTurningInPlace)
    {
        // Short tap from standing: the input points well away from where the hero looks.
        if (!bAllowed || Input.Size() < .1f || Now - LastStandTime > .15f) return;
        const float Delta = FMath::FindDeltaAngleDegrees(H->GetActorRotation().Yaw, Input.Rotation().Yaw);
        if (FMath::Abs(Delta) < TurnMinAngle) return;
        bTurningInPlace = true;
        TurnDir = FMath::Sign(Delta);
        TurnTargetYaw = Input.Rotation().Yaw;
        TurnStartTime = Now;
    }
    // Keep the target following the stick while it is held.
    if (Input.Size() >= .1f) TurnTargetYaw = Input.Rotation().Yaw;
    const float Left = FMath::FindDeltaAngleDegrees(H->GetActorRotation().Yaw, TurnTargetYaw);
    const bool bDone = !bAllowed || FMath::Abs(Left) < 2.f || Speed > TurnAbortSpeed || Now - TurnStartTime > 1.f;
    if (bDone)
    {
        bTurningInPlace = false;
        if (bHaveDefaults && !bStrafing) { Move->bOrientRotationToMovement = bDefaultOrientToMovement; Move->bUseControllerDesiredRotation = bDefaultControllerRotation; }
        return;
    }
    // Rotate at the turn-clip pace instead of snapping round, so the clip and the body turn together.
    // Neither the run direction nor the camera may turn the hero while the turn plays.
    Move->bOrientRotationToMovement = false;
    Move->bUseControllerDesiredRotation = false;
    const float Step = FMath::Clamp(Left, -TurnDegPerSec * Dt, TurnDegPerSec * Dt);
    H->SetActorRotation(FRotator(0.f, H->GetActorRotation().Yaw + Step, 0.f));
}

// ---------------------------------------------------------------- air rules (jumps / dash)
void UHeroMovementExtras::UpdateAirRules()
{
    ACharacter* H = Hero();
    UCharacterMovementComponent* Move = H->GetCharacterMovement();
    if (!Move) return;
    // Real ground check: the dash ends by switching to "walking" even in mid-air, which made the movement
    // component claim ground for a frame and refilled jumps and the air dash.
    const bool bDashing = ReadBool(TEXT("bIsDashing"));
    // Dashing up a slope has upward speed, which the ground check would read as being in the air.
    const bool bOnGround = IsOnGround() || (bDashing && bDashFollowsFloor);
    const bool bCounter = ReadBool(TEXT("bIsCounterDash"));
    const float Now = GetWorld()->GetTimeSeconds();

    // Counter-dash: the hero always looks the way it flies (the slash animation points forward), never with its back to the enemy.
    if (bDashing && bCounter)
    {
        FVector Dir = H->GetVelocity();
        Dir.Z = 0.f;
        if (Dir.SizeSquared() > 100.f * 100.f) H->SetActorRotation(FRotator(0.f, Dir.Rotation().Yaw, 0.f));
    }
    // Counter-dash tempo curve, recoil after the hit and the input buffer.
    UpdateCounterFeel(H, Move, bDashing && bCounter, Now);

    // The Blueprint (coyote time, landing) sets JumpMaxCount itself; remember its value unless it is ours.
    if (H->JumpMaxCount != WrittenMaxCount) BaseMaxCount = H->JumpMaxCount;

    if (bOnGround || IsOnLedge())
    {
        // Back on the ground (or holding a ledge): air budget refilled.
        AirJumpsUsed = 0;
        bAirDashUsed = false;
        if (WrittenMaxCount != INDEX_NONE) { H->JumpMaxCount = BaseMaxCount; WrittenMaxCount = INDEX_NONE; }
    }
    else
    {
        // Every movement-mode change (the dash switches to flying and back) resets the jump counter in Unreal,
        // and the dash-jump does that in the very same moment it jumps. So besides restoring the counter, the
        // allowed jump count is lowered: after a reset Unreal counts the fall as one jump, so with N jumps used
        // the max becomes Base - N + 1 (both with and without reset exactly the remaining jumps are possible).
        AirJumpsUsed = FMath::Max(AirJumpsUsed, H->JumpCurrentCount);
        if (H->JumpCurrentCount < AirJumpsUsed) H->JumpCurrentCount = AirJumpsUsed;
        // Only after a dash. Without one nothing resets Unreal's counter, so its own count and the Blueprint's
        // JumpMaxCount stay as they are: walking off a ledge and jumping inside the coyote time leaves the counter
        // at 2 with a max of 3 (the Blueprint already added the extra count for the missing ground jump), so exactly
        // one air jump is left. Lowering the max here took that air jump away.
        if (bAirDashUsed || bDashing)
        {
            // The coyote time's extra count is not a real jump, so it never counts into the base.
            constexpr int32 NormalJumpCount = 2;
            const int32 Want = FMath::Max(1, FMath::Min(BaseMaxCount, NormalJumpCount) - AirJumpsUsed + 1);
            H->JumpMaxCount = Want;
            WrittenMaxCount = Want;
        }
    }

    // A normal dash started in the air uses up the air dash until landing (checked by AirDashAllowed).
    if (bDashing && !bWasDashing)
    {
        LastDashStart = Now;
        if (!bWasOnGround && !bCounter) bAirDashUsed = true;
        bDashFollowsFloor = bWasOnGround;
    }
    if (!bDashing || bCounter) bDashFollowsFloor = false;
    if (bDashFollowsFloor) FollowSlope();
    bWasDashing = bDashing;
    bWasOnGround = bOnGround;
}

// The dash flies level, so on a slope it ended above the floor (downhill) or pushed into it (uphill).
// Tilt it along the floor below; on flat floors nothing changes. Past an edge it flies on level.
void UHeroMovementExtras::FollowSlope()
{
    ACharacter* H = Hero();
    UCharacterMovementComponent* Move = H->GetCharacterMovement();
    if (Move->MovementMode != MOVE_Flying) return;
    const FVector C = H->GetActorLocation();
    const float Reach = H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + Move->MaxStepHeight;
    FHitResult Floor;
    const FCollisionQueryParams Q(SCENE_QUERY_STAT(HeroDashFloor), false, H);
    // World static only: the dash passes through everything else (enemies, dynamic objects).
    const bool bFloor = GetWorld()->LineTraceSingleByObjectType(Floor, C, C - FVector(0, 0, Reach), FCollisionObjectQueryParams(ECC_WorldStatic), Q)
        && !Floor.bStartPenetrating && Floor.ImpactNormal.Z >= Move->GetWalkableFloorZ();
    if (!bFloor)
    {
        bDashFollowsFloor = false;
        Move->Velocity.Z = 0.f;
        return;
    }
    const FVector N = Floor.ImpactNormal;
    const FVector V = Move->Velocity;
    const float Rise = -(N.X * V.X + N.Y * V.Y) / N.Z;
    if (FMath::IsNearlyEqual(Rise, (float)V.Z, 1.f)) return;
    // Same speed, new direction.
    Move->Velocity = FVector(V.X, V.Y, Rise).GetSafeNormal() * V.Size();
}

// ---------------------------------------------------------------- lock-on strafe
void UHeroMovementExtras::UpdateLockOn(float Dt)
{
    ACharacter* H = Hero();
    UCharacterMovementComponent* Move = H->GetCharacterMovement();
    AActor* Target = nullptr;
    bool bLocked = false;
    for (UActorComponent* C : H->GetComponents())
    {
        if (!C || !C->GetClass()->GetName().Contains(TEXT("UniversalLockOn"))) continue;
        if (const FBoolProperty* P = FindFProperty<FBoolProperty>(C->GetClass(), TEXT("LockedOn"))) bLocked = P->GetPropertyValue_InContainer(C);
        if (const FObjectProperty* P = FindFProperty<FObjectProperty>(C->GetClass(), TEXT("TargetActor"))) Target = Cast<AActor>(P->GetObjectPropertyValue_InContainer(C));
        break;
    }
    bStrafing = bLocked && IsValid(Target) && !IsOnLedge() && !ReadBool(TEXT("bIsDashing"));
    if (Move && bHaveDefaults)
    {
        // While strafing the hero faces the target; the camera direction must not pull it round either.
        Move->bOrientRotationToMovement = bStrafing ? false : bDefaultOrientToMovement;
        Move->bUseControllerDesiredRotation = bStrafing ? false : bDefaultControllerRotation;
    }
    if (bStrafing)
    {
        FVector To = Target->GetActorLocation() - H->GetActorLocation();
        To.Z = 0.f;
        if (!To.IsNearlyZero())
        {
            const FRotator Want(0.f, To.Rotation().Yaw, 0.f);
            H->SetActorRotation(FMath::RInterpTo(H->GetActorRotation(), Want, Dt, LockFaceSpeed));
        }
    }
}

// ---------------------------------------------------------------- ledge
bool UHeroMovementExtras::FindLedge(const FVector& From, const FVector& Forward, FVector& OutWallPoint, FVector& OutNormal, float& OutTopZ, float ProbeRadius) const
{
    UWorld* W = GetWorld();
    ACharacter* H = Hero();
    if (!W || !H) return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(HeroLedge), false, H);
    const float Radius = H->GetCapsuleComponent()->GetScaledCapsuleRadius();
    FVector Fwd = Forward; Fwd.Z = 0.f;
    if (!Fwd.Normalize()) return false;
    // Everything is grabbable unless the actor carries the tag NoGrab.
    const auto MayGrab = [](const FHitResult& Hit)
    {
        return !Hit.GetActor() || !Hit.GetActor()->ActorHasTag(TEXT("NoGrab"));
    };
    // Wall in front, probed at a few heights so short and tall ledges both register.
    FHitResult Wall;
    bool bWall = false;
    // (A fat probe instead of a hairline, so corners and narrow spots do not slip through.)
    for (float Up : {MaxLedgeAboveCenter - 20.f, 100.f, 60.f, 30.f, MinLedgeAboveCenter})
    {
        const FVector S = From + FVector(0, 0, Up);
        const FVector E = S + Fwd * (Radius + GrabReach);
        const bool bHit = ProbeRadius > 0.f
            ? W->SweepSingleByChannel(Wall, S, E, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(ProbeRadius), Q)
            : W->LineTraceSingleByChannel(Wall, S, E, ECC_Visibility, Q);
        if (bHit && !Wall.bStartPenetrating && MayGrab(Wall)) { bWall = true; break; }
    }
    if (!bWall || FMath::Abs(Wall.ImpactNormal.Z) > .3f) return false;
    FVector N = Wall.ImpactNormal; N.Z = 0.f; N.Normalize();
    // Top surface just behind the wall face (a second, shallower try for thin ledges).
    FHitResult Top;
    bool bTop = false;
    for (const float Depth : {15.f, 6.f})
    {
        const FVector TopStart = Wall.ImpactPoint - N * Depth;
        const FVector A(TopStart.X, TopStart.Y, From.Z + MaxLedgeAboveCenter + 40.f);
        const FVector B(TopStart.X, TopStart.Y, From.Z + MinLedgeAboveCenter - 20.f);
        if (W->LineTraceSingleByChannel(Top, A, B, ECC_Visibility, Q) && !Top.bStartPenetrating && Top.ImpactNormal.Z >= .7f && MayGrab(Top)) { bTop = true; break; }
    }
    if (!bTop) return false;
    const float Above = Top.ImpactPoint.Z - From.Z;
    if (Above < MinLedgeAboveCenter - 15.f || Above > MaxLedgeAboveCenter) return false;
    OutWallPoint = Wall.ImpactPoint;
    OutNormal = N;
    OutTopZ = Top.ImpactPoint.Z;
    return true;
}

void UHeroMovementExtras::TryGrab()
{
    ACharacter* H = Hero();
    UCharacterMovementComponent* Move = H->GetCharacterMovement();
    if (!Move || !Move->IsFalling() || ReadBool(TEXT("bIsDashing"))) return;
    if (GetWorld()->GetTimeSeconds() - ReleasedAt < RegrabDelay) return;
    // Search directions, best first: where the player pushes (against the wall), where the hero flies, where it looks.
    TArray<FVector, TInlineAllocator<3>> Dirs;
    FVector PushIn = H->GetPendingMovementInputVector();
    if (PushIn.IsNearlyZero()) PushIn = H->GetLastMovementInputVector();
    PushIn.Z = 0.f;
    if (PushIn.Size() > .1f) Dirs.Add(PushIn.GetSafeNormal());
    const FVector Vel2D(H->GetVelocity().X, H->GetVelocity().Y, 0.f);
    if (Vel2D.Size() > 100.f) Dirs.Add(Vel2D.GetSafeNormal());
    Dirs.Add(H->GetActorForwardVector());
    FVector WallPoint = FVector::ZeroVector, N = FVector::ZeroVector; float TopZ = 0.f;
    bool bFound = false;
    for (const FVector& D : Dirs)
        if (FindLedge(H->GetActorLocation(), D, WallPoint, N, TopZ, 12.f)) { bFound = true; break; }
    if (!bFound) return;
    const float Radius = H->GetCapsuleComponent()->GetScaledCapsuleRadius();
    FVector Hang = WallPoint + N * (Radius + HangWallGap);
    Hang.Z = TopZ - HangBelowLedge;
    LedgeNormal = N;
    LedgeTopZ = TopZ;
    Move->StopMovementImmediately();
    Move->SetMovementMode(MOVE_None);
    H->SetActorLocation(Hang, false, nullptr, ETeleportType::TeleportPhysics);
    H->SetActorRotation(FRotator(0.f, (-N).Rotation().Yaw, 0.f));
    ShimmyDir = 0.f;
    SetState(GrabTime > 0.f ? EHeroLedgeState::Grabbing : EHeroLedgeState::Hanging);
}

void UHeroMovementExtras::ReleaseLedge()
{
    ACharacter* H = Hero();
    if (!H) return;
    if (UCharacterMovementComponent* Move = H->GetCharacterMovement())
        if (Move->MovementMode == MOVE_None) Move->SetMovementMode(MOVE_Falling);
    ShimmyDir = 0.f;
    ReleasedAt = GetWorld()->GetTimeSeconds();
    SetState(EHeroLedgeState::None);
}

void UHeroMovementExtras::TickHanging(float Dt)
{
    ACharacter* H = Hero();
    UCharacterMovementComponent* Move = H->GetCharacterMovement();
    // Something else took over movement (dash, knockback ...): let go.
    if (!Move || Move->MovementMode != MOVE_None) { ShimmyDir = 0.f; ReleasedAt = GetWorld()->GetTimeSeconds(); SetState(EHeroLedgeState::None); return; }
    Move->Velocity = FVector::ZeroVector;
    // This component ticks before the movement component, so this frame's input is still pending.
    FVector Input = H->GetPendingMovementInputVector();
    if (Input.IsNearlyZero()) Input = H->GetLastMovementInputVector();
    const bool bJump = H->bPressedJump;
    H->bPressedJump = false;
    // While the grab animation plays, only hang (the grab clip is lined up with the hang clip, no mesh shift needed).
    if (LedgeState == EHeroLedgeState::Grabbing)
    {
        if (StateTime >= GrabTime) SetState(EHeroLedgeState::Hanging);
        return;
    }

    // The move input arrives camera-relative; turn it back into stick/key axes (forward = W, right = D),
    // so on the ledge A/D always shimmy and S always lets go, no matter where the camera looks.
    const FRotator CamYaw(0.f, H->GetControlRotation().Yaw, 0.f);
    const float InFwd = FVector::DotProduct(Input, FRotationMatrix(CamYaw).GetUnitAxis(EAxis::X));
    const float InRight = FVector::DotProduct(Input, FRotationMatrix(CamYaw).GetUnitAxis(EAxis::Y));
    // S / stick back = let go.
    if (InFwd < -.6f) { ReleaseLedge(); return; }
    // Jump = climb up onto the ledge.
    if (bJump && StateTime > .15f)
    {
        const float HalfHeight = H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const float Radius = H->GetCapsuleComponent()->GetScaledCapsuleRadius();
        ClimbFrom = H->GetActorLocation();
        ClimbTo = ClimbFrom - LedgeNormal * ClimbForward;
        ClimbTo.Z = LedgeTopZ + HalfHeight + 2.f;
        // Only climb if the capsule fits on top.
        FCollisionQueryParams Q(SCENE_QUERY_STAT(HeroClimb), false, H);
        const bool bBlocked = GetWorld()->OverlapBlockingTestByChannel(ClimbTo, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, HalfHeight), Q);
        if (!bBlocked)
        {
            ShimmyDir = 0.f;
            // The mesh stays where it is and plays the climb with its own (original) motion,
            // while the capsule (and camera) take a clean path: straight up, then over the edge.
            if (USkeletalMeshComponent* Mesh = H->GetMesh())
            {
                // Start from the untilted hang pose; the lean fades out during the first moments of the climb.
                MeshRelative = HangTiltHaveRest ? HangTiltRestLoc : Mesh->GetRelativeLocation();
                MeshWorldDuringClimb = H->GetRootComponent()->GetComponentTransform().TransformPosition(MeshRelative);
            }
            SetState(EHeroLedgeState::ClimbUp);
            return;
        }
    }
    // Shimmy along the edge with A/D, only while the edge continues straight.
    const FVector Right = H->GetActorRightVector();
    const float Side = InRight;
    ShimmyDir = 0.f;
    if (FMath::Abs(Side) > .3f)
    {
        const float Dir = FMath::Sign(Side);
        const FVector Step = Right * Dir * ShimmySpeed * Dt;
        // Probe a bit ahead of the capsule edge so we stop before running off the ledge or into a corner.
        const float Radius = H->GetCapsuleComponent()->GetScaledCapsuleRadius();
        const FVector Probe = H->GetActorLocation() + Right * Dir * (Radius + 10.f) + Step;
        FVector WallPoint, N; float TopZ;
        const FVector ProbeCenter(Probe.X, Probe.Y, LedgeTopZ - HangBelowLedge);
        const bool bEdge = FindLedge(ProbeCenter, -LedgeNormal, WallPoint, N, TopZ)
            && FVector::DotProduct(N, LedgeNormal) > FMath::Cos(FMath::DegreesToRadians(StraightEdgeAngle))
            && FMath::Abs(TopZ - LedgeTopZ) < 12.f;
        // Nothing in the way to the side (the capsule touches the wall, so no sweep; a side trace instead).
        FHitResult SideHit;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(HeroShimmy), false, H);
        const FVector C = H->GetActorLocation();
        const bool bBlocked = GetWorld()->LineTraceSingleByChannel(SideHit, C, C + Right * Dir * (Radius + 15.f), ECC_Visibility, Q);
        if (bEdge && !bBlocked)
        {
            H->SetActorLocation(C + Step, false, nullptr, ETeleportType::TeleportPhysics);
            ShimmyDir = Dir;
        }
    }
}

void UHeroMovementExtras::TickClimb(float Dt)
{
    ACharacter* H = Hero();
    UCharacterMovementComponent* Move = H->GetCharacterMovement();
    if (Move) Move->Velocity = FVector::ZeroVector;
    H->bPressedJump = false;
    if (LedgeState == EHeroLedgeState::ClimbUp)
    {
        const float A = FMath::Clamp(StateTime / FMath::Max(.05f, ClimbUpTime), 0.f, 1.f);
        const float UpA = FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp(A / .65f, 0.f, 1.f), 2.f);
        const float OverA = FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp((A - .65f) / .35f, 0.f, 1.f), 2.f);
        FVector P = FMath::Lerp(ClimbFrom, ClimbTo, OverA);
        P.Z = FMath::Lerp(ClimbFrom.Z, ClimbTo.Z, UpA);
        H->SetActorLocation(P, false, nullptr, ETeleportType::TeleportPhysics);
        // The mesh stays where the hang pose was (climb clip is lined up with the hang clip).
        if (USkeletalMeshComponent* Mesh = H->GetMesh()) Mesh->SetWorldLocation(MeshWorldDuringClimb);
        if (A >= 1.f)
        {
            if (USkeletalMeshComponent* Mesh = H->GetMesh())
            {
                // Where the pelvis ends after the climb; the stand-up clip starts with its pelvis (0.004, 0.013, 0.508)
                // in mesh space. The difference is faded out while standing up instead of popping.
                const FName Hips = Mesh->GetBoneIndex(TEXT("Hips")) != INDEX_NONE ? FName(TEXT("Hips")) : FName(TEXT("pelvis"));
                const FVector EndHips = Mesh->GetBoneLocation(Hips);
                FTransform HomeT = Mesh->GetComponentTransform();
                HomeT.SetLocation(H->GetActorTransform().TransformPosition(MeshRelative));
                StandFixOffset = EndHips - HomeT.TransformPosition(FVector(.0043f, .0134f, .5075f));
            }
            SetState(EHeroLedgeState::StandUp);
        }
    }
    else if (StateTime < StandUpTime)
    {
        // Slide the mesh back under the capsule while standing up (same time as the clip crossfade and a bit more).
        if (USkeletalMeshComponent* Mesh = H->GetMesh())
        {
            const float B = FMath::Clamp(StateTime / .25f, 0.f, 1.f);
            const FVector Home = H->GetActorTransform().TransformPosition(MeshRelative);
            Mesh->SetWorldLocation(Home + StandFixOffset * (1.f - FMath::InterpEaseInOut(0.f, 1.f, B, 2.f)));
        }
    }
    else
    {
        if (USkeletalMeshComponent* Mesh = H->GetMesh()) Mesh->SetRelativeLocation(MeshRelative);
        if (Move) Move->SetMovementMode(MOVE_Walking);
        ReleasedAt = GetWorld()->GetTimeSeconds();
        SetState(EHeroLedgeState::None);
    }
}

// While hanging, the body leans away from the wall around the hands (hands stay on the edge, the feet leave the wall).
void UHeroMovementExtras::UpdateHangTilt(float Dt)
{
    ACharacter* H = Hero();
    USkeletalMeshComponent* Mesh = H ? H->GetMesh() : nullptr;
    if (!Mesh) return;
    const bool bClimb = LedgeState == EHeroLedgeState::ClimbUp || LedgeState == EHeroLedgeState::StandUp;
    // The untilted placement of the mesh, remembered while nothing leans yet.
    if (HangTilt <= 0.f && !bClimb)
    {
        HangTiltRestLoc = Mesh->GetRelativeLocation();
        HangTiltRestRot = Mesh->GetRelativeRotation();
        HangTiltHaveRest = true;
    }
    if (!HangTiltHaveRest) return;
    const float Before = HangTilt;
    const float Target = LedgeState == EHeroLedgeState::Hanging ? 1.f : 0.f;
    HangTilt = FMath::FInterpConstantTo(HangTilt, Target, Dt, Target > HangTilt ? 1.f / HangTiltInTime : 1.f / HangTiltOutTime);
    if (HangTilt <= 0.f)
    {
        if (Before > 0.f)
        {
            Mesh->SetRelativeRotation(HangTiltRestRot);
            if (!bClimb) Mesh->SetRelativeLocation(HangTiltRestLoc);
        }
        return;
    }
    const FTransform Cap = H->GetRootComponent()->GetComponentTransform();
    const FVector BaseLoc = bClimb ? Mesh->GetComponentLocation() : Cap.TransformPosition(HangTiltRestLoc);
    const FQuat BaseRot = Cap.GetRotation() * HangTiltRestRot.Quaternion();
    // Pivot: the hands, on the edge at the wall face.
    const float Radius = H->GetCapsuleComponent()->GetScaledCapsuleRadius();
    FVector Pivot = H->GetActorLocation() - LedgeNormal * Radius;
    Pivot.Z = LedgeTopZ;
    const FVector Axis = FVector::CrossProduct(LedgeNormal, FVector::UpVector).GetSafeNormal();
    if (Axis.IsNearlyZero()) return;
    const FQuat Q(Axis, FMath::DegreesToRadians(HangTiltDegrees) * FMath::InterpEaseInOut(0.f, 1.f, HangTilt, 2.f));
    Mesh->SetWorldLocationAndRotation(Pivot + Q.RotateVector(BaseLoc - Pivot), Q * BaseRot);
}

bool UHeroMovementExtras::IsOnGround() const
{
    const ACharacter* H = Hero();
    const UCharacterMovementComponent* Move = H ? H->GetCharacterMovement() : nullptr;
    if (!Move || Move->Velocity.Z > 50.f) return false;
    // Short trace below the capsule bottom: walkable floor there = on the ground, whatever the movement mode says.
    const float Half = H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const float Radius = H->GetCapsuleComponent()->GetScaledCapsuleRadius();
    const FVector C = H->GetActorLocation();
    FCollisionQueryParams Q(SCENE_QUERY_STAT(HeroGround), false, H);
    // Center and four points near the capsule edge, so standing on a ledge edge still counts.
    for (const FVector& O : {FVector::ZeroVector, FVector(Radius * .7f, 0, 0), FVector(-Radius * .7f, 0, 0), FVector(0, Radius * .7f, 0), FVector(0, -Radius * .7f, 0)})
    {
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit, C + O, C + O - FVector(0, 0, Half + 12.f), ECC_Visibility, Q) && Hit.ImpactNormal.Z > .7f)
            return true;
    }
    return false;
}

bool UHeroParryLibrary::AirDashAllowed(ACharacter* InHero)
{
    const UHeroMovementExtras* X = InHero ? InHero->FindComponentByClass<UHeroMovementExtras>() : nullptr;
    if (!X) return true;
    // Starting a dash from the ground is always fine; in the air only once per air time.
    return X->IsOnGround() || !X->bAirDashUsed;
}

// ---------------------------------------------------------------- parry helper
void UHeroParryLibrary::ConsumeParry(ACharacter* InHero, AActor* From)
{
    if (!InHero) return;
    if (FBoolProperty* P = FindFProperty<FBoolProperty>(InHero->GetClass(), TEXT("bIsParrying")))
        P->SetPropertyValue_InContainer(InHero, false);
    // Turn, recoil and hit stop run in the movement component (smooth instead of snapping).
    if (UHeroMovementExtras* X = InHero->FindComponentByClass<UHeroMovementExtras>())
    {
        X->NotifyParryHit(From);
        return;
    }
    if (From)
    {
        if (UBossAppearance* Boss = From->FindComponentByClass<UBossAppearance>())
            Boss->PlayParry(InHero);
        FVector To = From->GetActorLocation() - InHero->GetActorLocation();
        To.Z = 0.f;
        if (!To.IsNearlyZero()) InHero->SetActorRotation(FRotator(0.f, To.Rotation().Yaw, 0.f));
    }
}
