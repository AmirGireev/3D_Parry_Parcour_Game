#include "BossAppearance.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "Sound/SoundAttenuation.h"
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

    Attenuation = NewObject<USoundAttenuation>(this);
    auto& Settings = Attenuation->Attenuation;
    Settings.bAttenuate = true;
    Settings.bSpatialize = true;
    Settings.AttenuationShapeExtents = FVector(450.f, 0.f, 0.f);
    Settings.FalloffDistance = 1800.f;
    Settings.bApplyNormalizationToStereoSounds = true;
    if (ProjectileClass)
        SpawnHandle = GetWorld()->AddOnActorSpawnedHandler(
            FOnActorSpawned::FDelegate::CreateUObject(this, &UBossAppearance::OnSpawn));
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
        if (Telegraph && !bTelegraph)
            PlayCue(WindupSound, GetOwner());
        // The player can spawn after the enemies or be replaced on respawn.
        if (!Listener.IsValid())
        {
            Listener = UGameplayStatics::GetPlayerPawn(this, 0);
            if (Listener.IsValid()) Listener->OnTakeAnyDamage.AddUniqueDynamic(this, &UBossAppearance::OnDamage);
        }
        if (!ProjectileClass)
        {
            UAnimMontage* Swing = Montage && Montage->GetName().Contains(TEXT("Attack")) ? Montage : nullptr;
            if (Swing && Swing != LastAttack.Get())
                PlayCue(AttackSound, GetOwner());
            LastAttack = Swing;
        }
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

void UBossAppearance::EndPlay(const EEndPlayReason::Type Reason)
{
    if (SpawnHandle.IsValid() && GetWorld())
        GetWorld()->RemoveOnActorSpawnedHandler(SpawnHandle);
    if (Listener.IsValid()) Listener->OnTakeAnyDamage.RemoveDynamic(this, &UBossAppearance::OnDamage);
    Super::EndPlay(Reason);
}

void UBossAppearance::PlayCue(USoundBase* Cue, AActor* Source)
{
    if (!Cue || !Source || SoundVolume <= 0.f) return;
    UE_LOG(LogTemp, Verbose, TEXT("Boss audio %s %s"), *GetNameSafe(GetOwner()), *Cue->GetName());
    UGameplayStatics::PlaySoundAtLocation(this, Cue, Source->GetActorLocation(), SoundVolume, SoundPitch, 0.f, Attenuation);
}

void UBossAppearance::OnSpawn(AActor* Actor)
{
    if (Actor->GetOwner() != GetOwner() || !Actor->IsA(ProjectileClass)) return;
    PlayCue(AttackSound, GetOwner());
    // Blueprint projectiles are spawned deferred. Wait until their root exists.
    if (FlightSound && SoundVolume > 0.f)
        GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(
            this, &UBossAppearance::AttachFlight, TWeakObjectPtr<AActor>(Actor)));
}

void UBossAppearance::AttachFlight(TWeakObjectPtr<AActor> Projectile)
{
    if (!Projectile.IsValid() || !Projectile->GetRootComponent()) return;
    if (UGameplayStatics::SpawnSoundAttached(FlightSound, Projectile->GetRootComponent(), NAME_None,
        FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true, SoundVolume * 0.45f,
        SoundPitch, 0.f, Attenuation))
        UE_LOG(LogTemp, Verbose, TEXT("Boss audio %s %s"), *GetNameSafe(GetOwner()), *FlightSound->GetName());
}

void UBossAppearance::PlayParry(AActor* Hero)
{
    PlayCue(ParrySound, Hero);
}

void UBossAppearance::OnDamage(AActor* Victim, float Amount, const UDamageType* Type, AController* Instigator, AActor* Causer)
{
    if (Amount <= 0.f || !Causer) return;
    if (Causer == GetOwner() || (ProjectileClass && Causer->IsA(ProjectileClass) && Causer->GetOwner() == GetOwner()))
        PlayCue(HitSound, Victim);
}
