#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "BossAppearance.generated.h"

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

    virtual void BeginPlay() override;
    virtual void TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Tick) override;
private:
    TWeakObjectPtr<USkeletalMeshComponent> Driver;
    TWeakObjectPtr<USceneComponent> Warning;
    TWeakObjectPtr<UStaticMeshComponent> Sword;
    TWeakObjectPtr<UAnimSequence> Current;
    bool bTelegraph = false;
};
