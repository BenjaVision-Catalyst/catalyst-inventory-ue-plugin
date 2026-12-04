#include "CGEditorLoadout.h"

#include "Framework/Docking/TabManager.h"
#include "Modules/ModuleManager.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"

#define LOCTEXT_NAMESPACE "CatalystGearEditor"

namespace
{
const FName GearTab(TEXT("CatalystGear"));
}

class FCGEditorModule final : public IModuleInterface
{
public:
    void StartupModule() override
    {
        FGlobalTabmanager::Get()->RegisterNomadTabSpawner(GearTab, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
        {
            return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(SCGEditorLoadout)];
        })).SetDisplayName(LOCTEXT("Title", "Catalyst Gear"));
        UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FCGEditorModule::RegisterMenus));
    }

    void ShutdownModule() override
    {
        UToolMenus::UnRegisterStartupCallback(this);
        UToolMenus::UnregisterOwner(this);
        FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(GearTab);
    }

    bool SupportsDynamicReloading() override { return false; }

private:
    void RegisterMenus()
    {
        FToolMenuOwnerScoped Owner(this);
        UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Window"))->FindOrAddSection(TEXT("Catalyst"))
            .AddMenuEntry(GearTab, LOCTEXT("Title", "Catalyst Gear"), LOCTEXT("OpenGear", "Open the signed-in user's Gear inventory."),
                FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([] { FGlobalTabmanager::Get()->TryInvokeTab(FTabId(GearTab)); })));
    }
};

IMPLEMENT_MODULE(FCGEditorModule, CatalystGearEditor)
#undef LOCTEXT_NAMESPACE
