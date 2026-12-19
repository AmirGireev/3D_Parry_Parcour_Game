#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HeroMovementExtras.generated.h"

class ACharacter;

UENUM(BlueprintType)
enum class EHeroLedgeState : uint8 { None, Hanging, ClimbUp, StandUp, Grabbing };

/**
 * Extra movement for the player hero:
 *  - while locked on, the hero faces the target and strafes (no turning into the run direction)
 *  - ledge grab on straight edges while falling, shimmy left/right with A/D, jump climbs up, S lets go
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class PARRY_PARCOUR_GAME_API UHeroMovementExtras : public UActorComponent
{
    GENERATED_BODY()
public:
    UHeroMovementExtras();

    // --- Lock-on strafe ---
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lock-on") float LockFaceSpeed = 12.f;
    UPROPERTY(BlueprintReadOnly, Category="Lock-on") bool bStrafing = false;

    // --- Turn in place ---
    /** Input must point at least this far (deg) from where the hero looks to start a turn. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Turn") float TurnMinAngle = 45.f;
    /** Turning speed while the turn clip plays (deg/s). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Turn") float TurnDegPerSec = 300.f;
    /** The turn stops as soon as the hero moves faster than this (held input = run instead). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Turn") float TurnAbortSpeed = 350.f;
    UPROPERTY(BlueprintReadOnly, Category="Turn") bool bTurningInPlace = false;
    /** -1 left, +1 right. */
    UPROPERTY(BlueprintReadOnly, Category="Turn") float TurnDir = 0.f;

    /** Test input set by the Parry.SimMove console command. */
    FVector SimMoveDir = FVector::ZeroVector;
    float SimMoveUntil = -1.f;

    // --- Air rules ---
    /** Must match the hero's dash cooldown; used when the air-dash lock is released on landing. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Air") float DashCooldownTime = .75f;

    // --- Ledge grab ---
    /** How far in front of the capsule a wall is searched. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float GrabReach = 60.f;
    /** Ledge must be this far above / below the capsule center to be grabbed. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float MinLedgeAboveCenter = 10.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float MaxLedgeAboveCenter = 160.f;
    /** While hanging the capsule center sits this far below the ledge top (hands of the hang clip on the edge). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float HangBelowLedge = 132.f;
    /** Length of the grab animation (jumping to hanging) after catching the ledge; 0 = hang immediately. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float GrabTime = .4f;
    /** Gap between capsule and wall while hanging. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float HangWallGap = 0.f;
    /** How far the capsule moves forward (onto the ledge) while climbing up; matches the climb clip. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float ClimbForward = 56.f;
    /** Height of the ledge above the origin in the climb clip (hands of the hang pose), used to fit the clip to the real ledge. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float ClipLedgeHeight = 234.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float ShimmySpeed = 150.f;
    /** Max angle (deg) between wall normals for the edge to count as straight while shimmying. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float StraightEdgeAngle = 10.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float ClimbUpTime = 1.1f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float StandUpTime = .6f;
    /** While hanging the body leans away from the wall around the hands by this angle, so the feet do not clip into the wall. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float HangTiltDegrees = 9.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float HangTiltInTime = .25f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float HangTiltOutTime = .2f;
    /** No new grab right after letting go. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ledge") float RegrabDelay = .4f;

    UPROPERTY(BlueprintReadOnly, Category="Ledge") EHeroLedgeState LedgeState = EHeroLedgeState::None;
    /** -1 left, 0 still, 1 right (while hanging). */
    UPROPERTY(BlueprintReadOnly, Category="Ledge") float ShimmyDir = 0.f;
    /** Seconds since the current ledge state started. */
    UPROPERTY(BlueprintReadOnly, Category="Ledge") float StateTime = 0.f;

    UFUNCTION(BlueprintCallable, Category="Ledge") void ReleaseLedge();
    bool IsOnLedge() const { return LedgeState != EHeroLedgeState::None; }

    // --- Parry feel ---
    /** The hero turns toward the attacker over this time (s) instead of snapping. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry feel") float ParryTurnTime = .1f;
    /** The body is pushed back this far (cm, visual only) when a hit is parried, then springs back. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry feel") float ParryRecoilDistance = 14.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry feel") float ParryRecoilTime = .2f;
    /** The hero's animation freezes this long (real seconds) at the moment of the parried hit. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry feel") float ParryHitStopTime = .05f;

    /** Called by ConsumeParry for every parried hit. */
    void NotifyParryHit(AActor* From);
    /** Counts up for every parried hit, immediately (read by the animation instance). */
    int32 ParryHitCount = 0;
    /** Counts up whenever the type of the last parry is known (read by the animation instance). */
    int32 ParryResultSerial = 0;
    /** True = partial parry of a combo (no counter), false = final parry (counter window opened). */
    bool bLastParryPartial = false;

protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
    ACharacter* Hero() const;
    bool ReadBool(FName Name) const;
    void UpdateLockOn(float Dt);
    bool FindLedge(const FVector& From, const FVector& Forward, FVector& OutWallPoint, FVector& OutNormal, float& OutTopZ, float ProbeRadius = 0.f) const;
    void UpdateHangTilt(float Dt);
    float HangTilt = 0.f;
    FVector HangTiltRestLoc = FVector::ZeroVector;
    FRotator HangTiltRestRot = FRotator::ZeroRotator;
    bool HangTiltHaveRest = false;
    void TryGrab();
    void TickHanging(float Dt);
    void TickClimb(float Dt);
    void SetState(EHeroLedgeState S) { LedgeState = S; StateTime = 0.f; if (S != EHeroLedgeState::None) RemoveParryRecoil(); }
    void UpdateParryFeel(float Dt);
    void RemoveParryRecoil();
    double ParryHitReal = -100.0, ParryHitStopUntil = -1.0;
    bool bParryResultPending = false, bParryTurning = false, bHitStopActive = false;
    float ParryTurnYaw = 0.f, ParryTurnSpeed = 0.f, SavedAnimRate = 1.f;
    FVector ParryRecoilApplied = FVector::ZeroVector;
    void UpdateAirRules();
    void FollowSlope();
    void UpdateTurnInPlace(float Dt);
    float LastStandTime = 0.f, TurnTargetYaw = 0.f, TurnStartTime = 0.f;
    int32 AirJumpsUsed = 0;
    int32 BaseMaxCount = 2, WrittenMaxCount = INDEX_NONE;
    bool bWasDashing = false, bWasOnGround = true;
    /** A normal dash that started on the ground and still follows the floor. */
    bool bDashFollowsFloor = false;
public:
    /** True once a normal dash was used in the current air time. */
    bool bAirDashUsed = false;
    bool IsOnGround() const;
private:
    float LastDashStart = -100.f;

    bool bDefaultOrientToMovement = true;
    bool bDefaultControllerRotation = false;
    bool bHaveDefaults = false;
    FVector LedgeNormal = FVector::ZeroVector;
    float LedgeTopZ = 0.f;
    FVector ClimbFrom = FVector::ZeroVector, ClimbTo = FVector::ZeroVector;
    FVector MeshRelative = FVector::ZeroVector, MeshWorldDuringClimb = FVector::ZeroVector, StandFixOffset = FVector::ZeroVector;
    float ReleasedAt = -100.f;
};

UCLASS()
class PARRY_PARCOUR_GAME_API UHeroParryLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** Ends the hero's current parry window (one press = one parried hit) and turns the hero (not the camera) toward From. */
    UFUNCTION(BlueprintCallable, Category="Parry")
    static void ConsumeParry(ACharacter* InHero, AActor* From);

    /** False while the hero is in the air and already used its one air dash. */
    UFUNCTION(BlueprintPure, Category="Parry")
    static bool AirDashAllowed(ACharacter* InHero);
};
