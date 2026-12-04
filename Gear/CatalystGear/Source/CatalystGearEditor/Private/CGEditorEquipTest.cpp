#if WITH_DEV_AUTOMATION_TESTS

#include "CGEditorLoadout.h"
#include "CCEditorGateways.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Framework/Docking/TabManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Serialization/JsonSerializer.h"
#include "Widgets/Docking/SDockTab.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCGEditorEquipTest, "Catalyst.Gear.Editor.Equip",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
const FName GatewayName(TEXT("Gear Equip Test"));
const FString Pointman(TEXT("pointman-owned-1"));
const FString EmptyLoadout(TEXT("No gear equipped"));
const FString EquippedLoadout(TEXT("Chest: Pointman"));

enum class EPhase : uint8 { Connect, SignIn, Open, Equip, SignOut, SignInAgain, Reopen, SwitchUser, OtherInventory, StaleIntent };

class FVerifyGearEquip final : public IAutomationLatentCommand
{
public:
    FVerifyGearEquip(FAutomationTestBase& InTest, UCCEditorGateways& InGateways, UCUEditorSession& InUsers,
        TSharedRef<TOptional<FText>> InGatewayResult)
        : Test(InTest), Gateways(InGateways), Users(InUsers), GatewayResult(MoveTemp(InGatewayResult)) {}

    bool Update() override
    {
        if (FPlatformTime::Seconds() >= Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Equip verification timed out at phase %d: %s"),
                static_cast<int32>(Phase), *Users.GetLastError().ToString()));
            return true;
        }
        if (Generation && !Test.TestEqual(TEXT("Same gateway connection"), Gateways.GetGatewayGeneration(GatewayName), Generation))
        {
            return true;
        }

        switch (Phase)
        {
        case EPhase::Connect:
            if (!GatewayResult->IsSet()) { return false; }
            Generation = Gateways.GetGatewayGeneration(GatewayName);
            if (!Test.TestTrue(TEXT("Gateway ready"), GatewayResult->GetValue().IsEmpty() && Generation)
                || !Test.TestTrue(TEXT("Select gear gateway"), Gateways.SetActiveGateway(GatewayName).IsEmpty()))
            {
                return true;
            }
            Tab = FGlobalTabmanager::Get()->TryInvokeTab(FTabId(FName(TEXT("CatalystGear"))));
            if (!Test.TestTrue(TEXT("Open the Catalyst Gear editor tab"), Tab.IsValid()))
            {
                return true;
            }
            Panel = StaticCastSharedRef<SCGEditorLoadout>(Tab->GetContent());
            return !Test.TestFalse(TEXT("Gear refuses to open before Users sign-in"), Panel->Open())
                || !SignIn("fixture-ada", EPhase::SignIn);
        case EPhase::SignIn:
            if (!Users.GetAuthenticatedContext()) { return false; }
            return !Open(EPhase::Open);
        case EPhase::Open:
            if (!Panel->HasLoadout()) { return false; }
            Phase = EPhase::Equip;
            return !Test.TestEqual(TEXT("The initial committed loadout is empty"), Panel->GetDisplayedLoadout().ToString(), EmptyLoadout)
                || !Test.TestTrue(TEXT("Equip the owned Pointman"), Panel->Equip(Pointman))
                || !Test.TestEqual(TEXT("Submitting equip leaves the displayed loadout at the last confirmed state"),
                    Panel->GetDisplayedLoadout().ToString(), EmptyLoadout);
        case EPhase::Equip:
            if (Panel->GetDisplayedLoadout().ToString() != EquippedLoadout) { return false; }
            Phase = EPhase::SignOut;
            return !Test.TestTrue(TEXT("Sign out through Users"), Users.SignOut())
                || !Test.TestTrue(TEXT("Sign-out hides the authenticated loadout"), Panel->GetDisplayedLoadout().IsEmpty());
        case EPhase::SignOut:
            if (Users.GetState() != ECUEditorSessionState::SignedOut) { return false; }
            return !SignIn("fixture-ada", EPhase::SignInAgain);
        case EPhase::SignInAgain:
            if (!Users.GetAuthenticatedContext()) { return false; }
            return !Test.TestTrue(TEXT("Re-authentication does not reveal the previous session's loadout"),
                Panel->GetDisplayedLoadout().IsEmpty()) || !Open(EPhase::Reopen);
        case EPhase::Reopen:
            if (!Panel->HasLoadout()) { return false; }
            Phase = EPhase::SwitchUser;
            return !Test.TestEqual(TEXT("Reopening reads the committed Pointman from Inventory"),
                Panel->GetDisplayedLoadout().ToString(), EquippedLoadout)
                || !Test.TestTrue(TEXT("Sign out before switching user"), Users.SignOut());
        case EPhase::SwitchUser:
            if (Users.GetState() == ECUEditorSessionState::SignedOut)
            {
                return !SignIn("fixture-grace", EPhase::OtherInventory);
            }
            return false;
        case EPhase::OtherInventory:
            if (!Users.GetAuthenticatedContext()) { return false; }
            if (!bOtherOpened)
            {
                bOtherOpened = true;
                return !Open(EPhase::OtherInventory);
            }
            if (!Panel->HasLoadout()) { return false; }
            Test.TestEqual(TEXT("Second user cannot see the first user's equipped item"),
                Panel->GetDisplayedLoadout().ToString(), EmptyLoadout);
            Test.TestFalse(TEXT("Second user cannot equip the first user's item through the editor"), Panel->Equip(Pointman));
            return !ProbeStaleIntent();
        case EPhase::StaleIntent:
            if (!StaleStatus->IsSet()) { return false; }
            Test.TestEqual(TEXT("Gear refuses an equip from the previous Users subject"),
                StaleStatus->GetValue(), uint16(403));
            Tab->RequestCloseTab();
            Gateways.StopGateway(GatewayName);
            return true;
        }
        return true;
    }

private:
    bool SignIn(const ANSICHAR* Proof, EPhase Next)
    {
        Phase = Next;
        return Test.TestTrue(TEXT("Submit editor Users sign-in"),
            Users.SignIn(MakeArrayView(reinterpret_cast<const uint8*>(Proof), FCStringAnsi::Strlen(Proof))));
    }

    bool Open(EPhase Next)
    {
        Phase = Next;
        return Test.TestTrue(TEXT("Open Gear Inventory using the current Users session"), Panel->Open());
    }

    bool ProbeStaleIntent()
    {
        Phase = EPhase::StaleIntent;
        constexpr ANSICHAR Body[] = R"(["editor-ada","pointman-owned-1"])";
        const auto Request = Gateways.TryRequestOnGateway(GatewayName, Generation, &Users, 110,
            MakeArrayView(reinterpret_cast<const uint8*>(Body), sizeof(Body) - 1),
            FCCConnectReplyCallback::CreateLambda([Status = StaleStatus](const FCCConnectReply& Reply)
            {
                *Status = Reply.Status;
            }));
        return Test.TestTrue(TEXT("Send the former subject's equip intent over the shared gateway"),
            Request.Result == ECCConnectResult::Queued);
    }

    FAutomationTestBase& Test;
    UCCEditorGateways& Gateways;
    UCUEditorSession& Users;
    TSharedRef<TOptional<FText>> GatewayResult;
    TSharedRef<TOptional<uint16>> StaleStatus = MakeShared<TOptional<uint16>>();
    TSharedPtr<SDockTab> Tab;
    TSharedPtr<SCGEditorLoadout> Panel;
    const double Deadline = FPlatformTime::Seconds() + 30.0;
    uint64 Generation = 0;
    EPhase Phase = EPhase::Connect;
    bool bOtherOpened = false;
};
}

bool FCGEditorEquipTest::RunTest(const FString&)
{
    FString FixturePath;
    FString SettingsPath;
    if (!FParse::Value(FCommandLine::Get(), TEXT("CGEquipFixture="), FixturePath)
        || !FParse::Value(FCommandLine::Get(), TEXT("CCGatewaySettings="), SettingsPath))
    {
        AddInfo(TEXT("Use qualify-editor-equip.py to start a real Gear Runtime with isolated settings."));
        return true;
    }

    auto* Gateways = GEditor ? GEditor->GetEditorSubsystem<UCCEditorGateways>() : nullptr;
    auto* Users = GEditor ? GEditor->GetEditorSubsystem<UCUEditorSession>() : nullptr;
    if (!TestNotNull(TEXT("Gateway subsystem"), Gateways) || !TestNotNull(TEXT("Users subsystem"), Users))
    {
        return false;
    }

    FString Text;
    TSharedPtr<FJsonObject> Fixture;
    if (!TestTrue(TEXT("Read the test fixture"), FFileHelper::LoadFileToString(Text, *FixturePath)
        && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Fixture) && Fixture.IsValid()))
    {
        return false;
    }

    FCCConnectProfile Profile;
    Profile.BindAddress = TEXT("127.0.0.1:0");
    Profile.PeerAddress = Fixture->GetStringField(TEXT("address"));
    Profile.ServerName = TEXT("localhost");
    Profile.CertificatePath = Fixture->GetStringField(TEXT("certificate"));
    Profile.PrivateKeyPath = Fixture->GetStringField(TEXT("key"));
    Profile.TrustedCertificatePath = Fixture->GetStringField(TEXT("trust"));
    const auto Result = MakeShared<TOptional<FText>>();
    if (!TestTrue(TEXT("Start the gear gateway"), Gateways->AddGateway(GatewayName, Profile,
        FCCGatewayOpenCompletion::CreateLambda([Result](const FText& Error) { *Result = Error; })).IsEmpty()))
    {
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FVerifyGearEquip(*this, *Gateways, *Users, Result));
    return true;
}

#endif
