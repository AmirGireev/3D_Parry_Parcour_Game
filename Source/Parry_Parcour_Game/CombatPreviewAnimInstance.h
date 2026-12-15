#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "CombatPreviewAnimInstance.generated.h"

/** Small crossfading animation player used only by the sword collision test. */
UCLASS(Transient)
class PARRY_PARCOUR_GAME_API UCombatPreviewAnimInstance : public UAnimInstance
{
    GENERATED_BODY()
public:
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> Clip;
    UPROPERTY(Transient) float Rate = 1.f;
    UPROPERTY(Transient) bool bLoop = true;
    UPROPERTY(Transient) int32 Revision = 0;
    /** When true, the next clip change cuts instead of crossfading (set it in the same frame as PlayClip). */
    UPROPERTY(Transient) bool bSnapNextClip = false;
    /** Degrees both upper arms are rotated away from the body (0 = off). */
    UPROPERTY(Transient) float ArmSpread = 0.f;
    /** 0..1: legs are stretched (knees straightened) by Hero.LegStretch times this; fades smoothly. */
    UPROPERTY(Transient) float LegStretch = 0.f;
    /** Right-hand finger pose (all bones below the hand) is taken from this clip at GripPoseTime; null = off. */
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> GripPoseClip;
    UPROPERTY(Transient) float GripPoseTime = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat test") FVector GuardDirection = FVector(-.65,.35,.7);
    /** When true, upper arms are rotated ArmDrop degrees further down than in the clip. */
    UPROPERTY(Transient) bool bLimitArms = false;
    /** While bLimitArms: arms are additionally lowered by this many degrees (relative to the clip). */
    UPROPERTY(Transient) float ArmDrop = 0.f;
    /** Upper-body layer: OverlayRoot and its children come from OverlayClip while bOverlayActive (fades in/out over OverlayBlendTime). */
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> OverlayClip;
    UPROPERTY(Transient) bool bOverlayActive = false;
    UPROPERTY(Transient) float OverlayRate = 1.f;
    UPROPERTY(Transient) FName OverlayRoot = TEXT("spine_01");
    UPROPERTY(Transient) float OverlayBlendTime = .08f;
    /** Fade-out time of the upper-body layer (the fade-in uses OverlayBlendTime); both use a smooth ease curve. */
    UPROPERTY(Transient) float OverlayOutTime = .18f;
    /** 0..1: how strongly the upper-body layer replaces the base pose at full fade-in. */
    UPROPERTY(Transient) float OverlayStrength = 1.f;
    UPROPERTY(Transient) int32 OverlayRevision = 0;
    /** Starts (or restarts) the upper-body clip. */
    void PlayOverlay(UAnimSequence* InClip, float PlayRate = 1.f) { if (!InClip) return; OverlayClip = InClip; OverlayRate = PlayRate; bOverlayActive = true; ++OverlayRevision; }
    void PlayClip(UAnimSequence* InClip, bool Loop = true, float PlayRate = 1.f, bool Restart = false);

    /** Crossfade time (seconds) when switching From -> To; PlayClip asks this for every clip change. */
    virtual float GetBlendTime(const UAnimSequence* From, const UAnimSequence* To) const { return .12f; }
    /** True = the new looping clip starts at the same cycle phase (+ OutShift, 0..1) as the old one, so the feet stay in step. */
    virtual bool GetSyncPhase(const UAnimSequence* From, const UAnimSequence* To, float& OutShift) const { return false; }
    UPROPERTY(Transient) float NextBlendTime = .12f;
    UPROPERTY(Transient) bool bNextSyncPhase = false;
    UPROPERTY(Transient) float NextSyncShift = 0.f;
protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};
