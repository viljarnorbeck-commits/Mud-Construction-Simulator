#include "MudGameMode.h"
#include "MudTerrain.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

#if !UE_BUILD_SHIPPING
#include "MudMachine.h"
#include "Containers/Ticker.h"
#include "Framework/Application/SlateApplication.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"
#endif

namespace MudJournal
{
constexpr int32 Count = FMudCampaign::Final + 1;
const FLinearColor Ink(.90f,.94f,.91f), Muted(.52f,.64f,.60f), Amber(1.f,.65f,.20f);
const FLinearColor Base(.013f,.024f,.024f), Paper(.024f,.042f,.040f), Rule(.065f,.097f,.086f);
const FLinearColor Selected(.076f,.102f,.081f), Hover(.086f,.132f,.115f);

TSharedRef<STextBlock> Label(const FString& Value,float Size,FLinearColor Color,bool Strong=false,float Wrap=0)
{
    return SNew(STextBlock)
        .Text(FText::FromString(Value))
        .ColorAndOpacity(Color)
        .Font(FCoreStyle::GetDefaultFontStyle(Strong?TEXT("Bold"):TEXT("Regular"),Size))
        .WrapTextAt(Wrap);
}

TSharedRef<SBorder> Panel(FLinearColor Color,FMargin Padding=FMargin(0))
{
    return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")))
        .BorderBackgroundColor(Color).Padding(Padding);
}

FButtonStyle Style(FLinearColor Fill,FLinearColor Over)
{
    return FButtonStyle()
        .SetNormal(FSlateRoundedBoxBrush(Fill,5.f))
        .SetHovered(FSlateRoundedBoxBrush(Over,5.f))
        .SetPressed(FSlateRoundedBoxBrush(Over*.82f,5.f))
        .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
}

// The world is paused, so only a navigation action needs to rebuild the
// presentation. Never run terrain probes from a per-frame Slate attribute.
class SJournal final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SJournal) {}
        SLATE_ARGUMENT(AMudOperator*, Operator)
        SLATE_EVENT(FSimpleDelegate, OnDismiss)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Player=Args._Operator;
        Dismiss=Args._OnDismiss;
        Choice=FMath::Clamp(Player->CampaignTracked(),0,Count-1);
        const auto Shade=Panel(FLinearColor(.002f,.006f,.006f,.73f),FMargin(12));
        Shade->SetContent(
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
            [
                SNew(SBox).WidthOverride(1220).HeightOverride(738)
                [
                    SAssignNew(Frame,SBox)
                ]
            ]);
        ChildSlot[Shade];
        Refresh();
    }

    bool SupportsKeyboardFocus() const override { return true; }
#if !UE_BUILD_SHIPPING
    int32 TestChoice() const { return Choice; }
    bool TestConfirm() const { return Confirm; }
    FVector2D TestClosePoint() const
    {
        return ExitButton.Pin()->GetCachedGeometry().GetAbsolutePositionAtCoordinates(FVector2f(.5f,.5f));
    }
#endif
    FReply OnMouseButtonDown(const FGeometry&,const FPointerEvent&) override
    {
        // Even a click in the dimmed margins stays in the journal.
        return FReply::Handled().SetUserFocus(SharedThis(this),EFocusCause::Mouse);
    }
    FReply OnPreviewKeyDown(const FGeometry&,const FKeyEvent& Event) override
    {
        const FKey K=Event.GetKey();
        if(K==EKeys::Down||K==EKeys::Gamepad_DPad_Down)return Move(1);
        if(K==EKeys::Up||K==EKeys::Gamepad_DPad_Up)return Move(-1);
        if(K==EKeys::PageDown||K==EKeys::Gamepad_RightShoulder)return Scroll(195);
        if(K==EKeys::PageUp||K==EKeys::Gamepad_LeftShoulder)return Scroll(-195);
        if(Event.IsRepeat())return FReply::Handled();
        if(K==EKeys::Escape||K==EKeys::Gamepad_FaceButton_Right||K==EKeys::O||K==EKeys::Gamepad_DPad_Left)
            return Act(Confirm?EAction::Cancel:EAction::Close);
        if(K==EKeys::Enter||K==EKeys::Gamepad_FaceButton_Bottom)
            return Act(Confirm?(ConfirmStart?EAction::Start:EAction::Cancel):EAction::Follow);
        if(!Confirm)
        {
            if(K==EKeys::N||K==EKeys::Gamepad_FaceButton_Top)return Act(EAction::Ask);
            if(K==EKeys::H||K==EKeys::Gamepad_Special_Right)return Act(EAction::Markers);
            if(K==EKeys::Nine||K==EKeys::Gamepad_Special_Left)return Act(EAction::Map);
        }
        return FReply::Handled();
    }
    FReply OnAnalogValueChanged(const FGeometry&,const FAnalogInputEvent& Event) override
    {
        if(Event.GetKey()==EKeys::Gamepad_LeftY)
        {
            const float Y=Event.GetAnalogValue();
            if(FMath::Abs(Y)<.32f)StickHeld=false;
            if(!StickHeld&&FMath::Abs(Y)>.68f)
            {
                StickHeld=true;
                return Move(Y>0?-1:1);
            }
        }
        return FReply::Handled();
    }

private:
    enum class EAction { Close,Follow,Map,Markers,Ask,Cancel,Start };
    TWeakObjectPtr<AMudOperator> Player;
    FSimpleDelegate Dismiss;
    TSharedPtr<SBox> Frame;
    TSharedPtr<SScrollBox> Details;
#if !UE_BUILD_SHIPPING
    TWeakPtr<SButton> ExitButton;
#endif
    int32 Choice=0;
    bool Confirm=false,ConfirmStart=false,StickHeld=false;
    const FButtonStyle Plain=Style(Paper,Hover), Focus=Style(Selected,Hover), Secondary=Style(Rule,Hover);
    const FButtonStyle Primary=Style(Amber,FLinearColor(1.f,.78f,.37f));

    FReply Scroll(float Delta)
    {
        if(!Confirm&&Details)
            Details->SetScrollOffset(FMath::Clamp(Details->GetScrollOffset()+Delta,0.f,Details->GetScrollOffsetOfEnd()));
        return FReply::Handled();
    }

    FReply Choose(int32 Index)
    {
        Choice=FMath::Clamp(Index,0,Count-1);
        Refresh();
        return FReply::Handled();
    }

    FReply Move(int32 Direction)
    {
        if(!Confirm)return Choose(Choice+Direction);
        ConfirmStart=Direction>0;
        Refresh();
        return FReply::Handled();
    }

    FReply Act(EAction Action)
    {
        auto* P=Player.Get();
        if(!P)return FReply::Handled();
        switch(Action)
        {
        case EAction::Close:
            Dismiss.ExecuteIfBound();
            break;
        case EAction::Follow:
        case EAction::Map:
            if(Choice>P->CampaignChapter())break;
            if(Choice!=P->CampaignTracked())P->TrackMission(Choice);
            P->bShowMap=Action==EAction::Map;
            Dismiss.ExecuteIfBound();
            break;
        case EAction::Markers:
            P->ToggleCampaignMarkers();
            Refresh();
            break;
        case EAction::Cancel:
        case EAction::Ask:
            Confirm=Action==EAction::Ask;
            ConfirmStart=false;
            Refresh();
            break;
        case EAction::Start:
            if(Confirm)
            {
                Dismiss.ExecuteIfBound();
                P->NewCampaign();
            }
            break;
        }
        return FReply::Handled();
    }

    TSharedRef<SWidget> Button(const FString& Text,EAction Action,bool Main=false)
    {
        const bool OnSheet=Action==EAction::Map||Action==EAction::Start||Action==EAction::Cancel;
        const auto Control=SNew(SButton).ButtonStyle(Main?&Primary:(OnSheet?&Secondary:&Plain))
            .ContentPadding(FMargin(18,10)).HAlign(HAlign_Center).IsFocusable(false)
            .OnClicked(this,&SJournal::Act,Action)
            [Label(Text,13,Main?Base:Ink,true)];
#if !UE_BUILD_SHIPPING
        if(Action==EAction::Close)ExitButton=Control;
#endif
        return Control;
    }

    FString Status(int32 I) const
    {
        const int32 Chapter=Player->CampaignChapter();
        if(I>Chapter)return FString::Printf(TEXT("Låst   /   Kräver uppdrag %02d"),I);
        if(Player->CampaignNeedsRepair(I))return TEXT("Slutfört   /   Behöver åtgärdas");
        if(I<Chapter)return I==Player->CampaignTracked()?TEXT("Slutfört   /   Följs på kartan"):TEXT("Slutfört");
        return I==Player->CampaignTracked()?TEXT("Aktivt   /   Följs på kartan"):TEXT("Tillgängligt");
    }

    TSharedRef<SWidget> List()
    {
        const auto Rows=SNew(SVerticalBox);
        for(int32 I=0;I<Count;++I)
        {
            const bool Current=I==Choice;
            const auto Bar=Panel(Current?Amber:FLinearColor::Transparent);
            Rows->AddSlot().FillHeight(1).Padding(0,2)
            [
                SNew(SButton).IsFocusable(false).ButtonStyle(Current?&Focus:&Plain)
                .HAlign(HAlign_Fill).VAlign(VAlign_Fill).ContentPadding(0)
                .OnClicked(this,&SJournal::Choose,I)
                [
                    SNew(SHorizontalBox)
                    +SHorizontalBox::Slot().AutoWidth().Padding(0,8,16,8)
                    [SNew(SBox).WidthOverride(4)[Bar]]
                    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                    [Label(FString::Printf(TEXT("%02d"),I+1),18,Current?Amber:Muted,true)]
                    +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(16,0,6,0)
                    [
                        SNew(SVerticalBox)
                        +SVerticalBox::Slot().AutoHeight()
                        [Label(MudBrief(I).Title,14,I<=Player->CampaignChapter()||Current?Ink:Muted,true)]
                        +SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)
                        [Label(Status(I),12,Current?Amber:Muted)]
                    ]
                ]
            ];
        }
        return Rows;
    }

    TSharedRef<SWidget> Progress()
    {
        const auto Segments=SNew(SHorizontalBox);
        for(int32 I=0;I<Count;++I)
            Segments->AddSlot().Padding(0,0,4,0)[Panel(I<Player->CampaignChapter()?Amber:Rule)];
        return SNew(SBox).WidthOverride(206)
        [
            SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()
            [Label(FString::Printf(TEXT("%d av %d slutförda"),Player->CampaignChapter(),Count),13,Ink,true)]
            +SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)
            [SNew(SBox).HeightOverride(5)[Segments]]
        ];
    }

    TSharedRef<SWidget> Report()
    {
        const auto& Brief=MudBrief(Choice);
        const int32 Chapter=Player->CampaignChapter();
        const bool Locked=Choice>Chapter, Done=Choice<Chapter;
        const auto Sheet=Panel(Paper,FMargin(28,22));
        const auto Rows=SNew(SVerticalBox);
        const auto Section=[&](const FString& Heading,const FString& Body,FLinearColor Color,bool Strong=false)
        {
            if(Body.IsEmpty())return;
            Rows->AddSlot().AutoHeight().Padding(0,17,0,5)[Label(Heading,11,Muted,true)];
            Rows->AddSlot().AutoHeight()[Label(Body,15,Color,Strong,658)];
        };
        const FString Author=Brief.Speaker==TEXT("Maja")?TEXT("MAJA   /   ARBETSLEDARE"):TEXT("ERIK   /   TRANSPORTANSVARIG");
        Rows->AddSlot().AutoHeight()[Label(Author,11,Amber,true)];
        Rows->AddSlot().AutoHeight().Padding(0,6,0,0)[Label(Brief.Intro,15,Ink,false,658)];
        if(Locked)
            Section(TEXT("LÅSES UPP EFTER"),MudBrief(Choice-1).Title,Amber,true);
        else if(Player->CampaignNeedsRepair(Choice))
            Section(TEXT("REPARATION BEHÖVS"),Player->CampaignHint(Choice),Amber,true);
        else if(Done)Section(TEXT("SLUTFÖRT"),Brief.Closing,Amber,true);
        else
            Section(TEXT("NÄSTA STEG"),Player->CampaignHint(Choice),Amber,true);
        Section(TEXT("ARBETSMOMENT"),Brief.Task,Ink);
        Section(TEXT("KRAV FÖR GODKÄNNANDE"),Player->CampaignRequirements(Choice),Ink);
        if(!Locked)
        {
            Section(TEXT("AKTUELLT SKICK"),Player->CampaignReading(Choice),Ink,true);
            if(Player->CampaignNeedsRepair(Choice))Section(TEXT("TIDIGARE SLUTFÖRT"),Brief.Closing,Muted);
            if(Done&&Chapter<Count)Section(TEXT("NÄSTA UPPDRAG"),MudBrief(Chapter).Title,Muted);
        }
        const auto Actions=SNew(SHorizontalBox);
        if(Locked)
            Actions->AddSlot().VAlign(VAlign_Center)[Label(Status(Choice),14,Muted,true)];
        else
        {
            const double Meters=FVector2D::Distance(Player->GetPosition(),Player->CampaignTarget(Choice));
            Actions->AddSlot().FillWidth(1).VAlign(VAlign_Center)
                [Label(FString::Printf(TEXT("%.0f m till markören"),Meters),13,Muted)];
            Actions->AddSlot().AutoWidth().Padding(0,0,8,0)
                [Button(TEXT("Visa på karta   9 / View"),EAction::Map)];
            Actions->AddSlot().AutoWidth()
                [Button(Choice==Player->CampaignTracked()?TEXT("Fortsätt   Enter / A"):TEXT("Följ uppdrag   Enter / A"),EAction::Follow,true)];
        }
        Sheet->SetContent(
            SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[Label(Brief.Title,24,Ink,true)]
            +SVerticalBox::Slot().FillHeight(1).Padding(0,16)
            [
                SAssignNew(Details,SScrollBox)
                .AllowOverscroll(EAllowOverscroll::No)
                +SScrollBox::Slot()[Rows]
            ]
            +SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1)[Panel(Rule)]]
            +SVerticalBox::Slot().AutoHeight().Padding(0,12,0,0)
            [SNew(SBox).HeightOverride(43)[Actions]]);
        Details->SetIsFocusable(false);
        return Sheet;
    }

    TSharedRef<SWidget> Confirmation()
    {
        const auto Card=Panel(Paper,FMargin(38));
        Card->SetContent(
            SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[Label(TEXT("Starta en ny kampanj?"),23,Ink,true)]
            +SVerticalBox::Slot().AutoHeight().Padding(0,14,0,22)
            [Label(TEXT("Dalen återställs och du börjar om vid startdepån. Din nuvarande sparfil arkiveras."),15,Ink,false,540)]
            +SVerticalBox::Slot().AutoHeight()[Button(ConfirmStart?TEXT("Avbryt"):TEXT(">   Avbryt"),EAction::Cancel,!ConfirmStart)]
            +SVerticalBox::Slot().AutoHeight().Padding(0,8)[Button(ConfirmStart?TEXT(">   Starta ny kampanj"):TEXT("Starta ny kampanj"),EAction::Start,ConfirmStart)]
            +SVerticalBox::Slot().AutoHeight().Padding(0,10,0,0)
            [Label(TEXT("Upp / ned   Välj       Enter / A   Bekräfta       Esc / B   Avbryt"),12,Muted)]);
        return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[Card];
    }

    void Refresh()
    {
        if(!Player.IsValid())return;
        if(Confirm)
        {
            Frame->SetContent(Confirmation());
            return;
        }
        const auto Page=Panel(Base,FMargin(28,22));
        Page->SetContent(
            SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()
            [
                SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1)
                [
                    SNew(SVerticalBox)
                    +SVerticalBox::Slot().AutoHeight()[Label(TEXT("KAMPANJ    /    UPPDRAG"),11,Amber,true)]
                    +SVerticalBox::Slot().AutoHeight().Padding(0,3,0,0)[Label(TEXT("Vägen genom dalen"),23,Ink,true)]
                ]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,24,0)[Progress()]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(TEXT("Stäng   Esc / B"),EAction::Close)]
            ]
            +SVerticalBox::Slot().FillHeight(1).Padding(0,18)
            [
                SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().Padding(0,0,18,0)[SNew(SBox).WidthOverride(406)[List()]]
                +SHorizontalBox::Slot().FillWidth(1)[Report()]
            ]
            +SVerticalBox::Slot().AutoHeight()
            [
                SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
                [Label(TEXT("Upp / ned   Välj uppdrag       PgUp / PgDn eller LB / RB   Bläddra"),12,Muted)]
                +SHorizontalBox::Slot().AutoWidth().Padding(0,0,10,0)
                [Button(Player->CampaignMarkers()?TEXT("Dölj markeringar   H / Meny"):TEXT("Visa markeringar   H / Meny"),EAction::Markers)]
                +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Ny kampanj   N / Y"),EAction::Ask)]
            ]);
        Frame->SetContent(Page);
    }
};
}

void AMudOperator::ToggleCampaignMenu()
{
    if(CampaignMenu){CloseCampaignMenu();return;}
    auto* PC=Cast<APlayerController>(GetController());
    auto* Viewport=GetWorld()->GetGameViewport();
    if(!PC||!Viewport||!Terrain||!HasCampaign()||bPauseMenuOpen||bInitializeFailed||!PC->SetPause(true))return;

    Throttle=Steering=HydraulicA=HydraulicB=HydraulicKeyA=HydraulicKeyB=0;
    PadHydraulicA=PadHydraulicB=FootPadForward=FootJumpBuffer=0;
    VerticalTap=HorizontalTap={};
    MouseHydraulics={};
    Clock={};
    bBrake=bCruise=bSprint=bPadHydraulics=bPadSecondHydraulics=bDepotLoad=false;
    if(PC->PlayerInput)PC->PlayerInput->FlushPressedKeys();

    Campaign.Inspect(*Terrain,true);
    CampaignMenu=SNew(MudJournal::SJournal).Operator(this)
        .OnDismiss(FSimpleDelegate::CreateUObject(this,&AMudOperator::CloseCampaignMenu));
    Viewport->AddViewportWidgetContent(CampaignMenu.ToSharedRef(),100);
    PC->bShowMouseCursor=true;
    PC->SetInputMode(FInputModeUIOnly().SetWidgetToFocus(CampaignMenu)
        .SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
}

void AMudOperator::CloseCampaignMenu()
{
    if(!CampaignMenu)return;
    if(auto* Viewport=GetWorld()->GetGameViewport())
        Viewport->RemoveViewportWidgetContent(CampaignMenu.ToSharedRef());
    CampaignMenu.Reset();
    if(auto* PC=Cast<APlayerController>(GetController()))
    {
        if(PC->PlayerInput)PC->PlayerInput->FlushPressedKeys();
        PC->bShowMouseCursor=false;
        PC->SetInputMode(FInputModeGameOnly().SetConsumeCaptureMouseDown(false));
        PC->SetPause(false);
    }
}

void AMudOperator::BeginJournalValidation()
{
#if !UE_BUILD_SHIPPING
    // A real viewport and Slate focus path are required. The core ticker
    // continues while the pawn and physics are paused by the journal.
    struct FCheck
    {
        int32 Stage=0, Ticks=0;
        bool Markers=false;
        FTransform Pose;
        FVector Tool;
        TWeakObjectPtr<AMudMachine> Machine;
    };
    FTSTicker::GetCoreTicker().AddTicker(TEXT("MudJournalValidation"),.3f,
        [Weak=TWeakObjectPtr<AMudOperator>(this),Check=FCheck{}](float) mutable
    {
        const auto Finish=[&](bool Passed)
        {
            UE_LOG(LogTemp,Display,TEXT("Journal Slate validation: %s, stage %d"),Passed?TEXT("passed"):TEXT("failed"),Check.Stage);
            FPlatformMisc::RequestExitWithStatus(false,Passed?0:1);
            return false;
        };
        auto* P=Weak.Get();
        if(!P||!P->HasCampaign()||!FSlateApplication::IsInitialized()||++Check.Ticks>60)return Finish(false);
        auto& App=FSlateApplication::Get();
        auto* PC=Cast<APlayerController>(P->GetController());
        if(!PC)return Finish(false);
        const auto Key=[&](FKey K)
        {
            const FKeyEvent Event(K,FModifierKeysState(),0u,false,0,0);
            App.ProcessKeyDownEvent(Event);
            App.ProcessKeyUpEvent(Event);
        };
        const auto Axis=[&](FKey K,float V)
        {
            App.ProcessAnalogInputEvent(FAnalogInputEvent(K,FModifierKeysState(),0u,false,0,0,V));
        };
        const auto Menu=StaticCastSharedPtr<MudJournal::SJournal>(P->CampaignMenu);
        const bool Focused=Menu&&Menu->HasKeyboardFocus()&&PC->IsPaused()&&PC->bShowMouseCursor;
        switch(Check.Stage)
        {
        case 0:
            App.SetAllUserFocusToGameViewport();
            Key(EKeys::Gamepad_DPad_Left);
            break;
        case 1:
            if(!Focused)return true;
            Check.Machine=P->GetMachine();
            if(!Check.Machine.IsValid())return Finish(false);
            Check.Pose=Check.Machine->GetActorTransform();
            Check.Tool=Check.Machine->ToolPoint();
            Check.Markers=P->CampaignMarkers();
            FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("JournalValidation.png")),true,false);
            UE_LOG(LogTemp,Display,TEXT("Journal opened via synthetic gamepad; keyboard focus and pause confirmed."));
            break;
        case 2:
            if(!Focused)return Finish(false);
            Key(EKeys::Gamepad_Special_Right);
            if(Check.Markers==P->CampaignMarkers())return Finish(false);
            Key(EKeys::Gamepad_FaceButton_Top);
            if(!Menu->TestConfirm())return Finish(false);
            Key(EKeys::Gamepad_FaceButton_Right);
            if(Menu->TestConfirm()||!P->CampaignMenu)return Finish(false);
            App.ProcessKeyDownEvent(FKeyEvent(EKeys::Up,FModifierKeysState(),0u,false,0,0));
            App.ProcessKeyDownEvent(FKeyEvent(EKeys::Gamepad_LeftShoulder,FModifierKeysState(),0u,false,0,0));
            Axis(EKeys::Gamepad_RightTriggerAxis,1.f);
            Axis(EKeys::Gamepad_RightY,1.f);
            break;
        case 3:
        {
            if(!Focused||!Check.Machine.IsValid()||P->GetMachine()!=Check.Machine.Get())return Finish(false);
            const bool Still=Check.Machine->GetActorTransform().Equals(Check.Pose,.001)&&
                Check.Machine->ToolPoint().Equals(Check.Tool,1.e-6)&&P->Throttle==0&&P->HydraulicKeyA==0&&
                P->HydraulicA==0&&P->PadHydraulicA==0&&!P->bPadHydraulics;
            App.ProcessKeyUpEvent(FKeyEvent(EKeys::Up,FModifierKeysState(),0u,false,0,0));
            App.ProcessKeyUpEvent(FKeyEvent(EKeys::Gamepad_LeftShoulder,FModifierKeysState(),0u,false,0,0));
            Axis(EKeys::Gamepad_RightTriggerAxis,0.f);
            Axis(EKeys::Gamepad_RightY,0.f);
            if(!Still)return Finish(false);
            // Fixture only for the selection test. Restore it in this same
            // ticker callback, before the next simulation or save can run.
            const FMudCampaign Before=P->Campaign;
            P->Campaign.Chapter=1;
            P->Campaign.Tracked=0;
            for(int32 I=0;I<MudJournal::Count;++I)Key(EKeys::Gamepad_DPad_Up);
            Axis(EKeys::Gamepad_LeftY,-1.f);
            Axis(EKeys::Gamepad_LeftY,0.f);
            const bool Stick=Menu->TestChoice()==1;
            Key(EKeys::Gamepad_DPad_Down);
            Key(EKeys::Gamepad_FaceButton_Bottom);
            const bool Locked=P->IsCampaignMenuOpen()&&Menu->TestChoice()==2&&P->CampaignTracked()==0;
            if(Locked)
            {
                Key(EKeys::Gamepad_DPad_Up);
                Key(EKeys::Gamepad_FaceButton_Bottom);
            }
            const bool Tracked=P->CampaignTracked()==1&&!P->IsCampaignMenuOpen()&&!PC->IsPaused()&&!PC->bShowMouseCursor;
            P->Campaign=Before;
            P->Campaign.Markers=Check.Markers;
            UE_LOG(LogTemp,Display,TEXT("Journal input isolation %d stick %d locked %d tracking fixture %d"),Still,Stick,Locked,Tracked);
            if(!Stick||!Locked||!Tracked)return Finish(false);
            break;
        }
        case 4:
            Key(EKeys::O);
            break;
        case 5:
        {
            if(!Focused)return true;
            const auto Window=App.FindWidgetWindow(Menu.ToSharedRef());
            if(!Window)return Finish(false);
            const auto Point=Menu->TestClosePoint();
            const TSet<FKey> Held{EKeys::LeftMouseButton},Empty;
            const uint32 Pointer=FSlateApplication::CursorPointerIndex;
            App.ProcessMouseMoveEvent(FPointerEvent(Pointer,Point,Point,Empty,EKeys::Invalid,0,FModifierKeysState()),true);
            App.ProcessMouseButtonDownEvent(Window->GetNativeWindow(),FPointerEvent(Pointer,Point,Point,Held,EKeys::LeftMouseButton,0,FModifierKeysState()));
            App.ProcessMouseButtonUpEvent(FPointerEvent(Pointer,Point,Point,Empty,EKeys::LeftMouseButton,0,FModifierKeysState()));
            return Finish(!P->IsCampaignMenuOpen()&&!PC->IsPaused()&&!PC->bShowMouseCursor);
        }
        }
        ++Check.Stage;
        return true;
    });
#endif
}
