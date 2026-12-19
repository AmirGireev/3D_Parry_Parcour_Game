#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "BossAppearance.generated.h"

class USoundAttenuation;

// Keeps the inherited combat mesh running its montages and gameplay notifies.
UCLASS(ClassGroup=(Visual), meta=(BlueprintSpawnableComponent))
class PARRY_PARCOUR_GAME_API UBossAppearance : public USkeletalMeshComponent
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss")
    TObjectPtr<UAnimSequence> Rest;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss")
    bool bHoldRestPose = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss")
    TObjectPtr<UAnimSequence> Walk;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss")
    TObjectPtr<UAnimSequence> Attack;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss")
    TObjectPtr<UAnimSequence> Charged;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss")
    TObjectPtr<UStaticMesh> Blade;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss|Audio")
    TObjectPtr<USoundBase> WindupSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss|Audio")
    TObjectPtr<USoundBase> AttackSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss|Audio")
    TObjectPtr<USoundBase> FlightSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss|Audio")
    TObjectPtr<USoundBase> HitSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss|Audio")
    TObjectPtr<USoundBase> ParrySound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss|Audio")
    TSubclassOf<AActor> ProjectileClass;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss|Audio", meta=(ClampMin="0"))
    float SoundVolume = 0.55f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss|Audio", meta=(ClampMin="0.25", ClampMax="4"))
    float SoundPitch = 1.f;

    void PlayParry(AActor* Hero);
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void BeginPlay() override;
    virtual void TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Tick) override;
private:
    UPROPERTY(Transient)
    TObjectPtr<USoundAttenuation> Attenuation;
    FDelegateHandle SpawnHandle;
    TWeakObjectPtr<AActor> Listener;
    TWeakObjectPtr<UAnimMontage> LastAttack;
    void PlayCue(USoundBase* Cue, AActor* Source);
    void OnSpawn(AActor* Actor);
    void AttachFlight(TWeakObjectPtr<AActor> Projectile);
    UFUNCTION()
    void OnDamage(AActor* Victim, float Amount, const UDamageType* Type, AController* Instigator, AActor* Causer);
    TWeakObjectPtr<USkeletalMeshComponent> Driver;
    TWeakObjectPtr<USceneComponent> Warning;
    TWeakObjectPtr<UStaticMeshComponent> Sword;
    TWeakObjectPtr<UAnimSequence> Current;
    bool bTelegraph = false;
};
