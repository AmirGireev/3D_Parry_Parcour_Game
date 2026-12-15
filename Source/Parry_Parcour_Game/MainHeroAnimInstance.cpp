#include "MainHeroAnimInstance.h"
#include "HeroMovementExtras.h"
#include "Animation/AnimSequence.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/UnrealType.h"
#include "HAL/IConsoleManager.h"
#include "HeroKatanaComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "DrawDebugHelpers.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"

// Counter-dash slash tuning (all switchable live in the console):
static TAutoConsoleVariable<int32> CVarSlashTrail(TEXT("Hero.SlashTrail"), 1, TEXT("1 = draw a light trail behind the katana during the counter-dash slash (0 = off)."));

static TAutoConsoleVariable<int32> CVarTestGlow(TEXT("Hero.TestGlow"), 0, TEXT("Test: 1 = show the power-up blade glow without a real power-up."));

namespace
{
// One hero only: the state of the slash effects lives here (reset in NativeInitializeAnimation).
bool GHaveTrail = false;
FVector GLastTip = FVector::ZeroVector;

// Light trail: one single line along the path of the katana tip. Debug lines only, easy to switch off (Hero.SlashTrail 0).
void SampleSlashTrail(const ACharacter* Hero)
{
#if ENABLE_DRAW_DEBUG
    const UHeroKatanaComponent* Katana = Hero->FindComponentByClass<UHeroKatanaComponent>();
    const USkeletalMeshComponent* Mesh = Hero->GetMesh();
    if (!Katana || !Mesh || !Katana->GetStaticMesh() || !Hero->GetWorld()) { GHaveTrail = false; return; }
    const FBox B = Katana->GetStaticMesh()->GetBoundingBox();
    const FTransform T = Katana->GetComponentTransform();
    const FVector EndA = T.TransformPosition(FVector(0.f, 0.f, B.Min.Z));
    const FVector EndB = T.TransformPosition(FVector(0.f, 0.f, B.Max.Z));
    const FVector Hand = Mesh->GetBoneLocation(TEXT("RightHand"));
    const FVector Tip = FVector::DistSquared(EndA, Hand) > FVector::DistSquared(EndB, Hand) ? EndA : EndB;
    if (GHaveTrail)
    {
        const FColor Col(185, 40, 45); // muted red: stands out from the gold afterimages without shouting
        DrawDebugLine(Hero->GetWorld(), GLastTip, Tip, Col, false, .3f, 0, 3.f);
    }
    GLastTip = Tip; GHaveTrail = true;
#endif
}

// Power-up (double damage on the next counter-dash): the katana blade glows red while it lasts.
void UpdateBladeGlow(const ACharacter* Hero)
{
    UHeroKatanaComponent* Katana = Hero ? Hero->FindComponentByClass<UHeroKatanaComponent>() : nullptr;
    if (!Katana) return;
    bool bPowered = false;
    if (const FNumericProperty* P = FindFProperty<FNumericProperty>(Hero->GetClass(), TEXT("PowerUntil")))
        if (const UWorld* W = Hero->GetWorld())
            bPowered = W->GetTimeSeconds() < P->GetFloatingPointPropertyValue(P->ContainerPtrToValuePtr<void>(Hero));
    if (CVarTestGlow.GetValueOnGameThread() > 0) bPowered = true;
    // M_Katana has a "Glow" parameter (red pulsing emissive); overlay materials do not render on this static mesh.
    UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Katana->GetMaterial(0));
    if (!Mid)
    {
        if (!bPowered) return; // nothing to turn off yet
        Mid = Katana->CreateAndSetMaterialInstanceDynamic(0);
    }
    if (Mid) Mid->SetScalarParameterValue(TEXT("Glow"), bPowered ? 1.f : 0.f);
}
}

extern FName GCombatOverlayKeepRoot; // defined in CombatPreviewAnimInstance.cpp
extern FVector GCombatKatanaTipLocal;
extern bool GCombatKatanaTipValid;

// Where the katana tip sits in the space of the right hand bone (the parry pose uses it to keep the tip in place while the hand moves).
static void UpdateKatanaTip(const ACharacter* Hero)
{
    GCombatKatanaTipValid = false;
    const UHeroKatanaComponent* Katana = Hero ? Hero->FindComponentByClass<UHeroKatanaComponent>() : nullptr;
    const USkeletalMeshComponent* Mesh = Hero ? Hero->GetMesh() : nullptr;
    if (!Katana || !Mesh || !Katana->GetStaticMesh() || Katana->GetAttachParent() != Mesh) return;
    const FName Bone = Katana->GetAttachSocketName();
    if (Mesh->GetBoneIndex(Bone) == INDEX_NONE) return;
    const FBox B = Katana->GetStaticMesh()->GetBoundingBox();
    const FTransform T = Katana->GetComponentTransform();
    const FVector EndA = T.TransformPosition(FVector(0.f, 0.f, B.Min.Z));
    const FVector EndB = T.TransformPosition(FVector(0.f, 0.f, B.Max.Z));
    const FTransform HandWorld = Mesh->GetSocketTransform(Bone, RTS_World);
    // The tip is the end of the blade that is farther from the hand.
    const FVector Tip = FVector::DistSquared(EndA, HandWorld.GetLocation()) > FVector::DistSquared(EndB, HandWorld.GetLocation()) ? EndA : EndB;
    GCombatKatanaTipLocal = HandWorld.InverseTransformPosition(Tip); // includes the mesh scale -> skeleton units
    GCombatKatanaTipValid = true;
}
static TAutoConsoleVariable<float> CVarAirDashBlendIn(TEXT("Hero.AirDashBlendIn"), .3f, TEXT("Air dash pose: seconds to fade from the previous pose into the leaping pose. Longer = the pose is reached later (and held for less of the dash)."));
static TAutoConsoleVariable<float> CVarAirDashBlendOut(TEXT("Hero.AirDashBlendOut"), .35f, TEXT("Air dash pose: seconds to fade from the leaping pose back to the normal pose after the dash."));
static TAutoConsoleVariable<float> CVarTestSlash(TEXT("Hero.TestSlashAt"), 0.f, TEXT("Test: fake a counter-dash this many seconds after the anim instance started (0 = off)."));

namespace
{
enum EClip { Idle, Walk, Run, JumpStart, Fall, Land, DoubleJump, Dash, Parry,
             TurnL, TurnR, StrafeLWalk, StrafeRWalk, StrafeLRun, StrafeRRun, HangShimmy, HangToCrouch, CrouchToStand, JumpToHang, Roll, Slash, Stop, AirDash, Count };

// A normal dash that started in the air plays the leaping pose (one hero only, reset in NativeInitializeAnimation).
bool GDashFromAir = false;

// Run-to-stop (one hero only, reset in NativeInitializeAnimation): plays once when the run key is let go at running speed.
bool GRunLast = false, GStopping = false;
float GStopStart = 0.f;
constexpr float StopRate = 1.5f;       // the clip is sped up a little, the hero brakes quickly
constexpr float StopMinSpeed = 300.f;  // slower than this there is nothing to brake from

// The counter-dash slash clip (trimmed to the cut itself) is sped up to fit this many seconds.
constexpr float CounterSlashTime = .25f;

bool ReadBool(const UObject* Owner, FName Name)
{
    const FBoolProperty* P = Owner ? FindFProperty<FBoolProperty>(Owner->GetClass(), Name) : nullptr;
    return P && P->GetPropertyValue_InContainer(Owner);
}
float ReadFloat(const UObject* Owner, FName Name, float Default)
{
    const FNumericProperty* P = Owner ? FindFProperty<FNumericProperty>(Owner->GetClass(), Name) : nullptr;
    return (P && P->IsFloatingPoint()) ? (float)P->GetFloatingPointPropertyValue(P->ContainerPtrToValuePtr<void>(Owner)) : Default;
}
}

// Crossfade time per clip change: actions cut in quickly, settling movements fade in softly.
float UMainHeroAnimInstance::GetBlendTime(const UAnimSequence* From, const UAnimSequence* To) const
{
    if (Clips.Num() < Count) return .12f;
    auto Is = [this](const UAnimSequence* C, int32 I) { return C && Clips[I].Get() == C; };
    if (Is(To, AirDash)) return FMath::Max(.01f, CVarAirDashBlendIn.GetValueOnAnyThread());
    for (const int32 Action : {(int32)JumpStart, (int32)Dash, (int32)Slash, (int32)Roll, (int32)DoubleJump, (int32)Parry})
        if (Is(To, Action)) return .05f;
    if (Is(From, AirDash)) return FMath::Max(.01f, CVarAirDashBlendOut.GetValueOnAnyThread());
    if (Is(To, Land)) return .06f;
    if (Is(To, Stop)) return .08f;
    if (Is(To, Fall)) return Is(From, DoubleJump) ? .25f : Is(From, JumpStart) ? .1f : .14f;
    if (Is(From, Stop)) return Is(To, Run) ? .1f : .2f;
    if (Is(From, Land)) return .15f;
    if (Is(To, TurnL) || Is(To, TurnR) || Is(From, TurnL) || Is(From, TurnR)) return .1f;
    if ((Is(From, Walk) && Is(To, Run)) || (Is(From, Run) && Is(To, Walk))) return .2f;
    if (Is(To, Idle)) return .18f;
    if (Is(From, Idle)) return .16f;
    return .12f;
}

// Walk and run cycles start at about the same step (left foot passing), so the phase carries over 1:1.
bool UMainHeroAnimInstance::GetSyncPhase(const UAnimSequence* From, const UAnimSequence* To, float& OutShift) const
{
    if (Clips.Num() < Count) return false;
    const bool bWalkRun = (From == Clips[Walk].Get() && To == Clips[Run].Get()) || (From == Clips[Run].Get() && To == Clips[Walk].Get());
    OutShift = 0.f;
    return bWalkRun;
}

void UMainHeroAnimInstance::NativeInitializeAnimation()
{
    Super::NativeInitializeAnimation();
    GHaveTrail = false;
    Clips.Reset();
    GRunLast = GStopping = false;
    GDashFromAir = false;
    for (const TCHAR* Name : {TEXT("Idle"), TEXT("Walk"), TEXT("RunFast"), TEXT("JumpUp"), TEXT("FallLoop"), TEXT("LandSoft"), TEXT("FrontFlip"), TEXT("Dash"), TEXT("Parry"),
                              TEXT("TurnLeft"), TEXT("TurnRight"), TEXT("StrafeLeftWalk"), TEXT("StrafeRightWalk"), TEXT("StrafeLeftRun"), TEXT("StrafeRightRun"),
                              TEXT("HangShimmy"), TEXT("HangToCrouch"), TEXT("CrouchToStand"), TEXT("JumpToHang"), TEXT("Roll54"), TEXT("ThrustSlash"), TEXT("RunStop"), TEXT("AirDash")})
    {
        // The parry pose is the original Parry clip; the other parry clips (BlockStart, Parry1, ParryMixamo, ...) stay in the project unused.
        Clips.Add(LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/_Game/Art/Main/Anims/Anim_Main_%s.Anim_Main_%s"), Name, Name)));
    }
    // Upper-body layer starts at the first spine bone (UE mannequin "spine_01", Mixamo "Spine").
    OverlayRoot = TEXT("spine_01");
    if (const USkeletalMeshComponent* Mesh = GetSkelMeshComponent())
        if (Mesh->GetBoneIndex(OverlayRoot) == INDEX_NONE) OverlayRoot = TEXT("Spine");
    // The parry pose must not move the head/face: neck and everything above it keep the normal (idle/run) pose.
    GCombatOverlayKeepRoot = TEXT("neck_01");
    if (const USkeletalMeshComponent* Mesh = GetSkelMeshComponent())
        if (Mesh->GetBoneIndex(GCombatOverlayKeepRoot) == INDEX_NONE) GCombatOverlayKeepRoot = TEXT("Neck");
    PlayClip(Clips[Idle], true);
}

void UMainHeroAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
    Super::NativeUpdateAnimation(DeltaSeconds);
    const ACharacter* Hero = Cast<ACharacter>(TryGetPawnOwner());
    if (!Hero || Clips.Num() < Count) return;
    Clock += DeltaSeconds;
    bSnapNextClip = false;
    // The hero always holds the katana in the right hand.
    // Fist from the sprint (dash) clip, where the hand already holds the weapon.
    GripPoseClip = Clips.IsValidIndex(Dash) ? Clips[Dash] : nullptr;
    GripPoseTime = 0.f;

    const UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
    const bool bFalling = Move && Move->IsFalling();
    // Test hook: Hero.TestSlashAt <seconds since the anim instance started> fakes a counter-dash for half a second.
    const float TestAt = CVarTestSlash.GetValueOnGameThread();
    const bool bTestSlash = TestAt > 0.f && Clock >= TestAt && Clock < TestAt + .5f;
    const bool bDashing = bTestSlash || ReadBool(Hero, TEXT("bIsDashing"));
    const float Speed = Hero->GetVelocity().Size2D();

    // Counter-dash slash.
    const bool bCounterNow = bDashing && (bTestSlash || ReadBool(Hero, TEXT("bIsCounterDash")));
    const float SlashRate = Clips[Slash] ? Clips[Slash]->GetPlayLength() / (CounterSlashTime * FMath::Max(.01f, FMath::Abs(Clips[Slash]->RateScale))) : 1.f;

    // Second jump in the air (Character jump count goes up while falling) -> backflip until landing.
    const int32 JumpCount = Hero->JumpCurrentCount;
    if (!bFalling) bDoubleJump = false;
    // Any jump in the air is a double jump. Walking off a ledge makes Unreal count the fall as a jump too, so a jump
    // from falling goes 0 -> 2 in one step. Within the coyote time that is still the first (ground) jump; once the
    // coyote time is over it is an air jump and gets the flip as well.
    const float CoyoteTime = ReadFloat(Hero, TEXT("CoyoteTime"), .2f);
    const bool bLateAirJump = bWasFalling && LastJumpCount == 0 && (Clock - AirStart) > CoyoteTime + .05f;
    // A jump from falling right at the edge (inside the coyote time) looks like a first jump at that moment, but the
    // game then grants no further jump: it already was the last one, i.e. the air jump. Shortly after such a jump,
    // "no jumps left" turns it into the flip. (A dash right before resets Unreal's counter, that is not an air jump.)
    if (bDashing) LastDashTime = Clock;
    if (bFalling && JumpCount >= 2 && LastJumpCount == 0 && !bLateAirJump && Clock - LastDashTime > .4f) FallJumpTime = Clock;
    const bool bOutOfJumps = !bDoubleJump && Clock - FallJumpTime < .25f && JumpCount >= Hero->JumpMaxCount;
    const bool bStartDoubleJump = bFalling && ((JumpCount >= 2 && JumpCount > LastJumpCount && (LastJumpCount >= 1 || bLateAirJump)) || bOutOfJumps);
    if (bStartDoubleJump)
    {
        bDoubleJump = true; DoubleJumpStart = Clock; FallJumpTime = -10.f;
        UE_LOG(LogTemp, Display, TEXT("AirJump flip: late=%d outOfJumps=%d airTime=%.2f count=%d max=%d"), bLateAirJump ? 1 : 0, bOutOfJumps ? 1 : 0, Clock - AirStart, JumpCount, Hero->JumpMaxCount);
    }
    // The backflip plays once (its own Rate Scale included), afterwards the normal fall takes over.
    // The clip ends in a landing crouch (hips drop in the last 3 frames); we leave it before that and fade into the fall.
    constexpr float FlipEndFraction = .88f;
    const float FlipLength = Clips[DoubleJump] ? FlipEndFraction * Clips[DoubleJump]->GetPlayLength() / FMath::Max(.01f, FMath::Abs(DoubleJumpRate * Clips[DoubleJump]->RateScale)) : 0.f;
    const bool bFlipping = bDoubleJump && Clock - DoubleJumpStart < FlipLength;
    LastJumpCount = JumpCount;

    // Leaving the ground: jump start when going up, straight into the fall loop when walking off a ledge.
    if (bFalling && !bWasFalling)
    {
        AirStart = Clock;
        StartLength = (Hero->GetVelocity().Z > 100.f && Clips[JumpStart]) ? Clips[JumpStart]->GetPlayLength() / FMath::Max(.01f, JumpStartRate * Clips[JumpStart]->RateScale) : 0.f;
    }
    // Touching down after a real fall: landing clip.
    if (!bFalling && bWasFalling && !bDashing)
    {
        LandStart = Clock;
        LandLength = Clips[Land] ? Clips[Land]->GetPlayLength() / FMath::Max(.01f, LandRate * Clips[Land]->RateScale) : 0.f;
    }

    const bool bLanding = !bFalling && Clock - LandStart < LandLength && !(Speed > IdleSpeed && Clock - LandStart > LandMinTime);

    // Turning: yaw change per second (positive = turning right).
    const float Yaw = Hero->GetActorRotation().Yaw;
    const float YawRate = bHaveYaw && DeltaSeconds > 0.f ? FMath::FindDeltaAngleDegrees(LastYaw, Yaw) / DeltaSeconds : 0.f;
    LastYaw = Yaw; bHaveYaw = true;

    const UHeroMovementExtras* Extras = Hero->FindComponentByClass<UHeroMovementExtras>();
    const EHeroLedgeState Ledge = Extras ? Extras->LedgeState : EHeroLedgeState::None;
    const bool bStrafing = Extras && Extras->bStrafing;

    if (Ledge != EHeroLedgeState::None)
    {
        const bool bNewState = (uint8)Ledge != LastLedge;
        if (Ledge == EHeroLedgeState::Grabbing && Clips[JumpToHang])
            PlayClip(Clips[JumpToHang], false, Clips[JumpToHang]->GetPlayLength() / FMath::Max(.05f, Extras->GrabTime), bNewState);
        else if (Ledge == EHeroLedgeState::Hanging)
        {
            // Shimmy clip forwards for one side, backwards for the other; frozen while hanging still.
            const float Dir = Extras->ShimmyDir;
            PlayClip(Clips[HangShimmy], true, Dir != 0.f ? ShimmyRate * Dir : 0.f, bNewState);
        }
        else if (Ledge == EHeroLedgeState::ClimbUp && Clips[HangToCrouch])
            PlayClip(Clips[HangToCrouch], false, Clips[HangToCrouch]->GetPlayLength() / FMath::Max(.05f, Extras->ClimbUpTime), bNewState);
        else if (Ledge == EHeroLedgeState::StandUp && Clips[CrouchToStand])
        {
            // Cut (no crossfade): the mesh jumps to the stand-up position this frame, a blend would drag the climb pose along.
            bSnapNextClip = bNewState;
            PlayClip(Clips[CrouchToStand], false, Clips[CrouchToStand]->GetPlayLength() / FMath::Max(.05f, Extras->StandUpTime), bNewState);
        }
        LastLedge = (uint8)Ledge;
        bWasFalling = false;
        bLimitArms = false;
        bOverlayActive = false;
        return;
    }
    LastLedge = (uint8)Ledge;

    // Normal dash (Shift) started on the ground: a roll instead of the sprint pose. It keeps playing for RollTime
    // seconds even after the short dash is over (the hero glides on with its momentum). Counter-dash and air dash
    // keep the sprint clip.
    const bool bDashStart = bDashing && !bWasDashing;
    if (bDashStart)
    {
        bDashRoll = Clips[Roll] && !bWasFalling && !bTestSlash && !ReadBool(Hero, TEXT("bIsCounterDash"));
        GDashFromAir = bWasFalling && !bTestSlash && !ReadBool(Hero, TEXT("bIsCounterDash"));
        RollStart = Clock;
    }
    bWasDashing = bDashing;
    if (bFalling) bDashRoll = false;
    const bool bRolling = bDashRoll && (bDashing || Clock - RollStart < RollTime);
    bool bPlayedStop = false;

    if (bRolling)
    {
        // Rate that fits the whole (trimmed) roll clip into RollTime.
        const float RollRate = Clips[Roll]->GetPlayLength() / (FMath::Max(.05f, RollTime) * FMath::Max(.01f, FMath::Abs(Clips[Roll]->RateScale)));
        PlayClip(Clips[Roll], false, RollRate, bDashStart);
    }
    else if (bCounterNow && Clips[Slash])
    {
        // Counter-dash: one slash through the enemy (plays once, holds the final pose until the dash ends).
        PlayClip(Clips[Slash], false, SlashRate, bDashStart || Clip != Clips[Slash]);
    }
    else if (bDashing && GDashFromAir && Clips[AirDash])
    {
        // Air dash: one leaping pose, held for the whole dash (the clip is a single frame).
        PlayClip(Clips[AirDash], false, 1.f, bDashStart);
    }
    else if (bDashing)
    {
        PlayClip(Clips[Dash], true, DashRate);
    }
    else if (bFalling)
    {
        if (bFlipping) PlayClip(Clips[DoubleJump], false, DoubleJumpRate, bStartDoubleJump); // negative Rate Scale on the clip = backwards
        else if (!bDoubleJump && Clock - AirStart < StartLength) PlayClip(Clips[JumpStart], false, JumpStartRate, Clock == AirStart);
        else if (Clips[Fall]) PlayClip(Clips[Fall], true, FallRate, Clips[Fall] != Clip); // real loop
    }
    else if (bLanding)
    {
        PlayClip(Clips[Land], false, LandRate, Clock == LandStart);
    }
    else if (bStrafing && Speed > IdleSpeed)
    {
        // Locked on: hero faces the target, movement relative to the facing picks the clip.
        const FVector V = Hero->GetVelocity();
        const float Fwd = FVector::DotProduct(V, Hero->GetActorForwardVector());
        const float Side = FVector::DotProduct(V, Hero->GetActorRightVector());
        const bool bRun = Speed >= RunSpeed;
        if (FMath::Abs(Side) > FMath::Abs(Fwd))
        {
            if (Side > 0.f) PlayClip(Clips[bRun ? StrafeRRun : StrafeRWalk], true, bRun ? StrafeRunRate : StrafeWalkRate);
            else PlayClip(Clips[bRun ? StrafeLRun : StrafeLWalk], true, bRun ? StrafeRunRate : StrafeWalkRate);
        }
        else
        {
            // Backwards = walk/run clip played in reverse.
            const float Sign = Fwd >= 0.f ? 1.f : -1.f;
            PlayClip(Clips[bRun ? Run : Walk], true, (bRun ? RunRate : WalkRate) * Sign);
        }
    }
    else
    {
        // Short tap on the stick / A / D: starting from standing, the hero swings round quickly -> turn clip.
        // (A tap still gives some speed, so the start is judged by "was standing a moment ago", and the clip
        // keeps playing until the hero really runs.)
        // The movement component turns the hero on the spot after a short tap; play the matching turn clip
        // (looping while the turn lasts, so longer turns keep stepping).
        const bool bTurning = Extras && Extras->bTurningInPlace;
        if (bTurning)
        {
            const bool bNewTurn = !bWasTurning || TurnSign != Extras->TurnDir;
            TurnSign = Extras->TurnDir;
            PlayClip(Clips[TurnSign > 0.f ? TurnR : TurnL], true, TurnRate, bNewTurn);
        }
        bWasTurning = bTurning;
        if (bTurning) {}
        else
        {
            TurnUntil = -1.f;
            // Run key let go while running: stop clip once (any new input cuts it short).
            const bool bHasInput = Move && !Move->GetCurrentAcceleration().IsNearlyZero();
            const float StopLength = Clips[Stop] ? Clips[Stop]->GetPlayLength() / (StopRate * FMath::Max(.01f, FMath::Abs(Clips[Stop]->RateScale))) : 0.f;
            if (GStopping && (bHasInput || Clock - GStopStart >= StopLength)) GStopping = false;
            if (!GStopping && GRunLast && !bHasInput && Speed > StopMinSpeed && Clips[Stop]) { GStopping = true; GStopStart = Clock; }
            GRunLast = false;
            bPlayedStop = GStopping;
            if (GStopping) PlayClip(Clips[Stop], false, StopRate, Clock == GStopStart);
            else if (Speed <= IdleSpeed) PlayClip(Clips[Idle], true);
            else if (Speed < RunSpeed) PlayClip(Clips[Walk], true, WalkRate);
            else
            {
                // Feet follow the real speed: slower / faster than RunNaturalSpeed plays the clip slower / faster.
                const float Follow = FMath::Clamp(Speed / FMath::Max(1.f, RunNaturalSpeed), RunRateMin, RunRateMax);
                PlayClip(Clips[Run], true, RunRate * Follow);
                GRunLast = true;
            }
        }
    }
    if (!bPlayedStop) GStopping = false;
    if (bFalling || bDashing || bStrafing) GRunLast = false;
    bWasFalling = bFalling;

    // Keep the arms below shoulder height during falling.
    // Arms sink smoothly into the fall pose (and come back up smoothly after landing).
    const float WantDrop = (bFalling && Clip == Clips[Fall]) ? FallArmDrop : 0.f;
    ArmDrop = FMath::FInterpTo(ArmDrop, WantDrop, DeltaSeconds, 3.f);
    bLimitArms = ArmDrop > 0.5f;
    // The fall clip keeps the knees tucked: stretch the legs a bit while it plays.
    LegStretch = (bFalling && Clip == Clips[Fall]) ? FallLegStretch : 0.f;
    // Standing / turning: push the arms a little away from the body so the hands don't sink into the hips.
    ArmSpread = (!bFalling && !bDashing && Speed < RunSpeed && (Clip == Clips[Idle] || Clip == Clips[TurnL] || Clip == Clips[TurnR])) ? IdleArmSpread : 0.f;

    // Parry: guard pose on the upper body, legs keep their locomotion.
    const bool bParrying = ReadBool(Hero, TEXT("bIsParrying"));
    if (bParrying && !bWasParrying)
    {
        PlayOverlay(Clips[Parry], ParryRate);
        ParryUntil = Clock + ParryHoldTime;
        ParryStrengthTarget = 1.f;
        OverlayStrength = 1.f;
    }
    bWasParrying = bParrying;
    // A partial parry (combo hit, no counter) gets a smaller pose that relaxes soon after the hit.
    if (const UHeroMovementExtras* X = Hero->FindComponentByClass<UHeroMovementExtras>())
    {
        // Press and parried hit can fall into the same frame: bIsParrying is already false again when we look,
        // so the press edge above never fired. A parried hit always shows the guard pose.
        if (X->ParryHitCount != SeenParryHit)
        {
            SeenParryHit = X->ParryHitCount;
            if (!bParrying && Clock >= ParryUntil)
            {
                PlayOverlay(Clips[Parry], ParryRate);
                ParryUntil = Clock + ParryHoldTime;
                ParryStrengthTarget = 1.f;
                OverlayStrength = 1.f;
            }
        }
        if (X->ParryResultSerial != SeenParryResult)
        {
            SeenParryResult = X->ParryResultSerial;
            if (X->bLastParryPartial && Clock < ParryUntil)
            {
                ParryUntil = FMath::Min(ParryUntil, Clock + PartialParryHold);
                ParryStrengthTarget = PartialParryStrength;
            }
        }
    }
    OverlayStrength = FMath::FInterpTo(OverlayStrength, ParryStrengthTarget, DeltaSeconds, 14.f);
    OverlayOutTime = bDashing ? ParryDashFadeOutTime : ParryFadeOutTime;

    // Red trail behind the katana while the counter-dash slash is on screen.
    if (bCounterNow && CVarSlashTrail.GetValueOnGameThread() > 0) SampleSlashTrail(Hero);
    else GHaveTrail = false;
    UpdateBladeGlow(Hero);
    UpdateKatanaTip(Hero);

    // Test hook: guard pose shortly before the faked counter-dash.
    if (TestAt > 0.f && Clock >= TestAt - .3f && Clock - DeltaSeconds < TestAt - .3f)
    {
        PlayOverlay(Clips[Parry], ParryRate);
        ParryUntil = Clock + ParryHoldTime;
    }
    // Any dash (counter-dash included) ends the guard pose, otherwise it keeps covering the upper body.
    if (bDashing) ParryUntil = -1.f;
    bOverlayActive = !bDashing && (bParrying || Clock < ParryUntil);
}
