#include "BossAppearance.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"

void UBossAppearance::BeginPlay()
{
    Super::BeginPlay();
    ACharacter* Enemy = Cast<ACharacter>(GetOwner());
    if (!Enemy || !Rest || !GetSkeletalMeshAsset()) return;
    Driver = Enemy->GetMesh();
    if (!Driver.IsValid()) return;

    Driver->SetHiddenInGame(true, false);
    Driver->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    AddTickPrerequisiteComponent(Driver.Get());
    for (USceneComponent* Part : TInlineComponentArray<USceneComponent*>(Enemy))
        if (Part->GetName().StartsWith(TEXT("AttackWarning"))) Warning = Part;
    if (Blade && DoesSocketExist(TEXT("FangGrip")))
    {
        Sword = NewObject<UStaticMeshComponent>(Enemy);
        Sword->SetStaticMesh(Blade);
        Sword->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Sword->SetupAttachment(this, TEXT("FangGrip"));
        Sword->RegisterComponent();
    }
}

void UBossAppearance::TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Tick)
{
    if (Driver.IsValid())
    {
        UAnimInstance* Anim = Driver->GetAnimInstance();
        UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
        const bool Telegraph = Warning.IsValid() && Warning->IsVisible() && !Warning->bHiddenInGame;
        UAnimSequence* Next = Walk && GetOwner()->GetVelocity().SizeSquared2D() > 25.f ? Walk.Get() : Rest.Get();
        if (Montage && Attack && Montage->GetName().Contains(TEXT("Attack")))
            Next = Charged && Montage->GetName().Contains(TEXT("Charged")) ? Charged.Get() : Attack.Get();
        else if (Attack && ((Telegraph && !bTelegraph) || (Current == Attack.Get() && IsPlaying())))
            Next = Attack.Get();
        bTelegraph = Telegraph;
        if (Next && Next != Current.Get())
        {
            PlayAnimation(Next, Next == Rest || Next == Walk);
            SetPlayRate(Next == Rest && bHoldRestPose ? 0.f : 1.f);
            Current = Next;
        }
    }
    Super::TickComponent(Delta, Type, Tick);
    if (Sword.IsValid())
    {
        const FVector Grip = GetSocketLocation(TEXT("FangGrip"));
        const FVector Axis = GetSocketLocation(TEXT("FangAxis")) - Grip;
        const FVector Up = GetSocketLocation(TEXT("FangUp")) - Grip;
        if (!Axis.IsNearlyZero() && !Up.IsNearlyZero())
            Sword->SetWorldLocationAndRotation(Grip, FRotationMatrix::MakeFromXZ(Axis, Up).ToQuat());
    }
}
