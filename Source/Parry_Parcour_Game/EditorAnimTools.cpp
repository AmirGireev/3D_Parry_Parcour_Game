// Editor-only console helpers for cutting animation clips.
//   Parry.AnimInfo <AnimPath>                 logs pelvis height and lowest foot height per frame
//   Parry.TrimAnim <AnimPath> <Start> <End>   keeps only [Start, End] seconds of the clip (marks it dirty, save afterwards)
#if WITH_EDITOR
#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimSequenceHelpers.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"

namespace ParryAnimTools
{
static UAnimSequence* LoadAnim(const FString& Path)
{
    FString Full = Path;
    if (!Full.Contains(TEXT("."))) Full += TEXT(".") + FPackageName::GetShortName(Path);
    UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *Full);
    if (!Seq) UE_LOG(LogTemp, Error, TEXT("ParryAnim: could not load %s"), *Full);
    return Seq;
}

// UE mannequin "pelvis" or Mixamo "Hips".
static FName PelvisName(const FReferenceSkeleton& Ref)
{
    return Ref.FindBoneIndex(TEXT("pelvis")) != INDEX_NONE ? FName(TEXT("pelvis")) : FName(TEXT("Hips"));
}

// When set, the Hips bone uses this local transform for every clip (the game plays the hips from the idle clip, not from the parry clip).
static const FTransform* GHipsOverride = nullptr;

static FTransform ComponentTransform(const IAnimationDataModel* Model, const FReferenceSkeleton& Ref, int32 Bone, const FFrameNumber& Frame)
{
    FTransform Result = FTransform::Identity;
    while (Bone != INDEX_NONE)
    {
        const FName Name = Ref.GetBoneName(Bone);
        const FTransform Local = (GHipsOverride && Name == FName(TEXT("Hips"))) ? *GHipsOverride
            : Model->IsValidBoneTrackName(Name) ? Model->GetBoneTrackTransform(Name, Frame) : Ref.GetRefBonePose()[Bone];
        Result = Result * Local;
        Bone = Ref.GetParentIndex(Bone);
    }
    return Result;
}

static void AnimInfo(const TArray<FString>& Args)
{
    if (Args.Num() < 1) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: Parry.AnimInfo <AnimPath>")); return; }
    UAnimSequence* Seq = LoadAnim(Args[0]);
    if (!Seq || !Seq->GetSkeleton()) return;
    const IAnimationDataModel* Model = Seq->GetDataModel();
    const FReferenceSkeleton& Ref = Seq->GetSkeleton()->GetReferenceSkeleton();
    const int32 Pelvis = Ref.FindBoneIndex(PelvisName(Ref));
    int32 FootL = Ref.FindBoneIndex(TEXT("foot_l")), FootR = Ref.FindBoneIndex(TEXT("foot_r"));
    if (FootL == INDEX_NONE) FootL = Ref.FindBoneIndex(TEXT("LeftFoot"));
    if (FootR == INDEX_NONE) FootR = Ref.FindBoneIndex(TEXT("RightFoot"));
    const FFrameRate Rate = Model->GetFrameRate();
    const int32 Frames = Model->GetNumberOfFrames();
    UE_LOG(LogTemp, Display, TEXT("ParryAnim INFO %s frames=%d rate=%s length=%.3f"), *Seq->GetName(), Frames, *Rate.ToPrettyText().ToString(), Seq->GetPlayLength());
    for (int32 F = 0; F <= Frames; ++F)
    {
        const FFrameNumber N(F);
        const float P = Pelvis != INDEX_NONE ? ComponentTransform(Model, Ref, Pelvis, N).GetLocation().Z : 0.f;
        const float L = FootL != INDEX_NONE ? ComponentTransform(Model, Ref, FootL, N).GetLocation().Z : 0.f;
        const float R = FootR != INDEX_NONE ? ComponentTransform(Model, Ref, FootR, N).GetLocation().Z : 0.f;
        UE_LOG(LogTemp, Display, TEXT("ParryAnim F %d t=%.3f pelvis=%.4f footL=%.4f footR=%.4f"), F, Rate.AsSeconds(N), P, L, R);
    }
    // Full positions of pelvis and hands at the first frame (useful to place hanging poses).
    for (const TCHAR* Bone : {TEXT("Hips"), TEXT("pelvis"), TEXT("LeftHand"), TEXT("RightHand"), TEXT("hand_l"), TEXT("hand_r")})
    {
        const int32 B = Ref.FindBoneIndex(Bone);
        if (B == INDEX_NONE) continue;
        const FVector V = ComponentTransform(Model, Ref, B, FFrameNumber(0)).GetLocation();
        const FVector E = ComponentTransform(Model, Ref, B, FFrameNumber(Frames)).GetLocation();
        UE_LOG(LogTemp, Display, TEXT("ParryAnim POS %s first x=%.4f y=%.4f z=%.4f last x=%.4f y=%.4f z=%.4f"), Bone, V.X, V.Y, V.Z, E.X, E.Y, E.Z);
    }
}

// Parry.BoneLog <AnimPath> <Bone,Bone,...> [Step]: per key, local rotation (pitch/yaw/roll, degrees, difference to the
// reference pose) and component-space position of the listed bones.
static void BoneLog(const TArray<FString>& Args)
{
    if (Args.Num() < 2) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: Parry.BoneLog <AnimPath> <Bone,Bone,...> [Step]")); return; }
    UAnimSequence* Seq = LoadAnim(Args[0]);
    if (!Seq || !Seq->GetSkeleton()) return;
    const IAnimationDataModel* Model = Seq->GetDataModel();
    const FReferenceSkeleton& Ref = Seq->GetSkeleton()->GetReferenceSkeleton();
    const int32 Step = Args.Num() > 2 ? FMath::Max(1, FCString::Atoi(*Args[2])) : 1;
    TArray<FString> Bones; Args[1].ParseIntoArray(Bones, TEXT(","));
    UE_LOG(LogTemp, Display, TEXT("ParryAnim BONELOG %s keys=%d length=%.3f rate=%s"), *Seq->GetName(), Model->GetNumberOfKeys(), Seq->GetPlayLength(), *Model->GetFrameRate().ToPrettyText().ToString());
    for (int32 K = 0; K < Model->GetNumberOfKeys(); K += Step)
    {
        for (const FString& B : Bones)
        {
            const int32 Idx = Ref.FindBoneIndex(FName(*B));
            if (Idx == INDEX_NONE || !Model->IsValidBoneTrackName(FName(*B))) continue;
            const FTransform Local = Model->GetBoneTrackTransform(FName(*B), FFrameNumber(K));
            const FRotator D = (Ref.GetRefBonePose()[Idx].GetRotation().Inverse() * Local.GetRotation()).Rotator();
            const FVector P = ComponentTransform(Model, Ref, Idx, FFrameNumber(K)).GetLocation();
            UE_LOG(LogTemp, Display, TEXT("ParryAnim BL k=%d t=%.2f %s dRot(p=%.1f y=%.1f r=%.1f) cs(x=%.1f y=%.1f z=%.1f)"), K, Model->GetFrameRate().AsSeconds(FFrameNumber(K)), *B, D.Pitch, D.Yaw, D.Roll, P.X, P.Y, P.Z);
        }
    }
}
// Parry.DupAnim <SrcAnimPath> <NewPackagePath>: copies a clip into a new asset (marks it dirty, save afterwards).
static void DupAnim(const TArray<FString>& Args)
{
    if (Args.Num() < 2) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: Parry.DupAnim <SrcAnimPath> <NewPackagePath>")); return; }
    UAnimSequence* Src = LoadAnim(Args[0]);
    if (!Src) return;
    UPackage* Pkg = CreatePackage(*Args[1]);
    UAnimSequence* Dst = DuplicateObject<UAnimSequence>(Src, Pkg, *FPackageName::GetShortName(Args[1]));
    if (!Dst) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: duplicate failed")); return; }
    Dst->SetFlags(RF_Public | RF_Standalone | RF_Transactional);
    Dst->MarkPackageDirty();
    UE_LOG(LogTemp, Display, TEXT("ParryAnim DUP %s -> %s"), *Src->GetName(), *Dst->GetPathName());
}
static FAutoConsoleCommand DupAnimCmd(TEXT("Parry.DupAnim"), TEXT("Copies an animation into a new asset."), FConsoleCommandWithArgsDelegate::CreateStatic(&DupAnim));

// Parry.ScaleBone <AnimPath> <Bone> <PitchScale> <YawScale> <RollScale>: multiplies the local rotation difference to the
// reference pose (as logged by Parry.BoneLog) of a bone on every key. 0 = bone stays in the reference pose, 1 = unchanged.
static void ScaleBone(const TArray<FString>& Args)
{
    if (Args.Num() < 5) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: Parry.ScaleBone <AnimPath> <Bone> <PitchScale> <YawScale> <RollScale>")); return; }
    UAnimSequence* Seq = LoadAnim(Args[0]);
    if (!Seq || !Seq->GetSkeleton()) return;
    const IAnimationDataModel* Model = Seq->GetDataModel();
    const FReferenceSkeleton& Ref = Seq->GetSkeleton()->GetReferenceSkeleton();
    const FName Bone(*Args[1]);
    const int32 Idx = Ref.FindBoneIndex(Bone);
    if (Idx == INDEX_NONE || !Model->IsValidBoneTrackName(Bone)) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: no track for %s"), *Args[1]); return; }
    const FQuat RefQ = Ref.GetRefBonePose()[Idx].GetRotation();
    const float SP = FCString::Atof(*Args[2]), SY = FCString::Atof(*Args[3]), SR = FCString::Atof(*Args[4]);
    TArray<FVector> Pos; TArray<FQuat> Rot; TArray<FVector> Scale;
    for (int32 K = 0; K < Model->GetNumberOfKeys(); ++K)
    {
        const FTransform Local = Model->GetBoneTrackTransform(Bone, FFrameNumber(K));
        const FRotator D = (RefQ.Inverse() * Local.GetRotation()).Rotator();
        const FQuat NewQ = RefQ * FRotator(D.Pitch * SP, D.Yaw * SY, D.Roll * SR).Quaternion();
        Pos.Add(Local.GetLocation()); Rot.Add(NewQ.GetNormalized()); Scale.Add(Local.GetScale3D());
    }
    IAnimationDataController& Controller = Seq->GetController();
    Controller.OpenBracket(FText::FromString(TEXT("Scale bone rotation")));
    const bool bOk = Controller.SetBoneTrackKeys(Bone, Pos, Rot, Scale);
    Controller.CloseBracket();
    Seq->MarkPackageDirty();
    UE_LOG(LogTemp, Display, TEXT("ParryAnim SCALEBONE %s %s keys=%d ok=%d"), *Seq->GetName(), *Args[1], Pos.Num(), bOk ? 1 : 0);
}
static FAutoConsoleCommand ScaleBoneCmd(TEXT("Parry.ScaleBone"), TEXT("Scales the rotation of a bone relative to the reference pose."), FConsoleCommandWithArgsDelegate::CreateStatic(&ScaleBone));

// Parry.Reanchor <SrcAnim> <DstAnim> <Bone,Bone,...>: after changing parent bones of DstAnim, sets the local rotation of the
// listed bones so their orientation in component space is the same as in SrcAnim again (positions stay).
static void Reanchor(const TArray<FString>& Args)
{
    if (Args.Num() < 3) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: Parry.Reanchor <SrcAnim> <DstAnim> <Bone,Bone,...>")); return; }
    UAnimSequence* Src = LoadAnim(Args[0]);
    UAnimSequence* Dst = LoadAnim(Args[1]);
    if (!Src || !Dst || !Dst->GetSkeleton()) return;
    const IAnimationDataModel* SM = Src->GetDataModel();
    const IAnimationDataModel* DM = Dst->GetDataModel();
    const FReferenceSkeleton& Ref = Dst->GetSkeleton()->GetReferenceSkeleton();
    TArray<FString> Bones; Args[2].ParseIntoArray(Bones, TEXT(","));
    for (const FString& B : Bones)
    {
        const FName Bone(*B);
        const int32 Idx = Ref.FindBoneIndex(Bone);
        if (Idx == INDEX_NONE || !DM->IsValidBoneTrackName(Bone)) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: no track for %s"), *B); continue; }
        const int32 Parent = Ref.GetParentIndex(Idx);
        TArray<FVector> Pos; TArray<FQuat> Rot; TArray<FVector> Scale;
        for (int32 K = 0; K < DM->GetNumberOfKeys(); ++K)
        {
            const FFrameNumber N(K);
            const FTransform Local = DM->GetBoneTrackTransform(Bone, N);
            const FTransform Want = ComponentTransform(SM, Ref, Idx, N);
            const FTransform ParentNew = Parent != INDEX_NONE ? ComponentTransform(DM, Ref, Parent, N) : FTransform::Identity;
            const FQuat NewQ = Want.GetRelativeTransform(ParentNew).GetRotation().GetNormalized();
            Pos.Add(Local.GetLocation()); Rot.Add(NewQ); Scale.Add(Local.GetScale3D());
        }
        IAnimationDataController& Controller = Dst->GetController();
        Controller.OpenBracket(FText::FromString(TEXT("Reanchor bone")));
        const bool bOk = Controller.SetBoneTrackKeys(Bone, Pos, Rot, Scale);
        Controller.CloseBracket();
        UE_LOG(LogTemp, Display, TEXT("ParryAnim REANCHOR %s %s ok=%d"), *Dst->GetName(), *B, bOk ? 1 : 0);
    }
    Dst->MarkPackageDirty();
}
static FAutoConsoleCommand ReanchorCmd(TEXT("Parry.Reanchor"), TEXT("Restores the component-space rotation of bones after parent edits."), FConsoleCommandWithArgsDelegate::CreateStatic(&Reanchor));

// Parry.ArmIK <SrcAnim> <DstAnim>: after changing the spine of DstAnim, solves both arms again (two-bone IK per key) so the hands
// are at the same component-space positions and orientations as in SrcAnim; the elbows keep the side they had in SrcAnim.
static void ArmIK(const TArray<FString>& Args)
{
    if (Args.Num() < 2) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: Parry.ArmIK <SrcAnim> <DstAnim>")); return; }
    UAnimSequence* Src = LoadAnim(Args[0]);
    UAnimSequence* Dst = LoadAnim(Args[1]);
    if (!Src || !Dst || !Dst->GetSkeleton()) return;
    const IAnimationDataModel* SM = Src->GetDataModel();
    const IAnimationDataModel* DM = Dst->GetDataModel();
    const FReferenceSkeleton& Ref = Dst->GetSkeleton()->GetReferenceSkeleton();
    IAnimationDataController& Controller = Dst->GetController();
    Controller.OpenBracket(FText::FromString(TEXT("Arm IK")));
    for (const TCHAR* Side : {TEXT("Right"), TEXT("Left")})
    {
        const FName ArmN(*FString::Printf(TEXT("%sArm"), Side)), ForeN(*FString::Printf(TEXT("%sForeArm"), Side)), HandN(*FString::Printf(TEXT("%sHand"), Side));
        const int32 ArmI = Ref.FindBoneIndex(ArmN), ForeI = Ref.FindBoneIndex(ForeN), HandI = Ref.FindBoneIndex(HandN);
        if (ArmI == INDEX_NONE || ForeI == INDEX_NONE || HandI == INDEX_NONE) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: arm bones missing (%s)"), Side); continue; }
        const int32 ShI = Ref.GetParentIndex(ArmI);
        TArray<FVector> APos, FPos, HPos, AScale, FScale, HScale; TArray<FQuat> ARot, FRot, HRot;
        float MaxMiss = 0.f;
        for (int32 K = 0; K < DM->GetNumberOfKeys(); ++K)
        {
            const FFrameNumber N(K);
            const FTransform LArm = DM->GetBoneTrackTransform(ArmN, N), LFore = DM->GetBoneTrackTransform(ForeN, N), LHand = DM->GetBoneTrackTransform(HandN, N);
            const FTransform ShCS = ComponentTransform(DM, Ref, ShI, N);
            const FTransform ArmCS = LArm * ShCS, ForeCS = LFore * ArmCS, HandCS = LHand * ForeCS;
            const FTransform WantHand = ComponentTransform(SM, Ref, HandI, N);
            const FVector WantElbow = ComponentTransform(SM, Ref, ForeI, N).GetLocation();
            const FVector S = ArmCS.GetLocation(), E = ForeCS.GetLocation(), H = HandCS.GetLocation(), T = WantHand.GetLocation();
            const float A = (E - S).Size(), B = (H - E).Size();
            const float D = FMath::Clamp((T - S).Size(), FMath::Abs(A - B) + KINDA_SMALL_NUMBER, (A + B) * .999f);
            const FVector Dir = (T - S).GetSafeNormal();
            const float X = (A * A - B * B + D * D) / (2.f * D);
            const float Y = FMath::Sqrt(FMath::Max(0.f, A * A - X * X));
            FVector Pole = (WantElbow - S) - Dir * FVector::DotProduct(WantElbow - S, Dir);
            if (Pole.IsNearlyZero()) Pole = (E - S) - Dir * FVector::DotProduct(E - S, Dir);
            Pole = Pole.GetSafeNormal();
            const FVector NewE = S + Dir * X + Pole * Y, NewH = S + Dir * D;
            MaxMiss = FMath::Max(MaxMiss, (T - NewH).Size());
            const FQuat Q1 = FQuat::FindBetweenNormals((E - S).GetSafeNormal(), (NewE - S).GetSafeNormal());
            const FQuat ArmQ = Q1 * ArmCS.GetRotation();
            const FQuat Fore0 = Q1 * ForeCS.GetRotation();
            const FQuat Q2 = FQuat::FindBetweenNormals(Q1.RotateVector(H - E).GetSafeNormal(), (NewH - NewE).GetSafeNormal());
            const FQuat ForeQ = Q2 * Fore0;
            const FQuat HandQ = WantHand.GetRotation();
            const FQuat ArmLocal = FTransform(ArmQ).GetRelativeTransform(FTransform(ShCS.GetRotation())).GetRotation().GetNormalized();
            const FQuat ForeLocal = FTransform(ForeQ).GetRelativeTransform(FTransform(ArmQ)).GetRotation().GetNormalized();
            const FQuat HandLocal = FTransform(HandQ).GetRelativeTransform(FTransform(ForeQ)).GetRotation().GetNormalized();
            APos.Add(LArm.GetLocation()); AScale.Add(LArm.GetScale3D()); ARot.Add(ArmLocal);
            FPos.Add(LFore.GetLocation()); FScale.Add(LFore.GetScale3D()); FRot.Add(ForeLocal);
            HPos.Add(LHand.GetLocation()); HScale.Add(LHand.GetScale3D()); HRot.Add(HandLocal);
        }
        bool bOk = Controller.SetBoneTrackKeys(ArmN, APos, ARot, AScale);
        bOk &= Controller.SetBoneTrackKeys(ForeN, FPos, FRot, FScale);
        bOk &= Controller.SetBoneTrackKeys(HandN, HPos, HRot, HScale);
        UE_LOG(LogTemp, Display, TEXT("ParryAnim ARMIK %s %s ok=%d maxMiss=%.3f"), *Dst->GetName(), Side, bOk ? 1 : 0, MaxMiss);
    }
    Controller.CloseBracket();
    Dst->MarkPackageDirty();
}
static FAutoConsoleCommand ArmIKCmd(TEXT("Parry.ArmIK"), TEXT("Re-solves the arms so the hands keep their position."), FConsoleCommandWithArgsDelegate::CreateStatic(&ArmIK));

// Parry.ArmIK3 <SrcAnim> <DstAnim> <IdleAnim> <ShiftSideways>: like ArmIK, but everything is computed with the hips of IdleAnim (as in the
// game) and the hand targets of SrcAnim are moved ShiftSideways units towards the character's left. The hand keeps the orientation it
// has in SrcAnim, so the sword keeps its direction.
static void ArmIK3(const TArray<FString>& Args)
{
    if (Args.Num() < 4) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: Parry.ArmIK3 <SrcAnim> <DstAnim> <IdleAnim> <ShiftSideways>")); return; }
    UAnimSequence* Src = LoadAnim(Args[0]);
    UAnimSequence* Dst = LoadAnim(Args[1]);
    UAnimSequence* Idle = LoadAnim(Args[2]);
    const float Shift = FCString::Atof(*Args[3]);
    const float Pull = Args.Num() > 4 ? FCString::Atof(*Args[4]) : 0.f; // hands moved this far back towards the body
    if (!Src || !Dst || !Idle || !Dst->GetSkeleton()) return;
    const IAnimationDataModel* SM = Src->GetDataModel();
    const IAnimationDataModel* DM = Dst->GetDataModel();
    const FReferenceSkeleton& Ref = Dst->GetSkeleton()->GetReferenceSkeleton();
    const FTransform IdleHips = Idle->GetDataModel()->GetBoneTrackTransform(FName(TEXT("Hips")), FFrameNumber(0));
    GHipsOverride = &IdleHips;
    IAnimationDataController& Controller = Dst->GetController();
    Controller.OpenBracket(FText::FromString(TEXT("Arm IK 2")));
    for (const TCHAR* Side : {TEXT("Right"), TEXT("Left")})
    {
        const FName ArmN(*FString::Printf(TEXT("%sArm"), Side)), ForeN(*FString::Printf(TEXT("%sForeArm"), Side)), HandN(*FString::Printf(TEXT("%sHand"), Side));
        const int32 ArmI = Ref.FindBoneIndex(ArmN), ForeI = Ref.FindBoneIndex(ForeN), HandI = Ref.FindBoneIndex(HandN);
        const int32 RArmI = Ref.FindBoneIndex(FName(TEXT("RightArm"))), LArmI = Ref.FindBoneIndex(FName(TEXT("LeftArm")));
        if (ArmI == INDEX_NONE || ForeI == INDEX_NONE || HandI == INDEX_NONE || RArmI == INDEX_NONE || LArmI == INDEX_NONE) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: arm bones missing (%s)"), Side); continue; }
        const int32 ShI = Ref.GetParentIndex(ArmI);
        TArray<FVector> APos, FPos, HPos, AScale, FScale, HScale; TArray<FQuat> ARot, FRot, HRot;
        float MaxMiss = 0.f;
        for (int32 K = 0; K < DM->GetNumberOfKeys(); ++K)
        {
            const FFrameNumber N(K);
            const FTransform LArm = DM->GetBoneTrackTransform(ArmN, N), LFore = DM->GetBoneTrackTransform(ForeN, N), LHand = DM->GetBoneTrackTransform(HandN, N);
            const FTransform ShCS = ComponentTransform(DM, Ref, ShI, N);
            const FTransform ArmCS = LArm * ShCS, ForeCS = LFore * ArmCS, HandCS = LHand * ForeCS;
            const FTransform WantHand = ComponentTransform(SM, Ref, HandI, N);
            FVector Lat = ComponentTransform(SM, Ref, LArmI, N).GetLocation() - ComponentTransform(SM, Ref, RArmI, N).GetLocation();
            Lat.Z = 0.f; Lat = Lat.GetSafeNormal();
            // Forward = from the shoulder middle to the hands in the original (arms stretched out), horizontal only.
            FVector Fwd = WantHand.GetLocation() - (ComponentTransform(SM, Ref, LArmI, N).GetLocation() + ComponentTransform(SM, Ref, RArmI, N).GetLocation()) * .5f;
            Fwd.Z = 0.f; Fwd = Fwd.GetSafeNormal();
            const FVector Off = Lat * Shift - Fwd * Pull;
            const FVector WantElbow = ComponentTransform(SM, Ref, ForeI, N).GetLocation() + Off;
            const FVector S = ArmCS.GetLocation(), E = ForeCS.GetLocation(), H = HandCS.GetLocation(), T = WantHand.GetLocation() + Off;
            const float A = (E - S).Size(), B = (H - E).Size();
            const float D = FMath::Clamp((T - S).Size(), FMath::Abs(A - B) + KINDA_SMALL_NUMBER, (A + B) * .999f);
            const FVector Dir = (T - S).GetSafeNormal();
            const float X = (A * A - B * B + D * D) / (2.f * D);
            const float Y = FMath::Sqrt(FMath::Max(0.f, A * A - X * X));
            FVector Pole = (WantElbow - S) - Dir * FVector::DotProduct(WantElbow - S, Dir);
            if (Pole.IsNearlyZero()) Pole = (E - S) - Dir * FVector::DotProduct(E - S, Dir);
            Pole = Pole.GetSafeNormal();
            const FVector NewE = S + Dir * X + Pole * Y, NewH = S + Dir * D;
            MaxMiss = FMath::Max(MaxMiss, (T - NewH).Size());
            const FQuat Q1 = FQuat::FindBetweenNormals((E - S).GetSafeNormal(), (NewE - S).GetSafeNormal());
            const FQuat ArmQ = Q1 * ArmCS.GetRotation();
            const FQuat Fore0 = Q1 * ForeCS.GetRotation();
            const FQuat Q2 = FQuat::FindBetweenNormals(Q1.RotateVector(H - E).GetSafeNormal(), (NewH - NewE).GetSafeNormal());
            const FQuat ForeQ = Q2 * Fore0;
            const FQuat HandQ = WantHand.GetRotation();
            const FQuat ArmLocal = FTransform(ArmQ).GetRelativeTransform(FTransform(ShCS.GetRotation())).GetRotation().GetNormalized();
            const FQuat ForeLocal = FTransform(ForeQ).GetRelativeTransform(FTransform(ArmQ)).GetRotation().GetNormalized();
            const FQuat HandLocal = FTransform(HandQ).GetRelativeTransform(FTransform(ForeQ)).GetRotation().GetNormalized();
            APos.Add(LArm.GetLocation()); AScale.Add(LArm.GetScale3D()); ARot.Add(ArmLocal);
            FPos.Add(LFore.GetLocation()); FScale.Add(LFore.GetScale3D()); FRot.Add(ForeLocal);
            HPos.Add(LHand.GetLocation()); HScale.Add(LHand.GetScale3D()); HRot.Add(HandLocal);
        }
        bool bOk = Controller.SetBoneTrackKeys(ArmN, APos, ARot, AScale);
        bOk &= Controller.SetBoneTrackKeys(ForeN, FPos, FRot, FScale);
        bOk &= Controller.SetBoneTrackKeys(HandN, HPos, HRot, HScale);
        UE_LOG(LogTemp, Display, TEXT("ParryAnim ARMIK3 %s %s ok=%d maxMiss=%.3f shift=%.3f"), *Dst->GetName(), Side, bOk ? 1 : 0, MaxMiss, Shift);
    }
    GHipsOverride = nullptr;
    Controller.CloseBracket();
    Dst->MarkPackageDirty();
}
static FAutoConsoleCommand ArmIK3Cmd3(TEXT("Parry.ArmIK3"), TEXT("Arm IK with the idle hips and a sideways hand shift."), FConsoleCommandWithArgsDelegate::CreateStatic(&ArmIK3));

// Parry.EaseEnd <AnimPath> <FromKey>: from FromKey to the last key all bones move to the last pose with a smoothstep
// (speed goes to 0 at the end), so a clip that is held afterwards does not stop abruptly.
static void EaseEnd(const TArray<FString>& Args)
{
    if (Args.Num() < 2) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: Parry.EaseEnd <AnimPath> <FromKey>")); return; }
    UAnimSequence* Seq = LoadAnim(Args[0]);
    if (!Seq) return;
    const IAnimationDataModel* Model = Seq->GetDataModel();
    const int32 Last = Model->GetNumberOfKeys() - 1;
    const int32 From = FMath::Clamp(FCString::Atoi(*Args[1]), 0, Last - 1);
    TArray<FName> Names;
    Model->GetBoneTrackNames(Names);
    IAnimationDataController& Controller = Seq->GetController();
    Controller.OpenBracket(FText::FromString(TEXT("Ease end")));
    int32 Done = 0;
    for (const FName& Bone : Names)
    {
        TArray<FVector> Pos; TArray<FQuat> Rot; TArray<FVector> Scale;
        const FTransform A = Model->GetBoneTrackTransform(Bone, FFrameNumber(From));
        const FTransform B = Model->GetBoneTrackTransform(Bone, FFrameNumber(Last));
        for (int32 K = 0; K <= Last; ++K)
        {
            FTransform T = Model->GetBoneTrackTransform(Bone, FFrameNumber(K));
            if (K > From)
            {
                const float U = float(K - From) / float(Last - From);
                const float E = U * U * (3.f - 2.f * U);
                T.SetLocation(FMath::Lerp(A.GetLocation(), B.GetLocation(), E));
                T.SetRotation(FQuat::Slerp(A.GetRotation(), B.GetRotation(), E).GetNormalized());
                T.SetScale3D(FMath::Lerp(A.GetScale3D(), B.GetScale3D(), E));
            }
            Pos.Add(T.GetLocation()); Rot.Add(T.GetRotation()); Scale.Add(T.GetScale3D());
        }
        if (Controller.SetBoneTrackKeys(Bone, Pos, Rot, Scale)) ++Done;
    }
    Controller.CloseBracket();
    Seq->MarkPackageDirty();
    UE_LOG(LogTemp, Display, TEXT("ParryAnim EASEEND %s tracks=%d from=%d last=%d"), *Seq->GetName(), Done, From, Last);
}
static FAutoConsoleCommand EaseEndSmoothCmd(TEXT("Parry.EaseEndSmooth"), TEXT("Eases the last keys of a clip to a stop (smoothstep)."), FConsoleCommandWithArgsDelegate::CreateStatic(&EaseEnd));

static FAutoConsoleCommand BoneLogCmd(TEXT("Parry.BoneLog"), TEXT("Logs local rotation and position of bones per key."), FConsoleCommandWithArgsDelegate::CreateStatic(&BoneLog));

static void TrimAnim(const TArray<FString>& Args)
{
    if (Args.Num() < 3) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: Parry.TrimAnim <AnimPath> <StartSeconds> <EndSeconds>")); return; }
    UAnimSequence* Seq = LoadAnim(Args[0]);
    if (!Seq) return;
    const IAnimationDataModel* Model = Seq->GetDataModel();
    const FFrameRate Rate = Model->GetFrameRate();
    const int32 Frames = Model->GetNumberOfFrames();
    const int32 S = FMath::Clamp(Rate.AsFrameNumber(FCString::Atod(*Args[1])).Value, 0, Frames - 1);
    const int32 E = FMath::Clamp(Rate.AsFrameNumber(FCString::Atod(*Args[2])).Value, S + 1, Frames);
    bool bOk = true;
    // Keys run 0..Frames (inclusive), so drop keys E+1..Frames to make key E the new last key.
    if (E < Frames) bOk &= UE::Anim::AnimationData::Trim(Seq, TRange<FFrameNumber>(FFrameNumber(E + 1), FFrameNumber(Frames + 1)));
    if (S > 0) bOk &= UE::Anim::AnimationData::Trim(Seq, TRange<FFrameNumber>(FFrameNumber(0), FFrameNumber(S)));
    if (!bOk) UE_LOG(LogTemp, Error, TEXT("ParryAnim: trim failed for %s"), *Seq->GetName());
    Seq->MarkPackageDirty();
    UE_LOG(LogTemp, Display, TEXT("ParryAnim TRIM %s frames %d..%d of %d -> length %.3f"), *Seq->GetName(), S, E, Frames, Seq->GetPlayLength());
}

// Parry.ClampPelvis <AnimPath> <MaxZ>: pelvis never goes higher than MaxZ (component space, clip units),
// removes the baked "body rises with the jump" offset while keeping crouches.
static void ClampPelvis(const TArray<FString>& Args)
{
    if (Args.Num() < 2) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: Parry.ClampPelvis <AnimPath> <MaxZ>")); return; }
    UAnimSequence* Seq = LoadAnim(Args[0]);
    if (!Seq || !Seq->GetSkeleton()) return;
    const float MaxZ = FCString::Atof(*Args[1]);
    const IAnimationDataModel* Model = Seq->GetDataModel();
    const FReferenceSkeleton& Ref = Seq->GetSkeleton()->GetReferenceSkeleton();
    const FName PelvisBone = PelvisName(Ref);
    const int32 Pelvis = Ref.FindBoneIndex(PelvisBone);
    if (Pelvis == INDEX_NONE || !Model->IsValidBoneTrackName(PelvisBone)) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: no pelvis track")); return; }
    const int32 Parent = Ref.GetParentIndex(Pelvis);
    const int32 Keys = Model->GetNumberOfKeys();
    TArray<FVector> Pos; TArray<FQuat> Rot; TArray<FVector> Scale;
    int32 Changed = 0;
    for (int32 K = 0; K < Keys; ++K)
    {
        const FFrameNumber N(K);
        const FTransform Local = Model->GetBoneTrackTransform(PelvisBone, N);
        const FTransform ParentCS = Parent != INDEX_NONE ? ComponentTransform(Model, Ref, Parent, N) : FTransform::Identity;
        FTransform PelvisCS = Local * ParentCS;
        FVector L = PelvisCS.GetLocation();
        FTransform NewLocal = Local;
        if (L.Z > MaxZ)
        {
            L.Z = MaxZ;
            PelvisCS.SetLocation(L);
            NewLocal = PelvisCS.GetRelativeTransform(ParentCS);
            ++Changed;
        }
        Pos.Add(NewLocal.GetLocation()); Rot.Add(NewLocal.GetRotation()); Scale.Add(NewLocal.GetScale3D());
    }
    IAnimationDataController& Controller = Seq->GetController();
    Controller.OpenBracket(FText::FromString(TEXT("Clamp pelvis")));
    const bool bOk = Controller.SetBoneTrackKeys(PelvisBone, Pos, Rot, Scale);
    Controller.CloseBracket();
    Seq->MarkPackageDirty();
    UE_LOG(LogTemp, Display, TEXT("ParryAnim CLAMP %s keys=%d changed=%d ok=%d"), *Seq->GetName(), Keys, Changed, bOk ? 1 : 0);
}

// Parry.InPlace <AnimPath>: removes the baked forward travel of the pelvis (linear drift in X/Y from first
// to last key), keeps the per-frame sway. Logs the drift it removed.
static void InPlace(const TArray<FString>& Args)
{
    if (Args.Num() < 1) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: Parry.InPlace <AnimPath>")); return; }
    UAnimSequence* Seq = LoadAnim(Args[0]);
    if (!Seq || !Seq->GetSkeleton()) return;
    const IAnimationDataModel* Model = Seq->GetDataModel();
    const FReferenceSkeleton& Ref = Seq->GetSkeleton()->GetReferenceSkeleton();
    const FName PelvisBone = PelvisName(Ref);
    const int32 Pelvis = Ref.FindBoneIndex(PelvisBone);
    if (Pelvis == INDEX_NONE || !Model->IsValidBoneTrackName(PelvisBone)) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: no pelvis track")); return; }
    const int32 Parent = Ref.GetParentIndex(Pelvis);
    const int32 Keys = Model->GetNumberOfKeys();
    if (Keys < 2) return;
    TArray<FTransform> Local, ParentCS, PelvisCS;
    for (int32 K = 0; K < Keys; ++K)
    {
        const FFrameNumber N(K);
        Local.Add(Model->GetBoneTrackTransform(PelvisBone, N));
        ParentCS.Add(Parent != INDEX_NONE ? ComponentTransform(Model, Ref, Parent, N) : FTransform::Identity);
        PelvisCS.Add(Local.Last() * ParentCS.Last());
    }
    // Optional extra words: "z" also removes height drift, "yaw" also removes turning around the up axis.
    bool bZ = false, bYaw = false;
    for (int32 I = 1; I < Args.Num(); ++I) { bZ |= Args[I].Equals(TEXT("z"), ESearchCase::IgnoreCase); bYaw |= Args[I].Equals(TEXT("yaw"), ESearchCase::IgnoreCase); }
    FVector Drift = PelvisCS.Last().GetLocation() - PelvisCS[0].GetLocation();
    if (!bZ) Drift.Z = 0.f;
    FVector ConstOffset = FVector::ZeroVector;
    // With an offset the clip is only moved, its own travel is kept unless asked otherwise.
    for (int32 I = 1; I < Args.Num(); ++I) if (Args[I].StartsWith(TEXT("offset="), ESearchCase::IgnoreCase)) Drift = FVector::ZeroVector;
    // "addz=<units>" removes this much extra height over the clip (e.g. to match how far the capsule climbs).
    for (int32 I = 1; I < Args.Num(); ++I)
    {
        if (Args[I].StartsWith(TEXT("addz="), ESearchCase::IgnoreCase)) Drift.Z += FCString::Atof(*Args[I].Mid(5));
        // "offset=x,y,z" moves the whole clip by a constant amount (to line clips up with each other).
        if (Args[I].StartsWith(TEXT("offset="), ESearchCase::IgnoreCase))
        {
            TArray<FString> P; Args[I].Mid(7).ParseIntoArray(P, TEXT(","));
            if (P.Num() == 3) ConstOffset = FVector(FCString::Atof(*P[0]), FCString::Atof(*P[1]), FCString::Atof(*P[2]));
        }
        // "add=x,y,z" removes this extra linear travel (negative values put travel back in).
        if (Args[I].StartsWith(TEXT("add="), ESearchCase::IgnoreCase))
        {
            TArray<FString> P; Args[I].Mid(4).ParseIntoArray(P, TEXT(","));
            if (P.Num() == 3) Drift += FVector(FCString::Atof(*P[0]), FCString::Atof(*P[1]), FCString::Atof(*P[2]));
        }
    }
    // Yaw drift: heading of the pelvis forward axis in the horizontal plane, first vs last key.
    auto Heading = [](const FTransform& T) { FVector F = T.GetRotation().GetAxisX(); F.Z = 0.f; return FMath::Atan2(F.Y, F.X); };
    const float YawDrift = bYaw ? FMath::FindDeltaAngleRadians(Heading(PelvisCS[0]), Heading(PelvisCS.Last())) : 0.f;
    TArray<FVector> Pos; TArray<FQuat> Rot; TArray<FVector> Scale;
    for (int32 K = 0; K < Keys; ++K)
    {
        FTransform CS = PelvisCS[K];
        const float Alpha = float(K) / float(Keys - 1);
        CS.SetLocation(CS.GetLocation() - Drift * Alpha + ConstOffset);
        if (bYaw)
        {
            // Rotate pelvis back around the vertical axis (through its first-frame position).
            const FQuat Undo(FVector::UpVector, -YawDrift * Alpha);
            const FVector Pivot = PelvisCS[0].GetLocation();
            CS.SetLocation(Pivot + Undo.RotateVector(CS.GetLocation() - Pivot));
            CS.SetRotation(Undo * CS.GetRotation());
        }
        const FTransform NewLocal = CS.GetRelativeTransform(ParentCS[K]);
        Pos.Add(NewLocal.GetLocation()); Rot.Add(NewLocal.GetRotation()); Scale.Add(NewLocal.GetScale3D());
    }
    IAnimationDataController& Controller = Seq->GetController();
    Controller.OpenBracket(FText::FromString(TEXT("Remove forward drift")));
    const bool bOk = Controller.SetBoneTrackKeys(PelvisBone, Pos, Rot, Scale);
    Controller.CloseBracket();
    Seq->MarkPackageDirty();
    UE_LOG(LogTemp, Display, TEXT("ParryAnim INPLACE %s drift=(%.4f, %.4f, %.4f) yaw=%.1f ok=%d"), *Seq->GetName(), Drift.X, Drift.Y, Drift.Z, FMath::RadiansToDegrees(YawDrift), bOk ? 1 : 0);
}

// Parry.PinPelvis <AnimPath>: pelvis X/Y stay at the first key's position for the whole clip (height and
// rotation are kept). For in-air flips where the body must turn on the spot instead of travelling.
static void PinPelvis(const TArray<FString>& Args)
{
    if (Args.Num() < 1) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: Parry.PinPelvis <AnimPath>")); return; }
    UAnimSequence* Seq = LoadAnim(Args[0]);
    if (!Seq || !Seq->GetSkeleton()) return;
    const IAnimationDataModel* Model = Seq->GetDataModel();
    const FReferenceSkeleton& Ref = Seq->GetSkeleton()->GetReferenceSkeleton();
    const FName PelvisBone = PelvisName(Ref);
    const int32 Pelvis = Ref.FindBoneIndex(PelvisBone);
    if (Pelvis == INDEX_NONE || !Model->IsValidBoneTrackName(PelvisBone)) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: no pelvis track")); return; }
    const int32 Parent = Ref.GetParentIndex(Pelvis);
    const int32 Keys = Model->GetNumberOfKeys();
    TArray<FVector> Pos; TArray<FQuat> Rot; TArray<FVector> Scale;
    FVector First = FVector::ZeroVector, MinP(FLT_MAX), MaxP(-FLT_MAX);
    for (int32 K = 0; K < Keys; ++K)
    {
        const FFrameNumber N(K);
        const FTransform Local = Model->GetBoneTrackTransform(PelvisBone, N);
        const FTransform ParentCS = Parent != INDEX_NONE ? ComponentTransform(Model, Ref, Parent, N) : FTransform::Identity;
        FTransform PelvisCS = Local * ParentCS;
        FVector L = PelvisCS.GetLocation();
        if (K == 0) First = L;
        MinP = MinP.ComponentMin(L); MaxP = MaxP.ComponentMax(L);
        L.X = First.X; L.Y = First.Y;
        PelvisCS.SetLocation(L);
        const FTransform NewLocal = PelvisCS.GetRelativeTransform(ParentCS);
        Pos.Add(NewLocal.GetLocation()); Rot.Add(NewLocal.GetRotation()); Scale.Add(NewLocal.GetScale3D());
    }
    IAnimationDataController& Controller = Seq->GetController();
    Controller.OpenBracket(FText::FromString(TEXT("Pin pelvis")));
    const bool bOk = Controller.SetBoneTrackKeys(PelvisBone, Pos, Rot, Scale);
    Controller.CloseBracket();
    Seq->MarkPackageDirty();
    UE_LOG(LogTemp, Display, TEXT("ParryAnim PIN %s keys=%d x=[%.3f..%.3f] y=[%.3f..%.3f] z=[%.3f..%.3f] ok=%d"), *Seq->GetName(), Keys, MinP.X, MaxP.X, MinP.Y, MaxP.Y, MinP.Z, MaxP.Z, bOk ? 1 : 0);
}

// Reference pose of a bone in component space.
static FTransform RefComponentTransform(const FReferenceSkeleton& Ref, int32 Bone)
{
    FTransform Result = FTransform::Identity;
    while (Bone != INDEX_NONE) { Result = Result * Ref.GetRefBonePose()[Bone]; Bone = Ref.GetParentIndex(Bone); }
    return Result;
}

// Parry.Retarget <SourceAnim> <TargetAnim>: copies the motion of a UE-mannequin-named clip (pelvis, spine_01,
// upperarm_l ...) onto a clip of a Mixamo skeleton (Hips, Spine, LeftArm ...). Rotations are transferred as
// component-space deltas from each skeleton's reference pose; the target clip gets the source's length.
static void Retarget(const TArray<FString>& Args)
{
    if (Args.Num() < 2) { UE_LOG(LogTemp, Error, TEXT("ParryAnim: Parry.Retarget <SourceAnim> <TargetAnim>")); return; }
    UAnimSequence* Src = LoadAnim(Args[0]);
    UAnimSequence* Dst = LoadAnim(Args[1]);
    if (!Src || !Dst || !Src->GetSkeleton() || !Dst->GetSkeleton()) return;
    static const TCHAR* Map[][2] = {
        {TEXT("pelvis"), TEXT("Hips")}, {TEXT("spine_01"), TEXT("Spine")}, {TEXT("spine_02"), TEXT("Spine1")}, {TEXT("spine_03"), TEXT("Spine2")},
        {TEXT("neck_01"), TEXT("Neck")}, {TEXT("head"), TEXT("Head")},
        {TEXT("clavicle_l"), TEXT("LeftShoulder")}, {TEXT("upperarm_l"), TEXT("LeftArm")}, {TEXT("lowerarm_l"), TEXT("LeftForeArm")}, {TEXT("hand_l"), TEXT("LeftHand")},
        {TEXT("clavicle_r"), TEXT("RightShoulder")}, {TEXT("upperarm_r"), TEXT("RightArm")}, {TEXT("lowerarm_r"), TEXT("RightForeArm")}, {TEXT("hand_r"), TEXT("RightHand")},
        {TEXT("thigh_l"), TEXT("LeftUpLeg")}, {TEXT("calf_l"), TEXT("LeftLeg")}, {TEXT("foot_l"), TEXT("LeftFoot")}, {TEXT("ball_l"), TEXT("LeftToeBase")},
        {TEXT("thigh_r"), TEXT("RightUpLeg")}, {TEXT("calf_r"), TEXT("RightLeg")}, {TEXT("foot_r"), TEXT("RightFoot")}, {TEXT("ball_r"), TEXT("RightToeBase")}};
    const IAnimationDataModel* SM = Src->GetDataModel();
    const FReferenceSkeleton& SR = Src->GetSkeleton()->GetReferenceSkeleton();
    const FReferenceSkeleton& DR = Dst->GetSkeleton()->GetReferenceSkeleton();
    TMap<int32, int32> DstToSrc;
    for (const auto& Pair : Map)
    {
        const int32 S = SR.FindBoneIndex(Pair[0]), D = DR.FindBoneIndex(Pair[1]);
        if (S != INDEX_NONE && D != INDEX_NONE) DstToSrc.Add(D, S);
    }
    const int32 Keys = SM->GetNumberOfKeys();
    const int32 NumDst = DR.GetNum();
    TArray<FTransform> DstRefCS; DstRefCS.SetNum(NumDst);
    for (int32 B = 0; B < NumDst; ++B) DstRefCS[B] = RefComponentTransform(DR, B);
    // Per bone key arrays for the target.
    TArray<TArray<FVector>> Pos; TArray<TArray<FQuat>> Rot; TArray<TArray<FVector>> Scl;
    Pos.SetNum(NumDst); Rot.SetNum(NumDst); Scl.SetNum(NumDst);
    for (int32 K = 0; K < Keys; ++K)
    {
        const FFrameNumber N(K);
        TArray<FTransform> DstCS; DstCS.SetNum(NumDst);
        for (int32 B = 0; B < NumDst; ++B) // parents come before children in a reference skeleton
        {
            const int32 Parent = DR.GetParentIndex(B);
            const FTransform ParentCS = Parent != INDEX_NONE ? DstCS[Parent] : FTransform::Identity;
            FTransform Local = DR.GetRefBonePose()[B];
            if (const int32* S = DstToSrc.Find(B))
            {
                const FTransform SrcCS = ComponentTransform(SM, SR, *S, N);
                const FTransform SrcRefCS = RefComponentTransform(SR, *S);
                const FQuat Delta = SrcCS.GetRotation() * SrcRefCS.GetRotation().Inverse();
                FTransform CS(Delta * DstRefCS[B].GetRotation(), (ParentCS.TransformPosition(Local.GetLocation())), FVector::OneVector);
                if (Parent == INDEX_NONE || !DstToSrc.Contains(Parent)) // root of the mapped chain: carry the pelvis offset
                    CS.SetLocation(DstRefCS[B].GetLocation() + (SrcCS.GetLocation() - SrcRefCS.GetLocation()));
                Local = CS.GetRelativeTransform(ParentCS);
                Local.SetScale3D(DR.GetRefBonePose()[B].GetScale3D());
            }
            DstCS[B] = Local * ParentCS;
            Pos[B].Add(Local.GetLocation()); Rot[B].Add(Local.GetRotation()); Scl[B].Add(Local.GetScale3D());
        }
    }
    IAnimationDataController& C = Dst->GetController();
    C.OpenBracket(FText::FromString(TEXT("Retarget")));
    C.SetFrameRate(SM->GetFrameRate());
    C.SetNumberOfFrames(FFrameNumber(SM->GetNumberOfFrames()));
    int32 Written = 0;
    for (int32 B = 0; B < NumDst; ++B)
    {
        const FName Name = DR.GetBoneName(B);
        if (!Dst->GetDataModel()->IsValidBoneTrackName(Name)) C.AddBoneCurve(Name);
        if (C.SetBoneTrackKeys(Name, Pos[B], Rot[B], Scl[B])) ++Written;
    }
    C.CloseBracket();
    Dst->MarkPackageDirty();
    UE_LOG(LogTemp, Display, TEXT("ParryAnim RETARGET %s -> %s keys=%d mapped=%d tracks=%d length=%.3f"), *Src->GetName(), *Dst->GetName(), Keys, DstToSrc.Num(), Written, Dst->GetPlayLength());
}

static FAutoConsoleCommand RetargetCmd(TEXT("Parry.Retarget"), TEXT("Copies a UE-mannequin clip onto a Mixamo-skeleton clip."), FConsoleCommandWithArgsDelegate::CreateStatic(&Retarget));
static FAutoConsoleCommand InPlaceCmd(TEXT("Parry.InPlace"), TEXT("Removes baked forward travel of the pelvis."), FConsoleCommandWithArgsDelegate::CreateStatic(&InPlace));
static FAutoConsoleCommand PinCmd(TEXT("Parry.PinPelvis"), TEXT("Pelvis X/Y stay at the first key (turn on the spot)."), FConsoleCommandWithArgsDelegate::CreateStatic(&PinPelvis));
static FAutoConsoleCommand ClampCmd(TEXT("Parry.ClampPelvis"), TEXT("Pelvis never higher than MaxZ (removes baked jump height)."), FConsoleCommandWithArgsDelegate::CreateStatic(&ClampPelvis));
static FAutoConsoleCommand InfoCmd(TEXT("Parry.AnimInfo"), TEXT("Logs pelvis/foot height per frame of an animation."), FConsoleCommandWithArgsDelegate::CreateStatic(&AnimInfo));
static FAutoConsoleCommand TrimCmd(TEXT("Parry.TrimAnim"), TEXT("Keeps only [Start, End] seconds of an animation."), FConsoleCommandWithArgsDelegate::CreateStatic(&TrimAnim));
}
#endif
