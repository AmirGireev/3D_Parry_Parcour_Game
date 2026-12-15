#include "CombatPreviewAnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNode_SequencePlayer.h"
#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "Animation/AttributesRuntime.h"
#include "HAL/IConsoleManager.h"

// How far the legs are straightened during the fall (0 = clip as is, 1 = fully stretched).
static TAutoConsoleVariable<float> CVarParrySpineLean(TEXT("Hero.ParrySpineLean"), .4f, TEXT("Parry pose: how much of the clip's torso lean the spine takes over (0 = upright like the base pose, 1 = as in the clip)."));
static TAutoConsoleVariable<float> CVarParryHandRight(TEXT("Hero.ParryHandRight"), 15.f, TEXT("Parry pose: moves the right hand this many cm to the character's right (katana more central). 0 = clip as it is."));
static TAutoConsoleVariable<float> CVarParryHandBack(TEXT("Hero.ParryHandBack"), 20.f, TEXT("Parry pose: moves the right hand this many cm back towards the body. -1 = automatic (katana tip and grip the same distance from the body)."));
static TAutoConsoleVariable<float> CVarParryKeepTip(TEXT("Hero.ParryKeepTip"), 1.f, TEXT("Parry pose: 0..1, how strongly the hand turns so the katana tip stays where it was (0 = hand keeps its rotation)."));
static TAutoConsoleVariable<float> CVarAirDashHeadUp(TEXT("Hero.AirDashHeadUp"), 25.f, TEXT("Air dash pose: degrees the head is tipped back (up) so the pose looks straighter. 0 = clip as it is."));
static TAutoConsoleVariable<float> CVarParryUpright(TEXT("Hero.ParryUpright"), .75f, TEXT("Parry pose: 0..1, how much of the running/standing torso lean is taken out of the parry pose (so the hand sits equally high when standing and running). 0 = off."));
static TAutoConsoleVariable<int32> CVarParryProbe(TEXT("Hero.ParryProbe"), 0, TEXT("1 = log torso lean and right hand position (cm, relative to the hips) while the parry pose is on, to compare standing and running."));
static TAutoConsoleVariable<float> CVarLegStretch(TEXT("Hero.LegStretch"), .55f, TEXT("Falling: how far the knees are straightened (0..1)."));

// Bone (and everything below it) that the upper-body overlay leaves alone, e.g. the neck so the head keeps its normal pose.
FName GCombatOverlayKeepRoot = NAME_None;
// Filled by the hero's anim instance on the game thread: katana tip in the space of the right hand bone (skeleton units).
FVector GCombatKatanaTipLocal = FVector::ZeroVector;
bool GCombatKatanaTipValid = false;

struct FCombatPreviewNode : FAnimNode_Base
{
    FAnimNode_SequencePlayer_Standalone Current, Previous;
    UAnimSequence* Wanted = nullptr;
    float Rate = 1.f, Blend = 1.f;
    float BlendTime = .12f, PendingBlendTime = .12f, PendingSyncShift = 0.f;
    bool PendingSync = false;
    bool Loop = true, Pending = false, HasPrevious = false;
    FVector GuardDirection=FVector(-.65,.35,.7);
    bool LimitArms=false;
    bool SnapNext=false; // next clip switch happens without crossfade
    float ArmSpread=0.f, ArmSpreadNow=0.f;
    // Right-hand grip: the finger bones (everything below the right hand) are copied from a reference clip
    // frame where the hand holds the sword, so the fist looks like in the original animation.
    UAnimSequence* GripClip=nullptr;
    float GripTime=0.f;
    void GripRightHand(FPoseContext& Out)
    {
        if (!GripClip) return;
        const FBoneContainer& Bones=Out.Pose.GetBoneContainer();
        int32 HandRef=Bones.GetReferenceSkeleton().FindBoneIndex(TEXT("RightHand"));
        if (HandRef==INDEX_NONE) HandRef=Bones.GetReferenceSkeleton().FindBoneIndex(TEXT("hand_r"));
        if (HandRef==INDEX_NONE) return;
        const FCompactPoseBoneIndex Hand=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(HandRef));
        if (Hand.GetInt()==INDEX_NONE) return;
        FPoseContext Ref(Out);
        FBlendedCurve Curve; Curve.InitFrom(Out.Curve);
        UE::Anim::FStackAttributeContainer Attr;
        FAnimationPoseData Data(Ref.Pose, Curve, Attr);
        GripClip->GetAnimationPose(Data, FAnimExtractContext(double(GripTime), false));
        for (FCompactPoseBoneIndex I : Out.Pose.ForEachBoneIndex())
            if (Bones.BoneIsChildOf(I, Hand)) Out.Pose[I]=Ref.Pose[I];
    }    // Rotates both upper arms away from the body (sideways) by ArmSpreadNow degrees.
    void SpreadArms(FPoseContext& Out)
    {
        if (ArmSpreadNow <= .01f) return;
        const FBoneContainer& Bones=Out.Pose.GetBoneContainer();
        const FReferenceSkeleton& Ref=Bones.GetReferenceSkeleton();
        FCSPose<FCompactPose> CS;
        CS.InitPose(Out.Pose);
        static const TCHAR* ArmBones[][2] = {
            {TEXT("upperarm_l"), TEXT("lowerarm_l")}, {TEXT("upperarm_r"), TEXT("lowerarm_r")},
            {TEXT("LeftArm"), TEXT("LeftForeArm")}, {TEXT("RightArm"), TEXT("RightForeArm")}};
        for (const auto& Pair : ArmBones)
        {
            const int32 UpperRef=Ref.FindBoneIndex(FName(Pair[0])), LowerRef=Ref.FindBoneIndex(FName(Pair[1]));
            if (UpperRef==INDEX_NONE || LowerRef==INDEX_NONE) continue;
            const FCompactPoseBoneIndex Upper=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(UpperRef));
            const FCompactPoseBoneIndex Lower=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(LowerRef));
            if (Upper.GetInt()==INDEX_NONE || Lower.GetInt()==INDEX_NONE) continue;
            FTransform UpperCS=CS.GetComponentSpaceTransform(Upper);
            const FVector Dir=(CS.GetComponentSpaceTransform(Lower).GetLocation()-UpperCS.GetLocation()).GetSafeNormal();
            // Mesh space: X is sideways (left arm at +X), Y forward, Z up.
            const FVector OutSide(FMath::Sign(UpperCS.GetLocation().X), 0.f, 0.f);
            FVector Axis=FVector::CrossProduct(Dir, OutSide);
            if (OutSide.IsZero() || !Axis.Normalize()) continue;
            UpperCS.SetRotation(FQuat(Axis, FMath::DegreesToRadians(ArmSpreadNow))*UpperCS.GetRotation());
            const FCompactPoseBoneIndex Parent=Out.Pose.GetParentBoneIndex(Upper);
            Out.Pose[Upper]=UpperCS.GetRelativeTransform(CS.GetComponentSpaceTransform(Parent));
        }
    }
    // Air dash pose: the head is tipped back (Hero.AirDashHeadUp degrees, split over neck and head) so it sits higher and
    // the pose looks straighter. Weighted by how much of the air-dash clip is in the current mix.
    float AirDashWeight=0.f;
    void LiftHead(FPoseContext& Out)
    {
        const float Deg=AirDashWeight*CVarAirDashHeadUp.GetValueOnAnyThread();
        if (FMath::Abs(Deg)<.01f) return;
        const FBoneContainer& Bones=Out.Pose.GetBoneContainer();
        const FReferenceSkeleton& Ref=Bones.GetReferenceSkeleton();
        auto Find=[&](const TCHAR* A, const TCHAR* B)
        {
            int32 R=Ref.FindBoneIndex(FName(A));
            if (R==INDEX_NONE) R=Ref.FindBoneIndex(FName(B));
            return R==INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(R));
        };
        const FCompactPoseBoneIndex Chain[2]={Find(TEXT("Neck"),TEXT("neck_01")), Find(TEXT("Head"),TEXT("head"))};
        // Mesh space: Y forward, Z up, X sideways -> a positive turn about X tips the face from forward towards up.
        const FQuat Q(FVector::XAxisVector, FMath::DegreesToRadians(Deg*.5f));
        for (const FCompactPoseBoneIndex B : Chain)
        {
            if (B.GetInt()==INDEX_NONE) continue;
            FCSPose<FCompactPose> CS;
            CS.InitPose(Out.Pose);
            FTransform BoneCS=CS.GetComponentSpaceTransform(B);
            BoneCS.SetRotation((Q*BoneCS.GetRotation()).GetNormalized());
            Out.Pose[B]=BoneCS.GetRelativeTransform(CS.GetComponentSpaceTransform(Out.Pose.GetParentBoneIndex(B)));
        }
    }
    float ArmDrop=0.f;
    void LowerArms(FPoseContext& Out)
    {
        if (!LimitArms) return;
        const FBoneContainer& Bones=Out.Pose.GetBoneContainer();
        const FReferenceSkeleton& Ref=Bones.GetReferenceSkeleton();
        FCSPose<FCompactPose> CS;
        CS.InitPose(Out.Pose);
        // Rotation that turns direction Dir ArmDrop degrees further down than the clip
        // (never past almost straight down), keeping its heading.
        const float DropRad=FMath::DegreesToRadians(ArmDrop);
        const float FloorRad=FMath::DegreesToRadians(-85.f);
        if (DropRad<=0.f) return;
        auto DownTo=[DropRad,FloorRad](const FVector& Dir)->FQuat
        {
            if (Dir.IsNearlyZero()) return FQuat::Identity;
            const float Elev=FMath::Asin(FMath::Clamp(Dir.Z,-1.f,1.f));
            const float Want=FMath::Max(Elev-DropRad, FMath::Min(FloorRad, Elev));
            if (Want>=Elev-KINDA_SMALL_NUMBER) return FQuat::Identity;
            FVector Flat(Dir.X,Dir.Y,0.f);
            if (!Flat.Normalize()) return FQuat::Identity;
            return FQuat::FindBetweenNormals(Dir, Flat*FMath::Cos(Want)+FVector(0,0,FMath::Sin(Want)));
        };
        // Upper arm, forearm, hand: UE mannequin names or Mixamo names.
        static const TCHAR* ArmBones[][3] = {
            {TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l")}, {TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r")},
            {TEXT("LeftArm"), TEXT("LeftForeArm"), TEXT("LeftHand")}, {TEXT("RightArm"), TEXT("RightForeArm"), TEXT("RightHand")}};
        for (const auto& Chain : ArmBones)
        {
            const int32 UpperRef=Ref.FindBoneIndex(FName(Chain[0]));
            const int32 LowerRef=Ref.FindBoneIndex(FName(Chain[1]));
            const int32 HandRef=Ref.FindBoneIndex(FName(Chain[2]));
            if (UpperRef==INDEX_NONE || LowerRef==INDEX_NONE || HandRef==INDEX_NONE) continue;
            const FCompactPoseBoneIndex Upper=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(UpperRef));
            const FCompactPoseBoneIndex Lower=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(LowerRef));
            const FCompactPoseBoneIndex Hand=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(HandRef));
            if (Upper.GetInt()==INDEX_NONE || Lower.GetInt()==INDEX_NONE || Hand.GetInt()==INDEX_NONE) continue;
            FTransform UpperCS=CS.GetComponentSpaceTransform(Upper);
            FTransform LowerCS=CS.GetComponentSpaceTransform(Lower);
            const FVector Shoulder=UpperCS.GetLocation();
            // Upper arm (shoulder -> elbow) lowered; the forearm and hand swing along.
            const FQuat DU=DownTo((LowerCS.GetLocation()-Shoulder).GetSafeNormal());
            UpperCS.SetRotation(DU*UpperCS.GetRotation());
            LowerCS.SetLocation(Shoulder+DU.RotateVector(LowerCS.GetLocation()-Shoulder));
            LowerCS.SetRotation(DU*LowerCS.GetRotation());
            const FCompactPoseBoneIndex Parent=Out.Pose.GetParentBoneIndex(Upper);
            Out.Pose[Upper]=UpperCS.GetRelativeTransform(CS.GetComponentSpaceTransform(Parent));
            Out.Pose[Lower]=LowerCS.GetRelativeTransform(UpperCS);
        }
    }
    // Legs while falling: the fall clip keeps the knees tucked, here the feet are pushed away from the hips so the
    // legs are longer (two-bone IK per leg, the knee keeps pointing the way it did).
    float LegStretch=0.f, LegStretchNow=0.f;
    static void SolveTwoBone(FPoseContext& Out, FCSPose<FCompactPose>& CS, FCompactPoseBoneIndex U, FCompactPoseBoneIndex L, FCompactPoseBoneIndex H, const FVector& Want, FVector Pole)
    {
        FTransform UCS=CS.GetComponentSpaceTransform(U), LCS=CS.GetComponentSpaceTransform(L), HCS=CS.GetComponentSpaceTransform(H);
        const FVector S=UCS.GetLocation(), E=LCS.GetLocation(), Hp=HCS.GetLocation();
        const float l1=(E-S).Size(), l2=(Hp-E).Size();
        const float Dist=(Want-S).Size();
        if (Dist < KINDA_SMALL_NUMBER || l1 < KINDA_SMALL_NUMBER || l2 < KINDA_SMALL_NUMBER) return;
        const FVector Dir=(Want-S)/Dist;
        const float D=FMath::Clamp(Dist, FMath::Abs(l1-l2)+KINDA_SMALL_NUMBER, (l1+l2)*.999f);
        const float A=(l1*l1-l2*l2+D*D)/(2.f*D);
        const float Hgt=FMath::Sqrt(FMath::Max(0.f,l1*l1-A*A));
        Pole-=Dir*FVector::DotProduct(Pole,Dir);
        if (!Pole.Normalize()) return;
        const FVector NewE=S+Dir*A+Pole*Hgt;
        const FVector NewH=S+Dir*D;
        const FQuat DU=FQuat::FindBetweenNormals((E-S).GetSafeNormal(),(NewE-S).GetSafeNormal());
        const FQuat DL=FQuat::FindBetweenNormals(DU.RotateVector((Hp-E).GetSafeNormal()),(NewH-NewE).GetSafeNormal());
        if (DU.ContainsNaN() || DL.ContainsNaN() || NewE.ContainsNaN() || NewH.ContainsNaN()) return;
        UCS.SetRotation((DU*UCS.GetRotation()).GetNormalized());
        LCS.SetLocation(NewE);
        LCS.SetRotation((DL*DU*LCS.GetRotation()).GetNormalized());
        HCS.SetLocation(NewH); // the foot keeps its own rotation
        const FCompactPoseBoneIndex PU=Out.Pose.GetParentBoneIndex(U);
        Out.Pose[U]=PU.GetInt()==INDEX_NONE ? UCS : UCS.GetRelativeTransform(CS.GetComponentSpaceTransform(PU));
        Out.Pose[L]=LCS.GetRelativeTransform(UCS);
        Out.Pose[H]=HCS.GetRelativeTransform(LCS);
    }
    void StretchLegs(FPoseContext& Out)
    {
        if (LegStretchNow <= .01f) return;
        const float Amount=FMath::Clamp(CVarLegStretch.GetValueOnAnyThread()*LegStretchNow, 0.f, 1.f);
        const FBoneContainer& Bones=Out.Pose.GetBoneContainer();
        const FReferenceSkeleton& Ref=Bones.GetReferenceSkeleton();
        static const TCHAR* LegBones[][3] = {
            {TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l")}, {TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r")},
            {TEXT("LeftUpLeg"), TEXT("LeftLeg"), TEXT("LeftFoot")}, {TEXT("RightUpLeg"), TEXT("RightLeg"), TEXT("RightFoot")}};
        for (const auto& Chain : LegBones)
        {
            const int32 UR=Ref.FindBoneIndex(FName(Chain[0])), LR=Ref.FindBoneIndex(FName(Chain[1])), HR=Ref.FindBoneIndex(FName(Chain[2]));
            if (UR==INDEX_NONE || LR==INDEX_NONE || HR==INDEX_NONE) continue;
            const FCompactPoseBoneIndex U=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(UR));
            const FCompactPoseBoneIndex L=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(LR));
            const FCompactPoseBoneIndex H=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(HR));
            if (U.GetInt()==INDEX_NONE || L.GetInt()==INDEX_NONE || H.GetInt()==INDEX_NONE) continue;
            FCSPose<FCompactPose> CS;
            CS.InitPose(Out.Pose);
            const FVector S=CS.GetComponentSpaceTransform(U).GetLocation();
            const FVector E=CS.GetComponentSpaceTransform(L).GetLocation();
            const FVector F=CS.GetComponentSpaceTransform(H).GetLocation();
            const float Reach=((E-S).Size()+(F-E).Size())*.985f;
            const float D=(F-S).Size();
            if (D < KINDA_SMALL_NUMBER || D >= Reach) continue;
            const FVector Dir=(F-S)/D;
            FVector Pole=(E-S)-Dir*FVector::DotProduct(E-S,Dir);
            if (Pole.IsNearlyZero()) Pole=FVector(0.f,1.f,0.f); // mesh space: Y is forward
            SolveTwoBone(Out, CS, U, L, H, S+Dir*FMath::Lerp(D,Reach,Amount), Pole);
        }
    }
    // Parry pose, right hand (all values tunable in the console):
    //  Hero.ParryHandRight: wrist moves this many cm to the character's right.
    //  Hero.ParryHandBack:  wrist moves this many cm back towards the body; -1 = automatic, just far enough that the
    //                       katana tip and the grip are the same distance from the body (front/back).
    //  Hero.ParryKeepTip:   0..1, how strongly the hand turns around the wrist so the katana tip stays where it was.
    // The elbow follows (two-bone IK). Fades with the overlay (Weight).
    void ShiftParryHand(FPoseContext& Out, float Weight)
    {
        const float Shift=CVarParryHandRight.GetValueOnAnyThread();
        const float BackCvar=CVarParryHandBack.GetValueOnAnyThread();
        const float KeepTip=FMath::Clamp(CVarParryKeepTip.GetValueOnAnyThread(),0.f,1.f);
        if (Weight <= .001f || (FMath::IsNearlyZero(Shift) && FMath::IsNearlyZero(BackCvar) && BackCvar >= 0.f)) return;
        const FBoneContainer& Bones=Out.Pose.GetBoneContainer();
        const FReferenceSkeleton& Ref=Bones.GetReferenceSkeleton();
        static const TCHAR* Arms[][4] = {
            {TEXT("RightArm"), TEXT("RightForeArm"), TEXT("RightHand"), TEXT("LeftArm")},
            {TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("upperarm_l")}};
        for (const auto& Chain : Arms)
        {
            const int32 UR=Ref.FindBoneIndex(FName(Chain[0])), LR=Ref.FindBoneIndex(FName(Chain[1])), HR=Ref.FindBoneIndex(FName(Chain[2])), OR=Ref.FindBoneIndex(FName(Chain[3]));
            if (UR==INDEX_NONE || LR==INDEX_NONE || HR==INDEX_NONE || OR==INDEX_NONE) continue;
            const FCompactPoseBoneIndex U=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(UR));
            const FCompactPoseBoneIndex L=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(LR));
            const FCompactPoseBoneIndex H=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(HR));
            const FCompactPoseBoneIndex O=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(OR));
            if (U.GetInt()==INDEX_NONE || L.GetInt()==INDEX_NONE || H.GetInt()==INDEX_NONE || O.GetInt()==INDEX_NONE) continue;
            FCSPose<FCompactPose> CS;
            CS.InitPose(Out.Pose);
            const FVector S=CS.GetComponentSpaceTransform(U).GetLocation();
            const FVector E=CS.GetComponentSpaceTransform(L).GetLocation();
            const FVector F=CS.GetComponentSpaceTransform(H).GetLocation();
            // Character's right = from the left to the right upper arm (horizontal), independent of the mesh axis conventions.
            FVector Right=S-CS.GetComponentSpaceTransform(O).GetLocation();
            Right.Z=0.f;
            if (!Right.Normalize()) return;
            // Mesh scale: the bones are in skeleton units, the cvar is in cm.
            const float Scale=Out.AnimInstanceProxy ? FMath::Max(KINDA_SMALL_NUMBER, Out.AnimInstanceProxy->GetComponentTransform().GetScale3D().GetAbsMax()) : 1.f;
            // Character's forward (horizontal): right x up (UE is left-handed).
            const FVector Fwd=FVector::CrossProduct(Right, FVector::UpVector).GetSafeNormal();
            // Katana tip before the move (component space): hand position + hand rotation applied to the tip offset in hand space.
            const FTransform HandCS=CS.GetComponentSpaceTransform(H);
            const bool bTip=GCombatKatanaTipValid;
            const FVector TipOld=bTip ? F+HandCS.GetRotation().RotateVector(GCombatKatanaTipLocal) : F;
            // Back: automatic = as far as the tip is behind the grip; otherwise the cvar in cm.
            float Back=BackCvar/Scale;
            if (BackCvar < 0.f) Back=bTip ? FMath::Max(0.f, FVector::DotProduct(F-TipOld, Fwd)) : 0.f;
            FVector Want=F+(Right*(Shift/Scale)-Fwd*Back)*Weight;
            const float Reach=((E-S).Size()+(F-E).Size())*.985f;
            const float D=(Want-S).Size();
            if (D < KINDA_SMALL_NUMBER) return;
            if (D > Reach) Want=S+(Want-S)/D*Reach;
            const FVector Dir=(F-S).GetSafeNormal();
            FVector Pole=(E-S)-Dir*FVector::DotProduct(E-S,Dir);
            if (Pole.IsNearlyZero()) return;
            SolveTwoBone(Out, CS, U, L, H, Want, Pole);
            // Turn the hand around the wrist so the blade points to where the tip was: the katana ends up straighter, the tip stays put.
            if (bTip && KeepTip > .001f)
            {
                FCSPose<FCompactPose> CS2;
                CS2.InitPose(Out.Pose);
                FTransform HandNow=CS2.GetComponentSpaceTransform(H);
                const FVector V0=TipOld-F;                    // wrist -> tip before
                const FVector V1=TipOld-HandNow.GetLocation(); // wrist -> old tip place now
                if (V0.SizeSquared() > KINDA_SMALL_NUMBER && V1.SizeSquared() > KINDA_SMALL_NUMBER)
                {
                    const FQuat Turn=FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(V0, V1), KeepTip);
                    HandNow.SetRotation((Turn*HandNow.GetRotation()).GetNormalized());
                    Out.Pose[H]=HandNow.GetRelativeTransform(CS2.GetComponentSpaceTransform(L));
                }
            }
            return;
        }
    }
    void AimGuard(FPoseContext& Out)
    {
        if (!Wanted || !Wanted->GetName().Contains(TEXT("Hero_Parry"))) return;
        const FBoneContainer& Bones=Out.Pose.GetBoneContainer();
        const FReferenceSkeleton& Ref=Bones.GetReferenceSkeleton();
        int32 HandRef=INDEX_NONE;
        for (int32 I=0;I<Ref.GetNum();++I) if (Ref.GetBoneName(I).ToString().EndsWith(TEXT("RightHand"))) { HandRef=I; break; }
        const int32 BaseRef=Ref.FindBoneIndex(TEXT("BladeBase")), TipRef=Ref.FindBoneIndex(TEXT("BladeTip"));
        if (HandRef==INDEX_NONE || BaseRef==INDEX_NONE || TipRef==INDEX_NONE) return;
        const FCompactPoseBoneIndex Hand=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(HandRef));
        const FCompactPoseBoneIndex Base=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(BaseRef));
        const FCompactPoseBoneIndex Tip=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(TipRef));
        if (Hand.GetInt()==INDEX_NONE || Base.GetInt()==INDEX_NONE || Tip.GetInt()==INDEX_NONE) return;
        FCSPose<FCompactPose> CS;
        CS.InitPose(Out.Pose);
        const FVector Axis=(CS.GetComponentSpaceTransform(Tip).GetLocation()-CS.GetComponentSpaceTransform(Base).GetLocation()).GetSafeNormal();
        const FVector GuardAxis=GuardDirection.GetSafeNormal();
        FTransform HandCS=CS.GetComponentSpaceTransform(Hand);
        const FQuat Turn=FQuat::Slerp(FQuat::Identity,FQuat::FindBetweenNormals(Axis,GuardAxis),Blend);
        HandCS.SetRotation(Turn*HandCS.GetRotation());
        const FCompactPoseBoneIndex Parent=Out.Pose.GetParentBoneIndex(Hand);
        Out.Pose[Hand]=HandCS.GetRelativeTransform(CS.GetComponentSpaceTransform(Parent));
    }
    // Upper-body overlay: blends OverlayRoot and all its children from a second clip on top of the base pose.
    FAnimNode_SequencePlayer_Standalone Overlay;
    UAnimSequence* OverlayWanted = nullptr;
    FName OverlayRoot = NAME_None;
    float OverlayRate = 1.f, OverlayAlpha = 0.f, OverlayBlendTime = .08f, OverlayOutTime = .18f, OverlayStrength = 1.f;
    bool OverlayActive = false, OverlayPending = false;
    void ApplyOverlay(FPoseContext& Out)
    {
        if (OverlayAlpha <= 0.f || !Overlay.GetSequence() || OverlayRoot.IsNone()) return;
        const FBoneContainer& Bones=Out.Pose.GetBoneContainer();
        const int32 RootRef=Bones.GetReferenceSkeleton().FindBoneIndex(OverlayRoot);
        if (RootRef==INDEX_NONE) return;
        const FCompactPoseBoneIndex Root=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(RootRef));
        if (Root.GetInt()==INDEX_NONE) return;
        FPoseContext Layer(Out);
        Overlay.Evaluate_AnyThread(Layer);
        // Smoothstep: soft start and soft end of the fade instead of a linear ramp.
        const float Eased = OverlayAlpha * OverlayAlpha * (3.f - 2.f * OverlayAlpha) * FMath::Clamp(OverlayStrength, 0.f, 1.f);
        FCompactPoseBoneIndex Keep(INDEX_NONE);
        if (!GCombatOverlayKeepRoot.IsNone())
        {
            const int32 KeepRef=Bones.GetReferenceSkeleton().FindBoneIndex(GCombatOverlayKeepRoot);
            if (KeepRef!=INDEX_NONE) Keep=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(KeepRef));
        }
        // The parry clip leans the torso forward: the spine bones only take part of the clip's rotation (arms keep theirs).
        const bool bParryClip=Overlay.GetSequence()->GetName().Contains(TEXT("Parry"));
        const float SpineAmount=bParryClip ? FMath::Clamp(CVarParrySpineLean.GetValueOnAnyThread(),0.f,1.f) : 1.f;
        static const FName SpineNames[]={TEXT("Spine"),TEXT("Spine1"),TEXT("Spine2"),TEXT("spine_01"),TEXT("spine_02"),TEXT("spine_03"),TEXT("spine_04"),TEXT("spine_05")};
        // The parry clip does not touch the left arm (shoulder, arm, hand, fingers): it keeps the normal idle/run/jump pose.
        FCompactPoseBoneIndex LeftArm(INDEX_NONE);
        if (bParryClip)
            for (const TCHAR* Name : {TEXT("LeftShoulder"), TEXT("clavicle_l")})
            {
                const int32 Ref=Bones.GetReferenceSkeleton().FindBoneIndex(FName(Name));
                if (Ref!=INDEX_NONE) { LeftArm=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Ref)); break; }
            }
        // The overlay sits on the hips of the base pose: running leans the hips (and torso) forward, standing does not, so the
        // hand ends up at a different height. Measure the base torso lean (hips -> neck, front/back only) before the overlay and
        // take it out of the first spine bone again afterwards (Hero.ParryUpright).
        const FReferenceSkeleton& SkelRef=Bones.GetReferenceSkeleton();
        auto FindBone=[&](const TCHAR* A, const TCHAR* B)
        {
            int32 R=SkelRef.FindBoneIndex(FName(A));
            if (R==INDEX_NONE) R=SkelRef.FindBoneIndex(FName(B));
            return R==INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(R));
        };
        const FCompactPoseBoneIndex HipsIdx=Out.Pose.GetParentBoneIndex(Root);
        const FCompactPoseBoneIndex RightUpper=FindBone(TEXT("RightArm"),TEXT("upperarm_r")), LeftUpper=FindBone(TEXT("LeftArm"),TEXT("upperarm_l")), RightHandIdx=FindBone(TEXT("RightHand"),TEXT("hand_r"));
        const float UprightAmount=bParryClip ? FMath::Clamp(CVarParryUpright.GetValueOnAnyThread(),0.f,1.f) : 0.f;
        const bool bProbe=bParryClip && CVarParryProbe.GetValueOnAnyThread()>0;
        FQuat UprightFix=FQuat::Identity;
        float BasePitchDeg=0.f;
        if ((UprightAmount>.001f || bProbe) && HipsIdx.GetInt()!=INDEX_NONE && Keep.GetInt()!=INDEX_NONE && RightUpper.GetInt()!=INDEX_NONE && LeftUpper.GetInt()!=INDEX_NONE)
        {
            FCSPose<FCompactPose> Base;
            Base.InitPose(Out.Pose);
            FVector R=Base.GetComponentSpaceTransform(RightUpper).GetLocation()-Base.GetComponentSpaceTransform(LeftUpper).GetLocation();
            R.Z=0.f;
            if (R.Normalize())
            {
                const FVector Fw=FVector::CrossProduct(R, FVector::UpVector).GetSafeNormal();
                const FVector D0=(Base.GetComponentSpaceTransform(Keep).GetLocation()-Base.GetComponentSpaceTransform(HipsIdx).GetLocation()).GetSafeNormal();
                BasePitchDeg=FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(D0,Fw), FVector::DotProduct(D0,FVector::UpVector)));
                FVector Dt=D0-Fw*FVector::DotProduct(D0,Fw);
                if (Dt.Normalize() && !D0.IsNearlyZero())
                    UprightFix=FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(D0,Dt), UprightAmount*Eased);
            }
        }
        for (FCompactPoseBoneIndex I : Out.Pose.ForEachBoneIndex())
        {
            if (I!=Root && !Bones.BoneIsChildOf(I,Root)) continue;
            if (Keep.GetInt()!=INDEX_NONE && (I==Keep || Bones.BoneIsChildOf(I,Keep))) continue;
            if (LeftArm.GetInt()!=INDEX_NONE && (I==LeftArm || Bones.BoneIsChildOf(I,LeftArm))) continue;
            FTransform T=Out.Pose[I];
            float Weight=Eased;
            if (SpineAmount<1.f)
            {
                const FName BoneName=Bones.GetReferenceSkeleton().GetBoneName(Bones.MakeMeshPoseIndex(I).GetInt());
                for (const FName& S : SpineNames) if (BoneName==S) { Weight*=SpineAmount; break; }
            }
            T.BlendWith(Layer.Pose[I],Weight);
            Out.Pose[I]=T;
        }
        // Take the base torso lean out again: rotate the first spine bone about its own origin, everything above follows.
        if (!UprightFix.IsIdentity(1e-5f) && HipsIdx.GetInt()!=INDEX_NONE)
        {
            FCSPose<FCompactPose> After;
            After.InitPose(Out.Pose);
            FTransform RootCS=After.GetComponentSpaceTransform(Root);
            RootCS.SetRotation((UprightFix*RootCS.GetRotation()).GetNormalized());
            Out.Pose[Root]=RootCS.GetRelativeTransform(After.GetComponentSpaceTransform(HipsIdx));
        }
        if (bParryClip) ShiftParryHand(Out, Eased);
        // Test log: torso lean of the base pose and where the right hand ends up (cm, relative to the hips; up / forward).
        if (bProbe && Eased>.9f && HipsIdx.GetInt()!=INDEX_NONE && RightHandIdx.GetInt()!=INDEX_NONE && RightUpper.GetInt()!=INDEX_NONE && LeftUpper.GetInt()!=INDEX_NONE)
        {
            static double LastLog=0.0;
            const double Now=FPlatformTime::Seconds();
            if (Now-LastLog>.3)
            {
                LastLog=Now;
                FCSPose<FCompactPose> Fin;
                Fin.InitPose(Out.Pose);
                const float Scale=Out.AnimInstanceProxy ? Out.AnimInstanceProxy->GetComponentTransform().GetScale3D().GetAbsMax() : 1.f;
                FVector R=Fin.GetComponentSpaceTransform(RightUpper).GetLocation()-Fin.GetComponentSpaceTransform(LeftUpper).GetLocation();
                R.Z=0.f; R.Normalize();
                const FVector Fw=FVector::CrossProduct(R, FVector::UpVector).GetSafeNormal();
                const FVector HipsPos=Fin.GetComponentSpaceTransform(HipsIdx).GetLocation();
                const FVector Rel=Fin.GetComponentSpaceTransform(RightHandIdx).GetLocation()-HipsPos;
                UE_LOG(LogTemp, Display, TEXT("ParryProbe basePitch=%.1f deg  hipsZ=%.1f cm  hand: up=%.1f cm fwd=%.1f cm right=%.1f cm  (upright=%.2f)"),
                    BasePitchDeg, HipsPos.Z*Scale, Rel.Z*Scale, FVector::DotProduct(Rel,Fw)*Scale, FVector::DotProduct(Rel,R)*Scale, UprightAmount);
            }
        }
    }
    virtual void Initialize_AnyThread(const FAnimationInitializeContext& C) override
    {
        Current.Initialize_AnyThread(C);
        Previous.Initialize_AnyThread(C);
        Overlay.Initialize_AnyThread(C);
    }
    virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& C) override
    {
        Current.CacheBones_AnyThread(C);
        Previous.CacheBones_AnyThread(C);
        Overlay.CacheBones_AnyThread(C);
    }
    virtual void Update_AnyThread(const FAnimationUpdateContext& C) override
    {
        if (Pending)
        {
            HasPrevious = Current.GetSequence() != nullptr;
            Previous = Current;
            Current.SetSequence(Wanted);
            Current.SetLoopAnimation(Loop);
            Current.SetPlayRate(Rate);
            // Negative rate = play backwards, so start at the end of the clip.
            // (also when the clip's own Rate Scale is negative)
            float Start = Wanted && Rate * Wanted->RateScale < 0.f ? Wanted->GetPlayLength() : 0.f;
            // Walk <-> run: carry the step phase over, so the feet do not jump to a different point of the stride.
            if (PendingSync && Wanted && Previous.GetSequence() && Rate * Wanted->RateScale > 0.f)
            {
                const float OldLen = Previous.GetSequence()->GetPlayLength();
                if (OldLen > KINDA_SMALL_NUMBER)
                {
                    const float Phase = FMath::Frac(Previous.GetCurrentAssetTime() / OldLen + PendingSyncShift);
                    Start = Phase * Wanted->GetPlayLength();
                }
            }
            BlendTime = FMath::Max(.01f, PendingBlendTime);
            Current.SetStartPosition(Start);
            Current.Initialize_AnyThread(FAnimationInitializeContext(C.AnimInstanceProxy));
            Current.CacheBones_AnyThread(FAnimationCacheBonesContext(C.AnimInstanceProxy));
            Blend = (HasPrevious && !SnapNext) ? 0.f : 1.f;
            Pending = false;
        }
        Blend = FMath::Min(1.f, Blend + C.GetDeltaTime() / BlendTime);
        // Arm spread fades in/out over ~0.2 s so switching clips does not snap the arms.
        ArmSpreadNow = FMath::FInterpConstantTo(ArmSpreadNow, ArmSpread, C.GetDeltaTime(), 60.f);
        LegStretchNow = FMath::FInterpTo(LegStretchNow, LegStretch, C.GetDeltaTime(), 6.f);
        Current.SetPlayRate(Rate);
        Current.Update_AnyThread(C.FractionalWeight(Blend));
        if (HasPrevious && Blend < 1.f) Previous.Update_AnyThread(C.FractionalWeight(1.f-Blend));
        if (OverlayPending)
        {
            Overlay.SetSequence(OverlayWanted);
            Overlay.SetLoopAnimation(false);
            Overlay.SetStartPosition(0.f);
            Overlay.Initialize_AnyThread(FAnimationInitializeContext(C.AnimInstanceProxy));
            Overlay.CacheBones_AnyThread(FAnimationCacheBonesContext(C.AnimInstanceProxy));
            OverlayPending = false;
        }
        const float Step = C.GetDeltaTime() / FMath::Max(.01f, OverlayActive ? OverlayBlendTime : OverlayOutTime);
        OverlayAlpha = FMath::Clamp(OverlayAlpha + (OverlayActive ? Step : -Step), 0.f, 1.f);
        if (OverlayAlpha > 0.f && Overlay.GetSequence())
        {
            Overlay.SetPlayRate(OverlayRate);
            Overlay.Update_AnyThread(C.FractionalWeight(OverlayAlpha));
        }
    }
    virtual void Evaluate_AnyThread(FPoseContext& Out) override
    {
        if (!Current.GetSequence()) { Out.ResetToRefPose(); return; }
        auto IsAirDash=[](const UAnimSequenceBase* S){ return S && S->GetName().Contains(TEXT("AirDash")); };
        const bool bBlending=HasPrevious && Blend<1.f;
        AirDashWeight=(IsAirDash(Current.GetSequence()) ? (bBlending ? Blend : 1.f) : 0.f) + (bBlending && IsAirDash(Previous.GetSequence()) ? 1.f-Blend : 0.f);
        if (!HasPrevious || Blend >= 1.f) { Current.Evaluate_AnyThread(Out); AimGuard(Out); LowerArms(Out); SpreadArms(Out); StretchLegs(Out); LiftHead(Out); ApplyOverlay(Out); GripRightHand(Out); return; }
        FPoseContext A(Out), B(Out);
        Previous.Evaluate_AnyThread(A);
        Current.Evaluate_AnyThread(B);
        FAnimationPoseData AD(A), BD(B), OD(Out);
        FAnimationRuntime::BlendTwoPosesTogether(AD, BD, 1.f-Blend, OD);
        AimGuard(Out);
        LowerArms(Out);
        SpreadArms(Out);
        StretchLegs(Out);
        LiftHead(Out);
        ApplyOverlay(Out);
        GripRightHand(Out);
    }
};

struct FCombatPreviewProxy : FAnimInstanceProxy
{
    FCombatPreviewNode Node;
    int32 SeenRevision = -1;
    int32 SeenOverlayRevision = -1;
    FCombatPreviewProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}
    virtual FAnimNode_Base* GetCustomRootNode() override { return &Node; }
    virtual void PreUpdate(UAnimInstance* Instance, float Delta) override
    {
        FAnimInstanceProxy::PreUpdate(Instance, Delta);
        auto* Anim = CastChecked<UCombatPreviewAnimInstance>(Instance);
        Node.Rate = Anim->Rate;
        Node.Loop = Anim->bLoop;
        Node.SnapNext = Anim->bSnapNextClip;
        Node.PendingBlendTime = Anim->NextBlendTime;
        Node.PendingSync = Anim->bNextSyncPhase;
        Node.PendingSyncShift = Anim->NextSyncShift;
        Node.ArmSpread = Anim->ArmSpread;
        Node.LegStretch = Anim->LegStretch;
        Node.GripClip = Anim->GripPoseClip;
        Node.GripTime = Anim->GripPoseTime;
        Node.GuardDirection=Anim->GuardDirection;
        Node.LimitArms=Anim->bLimitArms;
        Node.ArmDrop=Anim->ArmDrop;
        Node.OverlayActive=Anim->bOverlayActive;
        Node.OverlayRate=Anim->OverlayRate;
        Node.OverlayRoot=Anim->OverlayRoot;
        Node.OverlayBlendTime=Anim->OverlayBlendTime;
        Node.OverlayOutTime=Anim->OverlayOutTime;
        Node.OverlayStrength=Anim->OverlayStrength;
        if (SeenOverlayRevision != Anim->OverlayRevision)
        {
            Node.OverlayWanted = Anim->OverlayClip;
            Node.OverlayPending = Anim->OverlayClip != nullptr;
            SeenOverlayRevision = Anim->OverlayRevision;
        }
        if (SeenRevision != Anim->Revision)
        {
            Node.Wanted = Anim->Clip;
            Node.Pending = true;
            SeenRevision = Anim->Revision;
        }
    }
};

void UCombatPreviewAnimInstance::PlayClip(UAnimSequence* InClip, bool Loop, float PlayRate, bool Restart)
{
    if (!InClip) return;
    if (Clip != InClip || Restart)
    {
        NextBlendTime = GetBlendTime(Clip, InClip);
        bNextSyncPhase = Clip && Clip != InClip && PlayRate > 0.f && GetSyncPhase(Clip, InClip, NextSyncShift);
        Clip = InClip;
        ++Revision;
    }
    bLoop = Loop;
    Rate = PlayRate;
}
FAnimInstanceProxy* UCombatPreviewAnimInstance::CreateAnimInstanceProxy() { return new FCombatPreviewProxy(this); }
void UCombatPreviewAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) { delete Proxy; }
