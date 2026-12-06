#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/WidgetTree.h"
#include "CIEquipmentTile.h"
#include "CIGearRow.h"
#include "CIInspectorIdentityTile.h"
#include "CIInventoryModel.h"
#include "../CIInventorySavedSetRows.h"
#include "CIInventoryShell.h"
#include "CIInventoryRowData.h"
#include "CIInventoryProfile.h"
#include "CIInventoryTile.h"
#include "CIInventoryView.h"
#include "CIWeaponToolRow.h"
#include "Components/NamedSlot.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Input/Events.h"
#include "Misc/FileHelper.h"
#include "Presentation/CFMenu.h"
#include "Rendering/SlateRenderer.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Text/STextBlock.h"

#include <algorithm>

namespace
{
TSharedPtr<SWidget> FindTag(const TSharedRef<SWidget>& Widget, FName Tag)
{
    if (Widget->GetTag() == Tag)
    {
        return Widget;
    }
    auto* Children = Widget->GetChildren();
    for (int32 Index = 0; Index < Children->Num(); ++Index)
    {
        if (auto Match = FindTag(Children->GetChildAt(Index), Tag))
        {
            return Match;
        }
    }
    return nullptr;
}

bool ContainsText(const TSharedRef<SWidget>& Widget, const FString& Text)
{
    if (Widget->GetType() == TEXT("STextBlock")
        && StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString() == Text)
    {
        return true;
    }
    auto* Children = Widget->GetChildren();
    for (int32 Index = 0; Index < Children->Num(); ++Index)
    {
        if (ContainsText(Children->GetChildAt(Index), Text))
        {
            return true;
        }
    }
    return false;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCIInventoryPresentationTest,
    "Catalyst.Inventory.MagrittePresentation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCIInventorySidebarRevealTest,
    "Catalyst.Inventory.SavedSetSidebarReveal",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCIInventorySidebarRevealTest::RunTest(const FString&)
{
    FCIInventorySidebarReveal Reveal;
    Reveal.Update(true, 0.0);
    TestEqual(TEXT("Opening starts at the grid edge"), Reveal.GetProgress(), 0.0);
    Reveal.Update(true, .05);
    TestTrue(TEXT("The first quarter uses the original quartic easing"),
        FMath::IsNearlyEqual(Reveal.GetProgress(), .03125));
    Reveal.Update(true, .10);
    TestEqual(TEXT("The slide is halfway at 100 ms"), Reveal.GetProgress(), .5);

    auto Refreshed = Reveal;
    Refreshed.Update(true, .15);
    TestTrue(TEXT("A replacement view continues the same opening"), FMath::IsNearlyEqual(Refreshed.GetProgress(), .96875));
    Refreshed.Update(true, .20);
    TestEqual(TEXT("Opening is complete at 200 ms"), Refreshed.GetProgress(), 1.0);
    Reveal.Update(false, .10);
    TestEqual(TEXT("Reversing starts at the current position"), Reveal.GetProgress(), .5);
    Reveal.Update(false, .20);
    TestEqual(TEXT("Closing uses the same curve from the current position"), Reveal.GetProgress(), .25);
    Reveal.Update(false, .31);
    TestEqual(TEXT("Closing finishes without a snap"), Reveal.GetProgress(), 0.0);

    const FCIInventorySidebarGeometry Midpoint(600.0, 1000.0, 8.0, .5);
    TestTrue(TEXT("Sidebar width follows the original viewport cap"), FMath::IsNearlyEqual(Midpoint.Width, 200.0 * 2.0 / 3.0));
    TArray<FVector> Strips;
    Midpoint.PaintVisibleStrips(Midpoint.Width, [&](double Start, double End, double Alpha) {
        Strips.Emplace(Start * Midpoint.Width, End * Midpoint.Width, Alpha);
    });
    if (TestEqual(TEXT("One solid region and four feather strips"), Strips.Num(), 5))
    {
        TestTrue(TEXT("The painted edge stays at the grid boundary"),
            FMath::IsNearlyEqual(Strips.Last().Y, Midpoint.GetTravel()));
        TestTrue(TEXT("Feather spans half a grid gap at midpoint"),
            FMath::IsNearlyEqual(Strips.Last().Y - Strips[0].Y, 4.0));
        TestEqual(TEXT("The solid region fades with the slide"), Strips[0].Z, .5);
        TestTrue(TEXT("The feather fades toward the fixed edge"), Strips.Last().Z < Strips[1].Z);
    }

    const FCIInventorySidebarGeometry Open(600.0, 1000.0, 8.0, 1.0);
    TestTrue(TEXT("The settled sidebar is two tile gaps from the grid"),
        FMath::IsNearlyEqual(Open.GetTravel() - Open.Width, 16.0));
    Strips.Reset();
    Open.PaintVisibleStrips(Open.Width, [&](double Start, double End, double Alpha) { Strips.Emplace(Start, End, Alpha); });
    TestTrue(TEXT("The settled sidebar has its full width and opacity"),
        Strips.Num() == 1 && Strips[0] == FVector(0.0, 1.0, 1.0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCIInventorySavedSetRowsTest,
    "Catalyst.Inventory.SavedSetRowAnimation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCIInventorySavedSetRowsTest::RunTest(const FString&)
{
    FCIInventorySavedSetRows Rows;
    TArray<FCIInventorySavedSet> Sets{{TEXT("One"), TEXT("1")}, {TEXT("Two"), TEXT("2")}};
    const auto Saved = [&](const TCHAR* Id, double Time) {
        const auto* Row = Rows.GetRows().FindByPredicate([&](const auto& Entry) { return Entry.Set.Identifier == Id; });
        check(Row);
        return Rows.Sample(*Row, Time);
    };
    const auto Create = [&](double Time) {
        const auto* Row = Rows.GetRows().FindByPredicate([](const auto& Entry) { return Entry.bCreate; });
        check(Row);
        return Rows.Sample(*Row, Time);
    };

    Rows.Update(Sets, 2, 1.0);
    Sets.Add({TEXT("Three"), TEXT("3")});
    Rows.Update(Sets, 2, 2.0);
    TestEqual(TEXT("Create starts at its previous slot"), Create(2.0).Position, 2.0);
    TestEqual(TEXT("The new row starts invisible at its destination"), Saved(TEXT("3"), 2.0).Opacity, 0.0);
    TestTrue(TEXT("Create slides toward the new slot"), FMath::IsNearlyEqual(Create(2.10).Position, 2.5));
    TestEqual(TEXT("The new row stays in its slot as it fades"), Saved(TEXT("3"), 2.18).Position, 2.0);
    const auto FadeIn = Saved(TEXT("3"), 2.18).Opacity;
    TestTrue(TEXT("The new row fades in while Create moves away"), FadeIn > 0.0 && FadeIn < 1.0);
    Rows = FCIInventorySavedSetRows(Rows);
    TestFalse(TEXT("A refresh with the same rows keeps the animation in progress"), Rows.Update(Sets, 2, 2.18));
    TestEqual(TEXT("A refresh preserves the sampled opacity"), Saved(TEXT("3"), 2.18).Opacity, FadeIn);
    TestEqual(TEXT("Create reaches its new slot"), Create(2.30).Position, 3.0);
    TestEqual(TEXT("The new row reaches full opacity"), Saved(TEXT("3"), 2.30).Opacity, 1.0);

    Rows.Update(Sets, 1, 2.9);
    Sets.RemoveAt(1);
    Rows.Update(Sets, 1, 3.0);
    const auto FadeOut = Saved(TEXT("2"), 3.06);
    TestTrue(TEXT("The deleted row fades in its old slot"),
        FadeOut.Position == 1.0 && FadeOut.Opacity > 0.0 && FadeOut.Opacity < 1.0);
    TestEqual(TEXT("The row below waits for the deleted row to fade"), Saved(TEXT("3"), 3.06).Position, 2.0);
    TestEqual(TEXT("The deleted row is gone during the slide"), Saved(TEXT("2"), 3.22).Opacity, 0.0);
    TestTrue(TEXT("The row below slides up"), FMath::IsNearlyEqual(Saved(TEXT("3"), 3.22).Position, 1.5));
    TestTrue(TEXT("Create also slides up"), FMath::IsNearlyEqual(Create(3.22).Position, 2.5));
    TestEqual(TEXT("The row above does not move"), Saved(TEXT("1"), 3.25).Position, 0.0);
    TestEqual(TEXT("The gap is closed"), Saved(TEXT("3"), 3.35).Position, 1.0);

    Rows = {};
    for (int32 Index = Sets.Num(); Index < FCIInventorySavedSetRows::VisibleCount - 1; ++Index)
    {
        const auto Name = LexToString(Index);
        Sets.Add({Name, TEXT("extra-") + Name});
    }
    Rows.Update(Sets, Sets.Num(), 4.0);
    Sets.Add({TEXT("Newest"), TEXT("newest")});
    Rows.Update(Sets, Sets.Num() - 1, 5.0);
    TestEqual(TEXT("At capacity Create remains visible below the new row"),
        Create(5.3).Position, double(FCIInventorySavedSetRows::VisibleCount - 1));
    TestEqual(TEXT("At capacity the new row is directly above Create"),
        Saved(TEXT("newest"), 5.3).Position, Create(5.3).Position - 1.0);
    Sets.Pop();
    Rows.Update(Sets, Sets.Num(), 6.0);
    TestEqual(TEXT("Deleting at capacity keeps the top of the list anchored"), Saved(TEXT("3"), 6.4).Position, 0.0);
    TestEqual(TEXT("Create still moves up after a deletion at capacity"),
        Create(6.4).Position, double(FCIInventorySavedSetRows::VisibleCount - 2));
    return true;
}

bool FCIInventoryPresentationTest::RunTest(const FString&)
{
    const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("CatalystInventory"));
    FString Json;
    if (!TestTrue(TEXT("Load the GT-authored Inventory graph"), Plugin &&
        FFileHelper::LoadFileToString(Json, *(Plugin->GetBaseDir() / TEXT("Tests/Fixtures/InventoryPresentation.json")))))
    {
        return false;
    }

    auto Graph = std::make_shared<magritte::Graph>(magritte::Graph::decode(TCHAR_TO_UTF8(*Json)));
    const FCFViewContext Context{*GetTransientPackage(), MakeShared<FCFViewState>()};
    const auto Open = [&]() {
        return Cast<UCIInventoryView>(FCIInventoryModel(
            FCFMagritteBinding::Find(Graph, "inventoryForProfile").GetValue()).AsView(Context));
    };

    TStrongObjectPtr<UCIInventoryView> View(Open());
    if (!TestNotNull(TEXT("A model answers its Inventory view"), View.Get()))
    {
        return false;
    }
    const auto Slate = View->TakeWidget();
    auto* Shell = CastChecked<UCIInventoryShell>(View->WidgetTree->RootWidget);
    auto* Menu = Shell->GetMenu();
    TestEqual(TEXT("The container yields four menu items"), Menu->GetChildrenCount(), 4);
    TestEqual(TEXT("The initial Gear tab follows the first description"), Menu->GetSelectedIndex(), 1);
    const auto ShellSlate = Shell->TakeWidget();
    const auto Press = [&](const FKey& Key) {
        return ShellSlate->OnKeyDown(ShellSlate->GetCachedGeometry(),
            FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0)).IsEventHandled();
    };
    TestTrue(TEXT("Q is routed to the previous inventory tab"), Press(EKeys::Q));
    TestEqual(TEXT("Q opens Apparel"), Menu->GetSelectedIndex(), 0);
    TestTrue(TEXT("E is routed to the next inventory tab"), Press(EKeys::E));
    TestEqual(TEXT("E returns to Gear"), Menu->GetSelectedIndex(), 1);
    bool bClosed = false;
    Shell->SetCloseAction(FSimpleDelegate::CreateLambda([&] { bClosed = true; }));
    TestTrue(TEXT("Tab activates the bound close action"), Press(EKeys::Tab) && bClosed);
    Shell->SetCloseAction({});
    if (FApp::CanEverRender())
    {
        auto* Theme = NewObject<UCIInventoryTileTheme>(Shell);
        Theme->Style.Background = FLinearColor::Green;
        Theme->Style.FocusedBackground = FLinearColor::Red;
        Theme->Scrollbar.Width = 6.f;
        Theme->Scrollbar.TrackTint = FLinearColor::Blue;
        Theme->Scrollbar.ThumbTint = FLinearColor::Yellow;
        Shell->SetLayoutTheme(Theme);
        auto* Renderer = new FWidgetRenderer(false);
        const FVector2D Size(1280, 720);
        const auto Geometry = FGeometry::MakeRoot(Size, FSlateLayoutTransform());
        const auto Capture = [&] {
            TArray<FColor> Pixels;
            if (auto* Target = Renderer->DrawWidget(ShellSlate, Size))
            {
                Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels);
            }
            return Pixels;
        };
        const auto ReadSidebarRows = [&] {
            const auto Pixels = Capture();
            TArray<FColor> Rows;
            if (!Pixels.IsEmpty())
            {
                FColor Previous = FColor::Black;
                // This column crosses the sidebar fill clear of the row labels and tile borders.
                constexpr int32 Column = 292;
                for (int32 Y = 0; Y < Size.Y; ++Y)
                {
                    const FColor Pixel = Pixels[Y * int32(Size.X) + Column];
                    const FColor Fill = Pixel.R > 180 && Pixel.G < 60 ? FColor::Red
                        : Pixel.G > 180 && Pixel.R < 60 ? FColor::Green : FColor::Black;
                    if (Fill != Previous && Fill != FColor::Black)
                    {
                        Rows.Add(Fill);
                    }
                    Previous = Fill;
                }
            }
            return Rows;
        };
        const auto ReadScrollbar = [&] {
            const auto Pixels = Capture();
            TPair<FBox2D, FBox2D> Bounds{FBox2D(ForceInit), FBox2D(ForceInit)};
            for (int32 Index = 0; Index < Pixels.Num(); ++Index)
            {
                const FColor Color = Pixels[Index];
                const FVector2D Point(Index % int32(Size.X), Index / int32(Size.X));
                if (Color.B > 180 && Color.R < 60 && Color.G < 60)
                {
                    Bounds.Key += Point;
                }
                if (Color.R > 180 && Color.G > 180 && Color.B < 60)
                {
                    Bounds.Value += Point;
                }
            }
            return Bounds;
        };
        for (const auto& Section : {TPair<int32, FName>{1, TEXT("gear")}, TPair<int32, FName>{0, TEXT("apparel")}})
        {
            Menu->SelectItem(Section.Key);
            Shell->SetActionSection(Section.Value);
            Shell->SetSavedSets({{TEXT("One"), TEXT("one")}, {TEXT("Two"), TEXT("two")}});
            TestTrue(TEXT("Open the saved-set sidebar"), Press(EKeys::G));
            ShellSlate->Tick(Geometry, 0.0, 0.f);
            FPlatformProcess::Sleep(.21f);
            const TArray<FColor> First{FColor::Red, FColor::Green, FColor::Green};
            TestTrue(TEXT("The first selection shows both saved rows and Create"), ReadSidebarRows() == First);
            TestTrue(TEXT("Move the saved-set selection"), Press(EKeys::Down));
            const TArray<FColor> Second{FColor::Green, FColor::Red, FColor::Green};
            TestTrue(TEXT("Moving selection changes only the highlighted fill"), ReadSidebarRows() == Second);

            TArray<FCIInventorySavedSet> Sets;
            for (int32 Index = 0; Index < FCIInventorySavedSetRows::VisibleCount - 1; ++Index)
            {
                const FString Name = FString::FromInt(Index);
                Sets.Add({Name, Name});
            }
            Shell->SetSavedSets(Sets);
            const auto Fits = ReadScrollbar();
            TestTrue(TEXT("Six rows including Create show no scrollbar"), !Fits.Key.bIsValid && !Fits.Value.bIsValid);
            Sets.Add({TEXT("Sixth saved entry"), TEXT("sixth")});
            Shell->SetSavedSets(Sets);
            const auto AtTop = ReadScrollbar();
            if (TestTrue(TEXT("An overflowing sidebar renders the themed track and thumb"),
                AtTop.Key.bIsValid && AtTop.Value.bIsValid))
            {
                TestTrue(TEXT("The themed thumb is centered in the gap"),
                    AtTop.Value.GetCenter().X > 324.0 && AtTop.Value.GetCenter().X < 329.0);
                TestTrue(TEXT("The thumb starts at the top of the track"), AtTop.Value.Min.Y < AtTop.Key.Min.Y);
                for (int32 Index = 0; Index < Sets.Num(); ++Index)
                {
                    Press(EKeys::Down);
                }
                const auto AtBottom = ReadScrollbar();
                TestTrue(TEXT("Scrolling moves the thumb to the bottom of the same track"),
                    AtBottom.Key.bIsValid && AtBottom.Value.bIsValid && AtBottom.Key.Max.Y < AtBottom.Value.Max.Y
                    && AtBottom.Value.Min.Y > AtTop.Value.Min.Y);
            }
            Press(EKeys::G);
        }
        BeginCleanup(Renderer);
    }
    TestTrue(TEXT("Select Resources"), Menu->SelectItem(2));

    TStrongObjectPtr<UCIInventoryView> Reopened(Open());
    if (!TestNotNull(TEXT("The model can be rendered again"), Reopened.Get()))
    {
        return false;
    }
    const auto ReopenedSlate = Reopened->TakeWidget();
    auto* ReopenedShell = CastChecked<UCIInventoryShell>(Reopened->WidgetTree->RootWidget);
    TestEqual(TEXT("The last selected description is restored"), ReopenedShell->GetMenu()->GetSelectedIndex(), 2);
    auto* ActiveSlot = Cast<UNamedSlot>(ReopenedShell->GetMainPanel()->GetActiveWidget());
    auto* Content = ActiveSlot ? Cast<UTextBlock>(ActiveSlot->GetContent()) : nullptr;
    if (TestNotNull(TEXT("The selected relation creates its own view"), Content))
    {
        TestEqual(TEXT("The panel displays the related object's value"), Content->GetText().ToString(),
            FString(TEXT("Owned resources")));
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCIInventoryCatalogProfileTest, "Catalyst.Inventory.CatalogProfile",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCIInventoryCatalogProfileTest::RunTest(const FString&)
{
    const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("CatalystInventory"));
    FString Json;
    if (!TestTrue(TEXT("Load the server catalog profile"), Plugin &&
        FFileHelper::LoadFileToString(Json, *(Plugin->GetBaseDir() / TEXT("Tests/Fixtures/CatalogGadgetProfile.json")))))
    {
        return false;
    }

    TestFalse(TEXT("Reject malformed graphs"), CIInventoryProfile::DecodeUser(TEXT("{"), TEXT("inventory-fixture")).IsSet());
    TestFalse(TEXT("Reject another user"), CIInventoryProfile::DecodeUser(Json, TEXT("another-user")).IsSet());
    TestTrue(TEXT("Decode the uncompressed preview JSON"), CIInventoryProfile::DecodeUser(Json, TEXT("inventory-fixture")).IsSet());
    TArray<uint8> Body;
    if (!TestTrue(TEXT("Load the gateway's compressed profile"),
        FFileHelper::LoadFileToArray(Body, *(Plugin->GetBaseDir() / TEXT("Tests/Fixtures/CatalogGadgetProfile.reply")))))
    {
        return false;
    }
    TestFalse(TEXT("Reject a different session identity"), CIInventoryProfile::DecodeReply(Body, TEXT("another-user")).IsSet());
    TestFalse(TEXT("Reject a truncated ZLIB envelope"), CIInventoryProfile::DecodeReply(MakeArrayView(Body.GetData(), 7),
        TEXT("inventory-fixture")).IsSet());
    auto Oversized = Body;
    Oversized[7] = 1;
    TestFalse(TEXT("Reject an oversized graph before decompression"),
        CIInventoryProfile::DecodeReply(Oversized, TEXT("inventory-fixture")).IsSet());
    const auto User = CIInventoryProfile::DecodeReply(Body, TEXT("inventory-fixture"));
    if (!TestTrue(TEXT("Decode the authorized inventory"), User.IsSet()))
    {
        return false;
    }
    const auto Gear = User->Follow("profile")->Follow("inventory")->Follow("gear");
    const auto Gadgets = Gear ? Gear->Related("gadgets", 2) : TArray<FCFMagritteBinding>();
    if (!TestEqual(TEXT("Both equipped gadgets are described"), Gadgets.Num(), 2))
    {
        return false;
    }
    for (int32 Index = 0; Index < Gadgets.Num(); ++Index)
    {
        const auto Inspector = Gadgets[Index].Follow("inspector");
        if (!TestTrue(TEXT("The selected gadget provides an inspector"), Inspector.IsSet()))
        {
            continue;
        }
        const auto Controls = Inspector->Follow(Inspector->ObjectId() + ":controls:section");
        if (TestTrue(TEXT("The inspector provides controller bindings"), Controls.IsSet()))
        {
            const auto Fields = Controls->Describe().orderedChildren();
            if (TestEqual(TEXT("There is one activation binding"), Fields.size(), std::size_t(1)))
            {
                const auto Key = Controls->Read(*Fields.front());
                const auto* Symbol = std::get_if<magritte::Value::Symbol>(&Key.data);
                TestTrue(TEXT("The binding uses the equipped slot's controller key"),
                    Symbol && Symbol->utf8 == (Index == 0 ? "Gamepad_RightShoulder" : "Gamepad_RightTrigger"));
            }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCIInventoryCatalogGearTest, "Catalyst.Inventory.CatalogGear",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCIInventoryCatalogGearTest::RunTest(const FString&)
{
    const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("CatalystInventory"));
    FString Json;
    if (!TestTrue(TEXT("Load a profile with catalog gear and gadgets"), Plugin &&
        FFileHelper::LoadFileToString(Json, *(Plugin->GetBaseDir() / TEXT("Tests/Fixtures/CatalogGearProfile.json")))))
    {
        return false;
    }
    std::shared_ptr<const magritte::Graph> ProfileGraph;
    const auto User = CIInventoryProfile::DecodeUser(Json, TEXT("inventory-fixture"), &ProfileGraph);
    if (!TestTrue(TEXT("Decode the server-authored profile"), User.IsSet()))
    {
        return false;
    }
    const auto Gear = User->Follow("profile")->Follow("inventory")->Follow("gear");
    if (!TestTrue(TEXT("The profile includes Equipment"), Gear.IsSet()))
    {
        return false;
    }
    const auto Equipped = Gear->Related("equippedGear", 16);
    struct FExpectedItem
    {
        int32 Index;
        int32 Attributes;
        int32 Sockets;
        const char* Core;
    };
    const FExpectedItem Expected[] = {{1, 2, 2, "+80"}, {2, 2, 1, "+1"}, {4, 1, 0, "+50"}};
    for (const auto& Piece : Expected)
    {
        if (!TestTrue(TEXT("The occupied slot is present"), Equipped.IsValidIndex(Piece.Index)))
        {
            return false;
        }
        const auto Inspector = Equipped[Piece.Index].Follow("inspector");
        if (!TestTrue(TEXT("Gear exposes the generic inspector"), Inspector.IsSet()))
        {
            continue;
        }
        const auto Core = Inspector->Follow(Inspector->ObjectId() + ":primary:section");
        const auto Attributes = Inspector->Follow(Inspector->ObjectId() + ":modifiers:section");
        const auto Mods = Inspector->Follow(Inspector->ObjectId() + ":slots:section");
        if (TestTrue(TEXT("Gear exposes its rolled core"), Core.IsSet()))
        {
            const auto Fields = Core->Describe().orderedChildren();
            if (TestEqual(TEXT("There is one core attribute"), int32(Fields.size()), 1))
            {
                const auto Value = Core->Read(*Fields.front());
                const auto* Text = std::get_if<std::string>(&Value.data);
                TestTrue(TEXT("The core value comes from the owned gear"), Text && *Text == Piece.Core);
            }
        }
        TestEqual(TEXT("Show each rolled secondary attribute"),
            Attributes ? int32(Attributes->Describe().children.size()) : 0, Piece.Attributes);
        TestEqual(TEXT("Show only the supported mod sockets"),
            Mods ? int32(Mods->Describe().children.size()) : 0, Piece.Sockets);
    }
    if (FApp::CanEverRender())
    {
        // Give the legacy catalog fixture the same marker IDs supplied by the live Gateway.
        auto MarkerGraph = std::make_shared<magritte::Graph>(*ProfileGraph);
        const auto& PackId = Equipped[1].ObjectId();
        auto IdentityGraph = std::make_shared<magritte::Graph>(*ProfileGraph);
        auto& Pack = IdentityGraph->objects.at(PackId);
        auto Description = std::make_shared<magritte::Description>(*Pack.description);
        auto Category = std::make_shared<magritte::Description>();
        Category->id = "inspectorCategory";
        Description->children.push_back(Category);
        Pack.description = Description;
        Pack.values[Category->id] = magritte::Value("Backpack");
        Pack.values["inspectorArmour"] = magritte::Value(std::int64_t(150000));
        Pack.values["tierId"] = magritte::Value(std::int64_t(2));
        auto SummaryGraph = std::make_shared<magritte::Graph>(*IdentityGraph);
        SummaryGraph->objects.at(PackId).values.erase("inspectorArmour");
        TStrongObjectPtr<UCIEquipmentTile> SummaryTile(NewObject<UCIEquipmentTile>());
        SummaryTile->BindItem(FCFMagritteBinding::Find(SummaryGraph, PackId).GetValue());
        TestEqual(TEXT("The backpack binds the server's Specialized tier unchanged"), SummaryTile->TierId, 2);
        const auto& Palette = GetDefault<UCIGearRowTheme>()->TierColors;
        const auto Standard = Palette.FindRef(1);
        const auto Specialized = Palette.FindRef(SummaryTile->TierId);
        const auto Superior = Palette.FindRef(3);
        const auto Classified = Palette.FindRef(5);
        TestTrue(TEXT("Standard uses a lime band"), Standard.G > Standard.R && Standard.R > Standard.B);
        TestTrue(TEXT("The Specialized backpack uses a blue band"), Specialized.B > Specialized.G && Specialized.G > Specialized.R);
        TestTrue(TEXT("Superior uses a purple band"), Superior.R > Superior.G && Superior.B > Superior.G);
        TestTrue(TEXT("Classified uses a distinct green band"), Classified.G > Classified.R && Classified.G > Classified.B
            && Classified.G < Standard.G);
        const auto HighEnd = Palette.FindRef(4);
        const auto Exotic = Palette.FindRef(6);
        TestTrue(TEXT("Exotic uses a deep orange band distinct from High-End"),
            Exotic.R > Exotic.G && Exotic.G > Exotic.B && Exotic.G < HighEnd.G && Exotic.R > 2.f * Exotic.G);

        TStrongObjectPtr<UCIInspectorIdentityTile> IdentityTile(NewObject<UCIInspectorIdentityTile>());
        IdentityTile->InitializeFrom(*SummaryTile, FCFMagritteBinding::Find(IdentityGraph, PackId));
        const auto Identity = FindTag(IdentityTile->TakeWidget(), TEXT("InventoryInspectorIdentity"));
        if (TestTrue(TEXT("The gear inspector builds an identity card"), Identity.IsValid())
            && TestEqual(TEXT("Gear identity has a name, manufacturer and armor"), Identity->GetChildren()->Num(), 3))
        {
            auto* Lines = Identity->GetChildren();
            const auto Title = StaticCastSharedRef<STextBlock>(Lines->GetChildAt(0));
            const auto Brand = StaticCastSharedRef<STextBlock>(Lines->GetChildAt(1));
            TestEqual(TEXT("The identity title matches the brand label size"), Title->GetFont().Size, Brand->GetFont().Size);
            TestEqual(TEXT("The identity title is bold"), Title->GetFont().TypefaceFontName, FName(TEXT("Bold")));
            TestTrue(TEXT("The name is taken from the selected item"), Title->GetText().EqualTo(SummaryTile->GetItemLabel()));
            TestTrue(TEXT("The third line shows the paged armor value"), ContainsText(Lines->GetChildAt(2), TEXT("150k Armor")));
            TestFalse(TEXT("The gear identity omits the item type"), ContainsText(Identity.ToSharedRef(), TEXT("Backpack")));
        }

        MarkerGraph->objects.at(PackId).values["defensiveAttributes"] = magritte::Value(
            magritte::Value::Array{magritte::Value("armour"), magritte::Value("hazardProtection")});
        const auto ModifierSection = CIInventoryRowData::Card(Equipped[1], "modifiers");
        if (!TestTrue(TEXT("The pack fixture contains a minor attribute"), ModifierSection
            && !ModifierSection->Describe().children.empty()))
        {
            return false;
        }
        auto& Modifiers = MarkerGraph->objects.at(ModifierSection->ObjectId());
        auto Section = std::make_shared<magritte::Description>(*Modifiers.description);
        auto Minor = std::make_shared<magritte::Description>(*Section->children[0]);
        Minor->properties["metadata:ciAttributeIdentifier"] = magritte::Value("hazardProtection");
        Minor->properties["metadata:ciMeterMillionths"] = magritte::Value(std::int64_t(1000000));
        Section->children[0] = Minor;
        Modifiers.description = Section;

        const auto PackSockets = Equipped[1].Related("modSlots", 2);
        if (!TestEqual(TEXT("The pack fixture has two sockets"), PackSockets.Num(), 2))
        {
            return false;
        }
        MarkerGraph->objects.at(PackSockets[0].ObjectId()).values["equippedModIdentifier"] =
            magritte::Value("fixture-mod");

        const auto MarkerCenter = [](const SWidget& Widget)
        {
            const auto& Geometry = Widget.GetPaintSpaceGeometry();
            return Geometry.LocalToAbsolute(Geometry.GetLocalSize() * .5f);
        };
        const auto& DefaultTheme = *GetDefault<UCIInventoryTileTheme>();
        TestEqual(TEXT("The default mod square is 10 Slate units"), DefaultTheme.ModSquareSize, 10.f);
        TestEqual(TEXT("The default major circle is 12 Slate units"), DefaultTheme.MajorAttributeCircleSize, 12.f);
        TestEqual(TEXT("The default minor circle is 10 Slate units"), DefaultTheme.MinorAttributeCircleSize, 10.f);
        TestEqual(TEXT("The max-roll gradient has a 45 percent bottom opacity"),
            DefaultTheme.MaximumRollGradientTint.A, .45f);
        for (const char* Kind : {"gear", "weapon"})
        {
            TStrongObjectPtr<UCIEquipmentTile> Tile(NewObject<UCIEquipmentTile>());
            auto* Theme = NewObject<UCIEquipmentTileTheme>(Tile.Get());
            Theme->FilledMod = FLinearColor::Green;
            Theme->EmptyMod = FLinearColor::Red;
            Theme->ModSquareSize = FCStringAnsi::Strcmp(Kind, "gear") == 0 ? 10.f : 12.f;
            Theme->MajorAttributeCircleSize = 14.f;
            Theme->MinorAttributeCircleSize = 9.f;
            Theme->Style.Background = FLinearColor::Black;
            Theme->MaximumRollGradientTint = FLinearColor::Red.CopyWithNewOpacity(.45f);
            Tile->Theme = Theme;
            auto TileGraph = std::make_shared<magritte::Graph>(*MarkerGraph);
            TileGraph->objects.at(PackId).values["inventoryTypeCount"] = magritte::Value(std::int64_t(14));
            TileGraph->objects.at(PackId).values["presentationKind"] = magritte::Value(Kind);
            Tile->BindItem(FCFMagritteBinding::Find(TileGraph, PackId).GetValue());
            const auto Surface = Tile->TakeWidget();
            const FVector2D Size(240.f, 110.f);
            auto* Renderer = new FWidgetRenderer(false);
            auto* Target = Renderer->DrawWidget(Surface, Size);
            const auto Mods = FindTag(Surface, TEXT("EquipmentTileLeftMarkers"));
            const auto Attributes = FindTag(Surface, TEXT("EquipmentTileRightAttributes"));
            const auto Count = FindTag(Surface, TEXT("InventoryTileTypeCount"));
            if (TestTrue(TEXT("The equipment tile has an inventory count"), Count.IsValid()))
            {
                TestEqual(TEXT("The top-left count comes from the slot"),
                    StaticCastSharedPtr<STextBlock>(Count)->GetText().ToString(), FString(TEXT("14")));
            }
            if (TestTrue(TEXT("The equipment tile has separate mod and attribute groups"), Mods && Attributes))
            {
                TArray<FColor> Pixels;
                const int32 Width = int32(Size.X);
                const bool bCaptured = TestTrue(TEXT("Draw the markers into the render target"),
                    Target && Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels)
                    && Pixels.Num() == Width * int32(Size.Y));
                const auto SamplePixel = [&](const auto& Position)
                {
                    const int32 X = FMath::FloorToInt(Position.X);
                    const int32 Y = FMath::FloorToInt(Position.Y);
                    return bCaptured && X >= 0 && X < Width && Y >= 0 && Y < int32(Size.Y)
                        ? Pixels[Y * Width + X] : FColor::Black;
                };
                if (TestEqual(TEXT("The left group contains only the two mod slots"), Mods->GetChildren()->Num(), 2))
                {
                    const auto Square = Mods->GetChildren()->GetChildAt(0)->GetChildren()->GetChildAt(0);
                    const auto SquareSize = Square->GetDesiredSize();
                    TestTrue(TEXT("The mod square reads its theme size"),
                        SquareSize.X == Theme->ModSquareSize && SquareSize.Y == Theme->ModSquareSize);
                    if (bCaptured)
                    {
                        const auto SampleSocket = [&](int32 Index, int32 OffsetX, int32 OffsetY)
                        {
                            const auto Socket = Mods->GetChildren()->GetChildAt(Index)->GetChildren()->GetChildAt(0);
                            const auto Center = MarkerCenter(*Socket);
                            return SamplePixel(FVector2D(Center.X + OffsetX, Center.Y + OffsetY));
                        };
                        const auto Filled = SampleSocket(0, 0, 0);
                        const auto Empty = SampleSocket(1, 0, 0);
                        int32 EdgeRed = 0;
                        const int32 HalfSquare = FMath::RoundToInt(Theme->ModSquareSize * .5f);
                        for (int32 Offset = HalfSquare - 2; Offset <= HalfSquare + 1; ++Offset)
                        {
                            for (const auto Pixel : {SampleSocket(1, -Offset, 0), SampleSocket(1, Offset, 0),
                                SampleSocket(1, 0, -Offset), SampleSocket(1, 0, Offset)})
                            {
                                EdgeRed = FMath::Max(EdgeRed, Pixel.R - Pixel.G);
                            }
                        }
                        TestTrue(TEXT("An installed mod draws a solid square"), Filled.G > Filled.R + 100);
                        TestTrue(*FString::Printf(TEXT("An empty socket draws a hollow square (edge %d, centre %s)"),
                            EdgeRed, *Empty.ToString()), EdgeRed > 50 && Empty.R < Empty.G + 30);
                    }
                }
                if (TestEqual(TEXT("The right group contains only the core and minor attributes"),
                    Attributes->GetChildren()->Num(), 2))
                {
                    const auto MajorMarker = Attributes->GetChildren()->GetChildAt(0);
                    const auto MinorMarker = Attributes->GetChildren()->GetChildAt(1);
                    const auto MajorCircle = FindTag(MajorMarker, TEXT("InventoryAttributeCircle"));
                    const auto MinorCircle = FindTag(MinorMarker, TEXT("InventoryAttributeCircle"));
                    const auto Gradient = FindTag(MinorMarker, TEXT("EquipmentMaximumRollGradient"));
                    TestFalse(TEXT("An ordinary roll has no max-roll gradient"),
                        FindTag(MajorMarker, TEXT("EquipmentMaximumRollGradient")).IsValid());
                    if (TestTrue(TEXT("Both circles and the max-roll gradient render"), MajorCircle && MinorCircle && Gradient))
                    {
                        TestEqual(TEXT("The major circle reads its theme size"),
                            double(MajorCircle->GetDesiredSize().X), double(Theme->MajorAttributeCircleSize));
                        TestEqual(TEXT("The minor circle reads its theme size"),
                            double(MinorCircle->GetDesiredSize().X), double(Theme->MinorAttributeCircleSize));
                        const auto MajorCenter = MarkerCenter(*MajorCircle);
                        const auto MinorCenter = MarkerCenter(*MinorCircle);
                        if (Mods->GetChildren()->Num() == 2)
                        {
                            const auto Mod = Mods->GetChildren()->GetChildAt(0)->GetChildren()->GetChildAt(0);
                            const auto ModCenter = MarkerCenter(*Mod);
                            TestTrue(TEXT("The squares and both circles share the original bottom centerline"),
                                FMath::IsNearlyEqual(ModCenter.Y, MajorCenter.Y, .1)
                                && FMath::IsNearlyEqual(ModCenter.Y, MinorCenter.Y, .1)
                                && FMath::IsNearlyEqual(double(ModCenter.Y), Size.Y - Theme->Spacing - .5 * Theme->MarkerSize, .1));
                        }
                        const auto& Box = Gradient->GetPaintSpaceGeometry();
                        const auto BoxSize = Box.GetLocalSize();
                        const auto BoxCenter = MarkerCenter(*Gradient);
                        const auto BoxBottom = Box.LocalToAbsolute(FVector2D(0.f, BoxSize.Y));
                        TestTrue(TEXT("The max-roll box contains the circle and reaches the tile bottom"),
                            FMath::IsNearlyEqual(double(BoxBottom.Y), Size.Y, .1)
                            && FMath::IsNearlyEqual(BoxCenter.Y, MinorCenter.Y, .1)
                            && BoxSize.X >= MinorCircle->GetDesiredSize().X
                            && BoxSize.Y >= MinorCircle->GetDesiredSize().Y);
                        if (bCaptured)
                        {
                            const auto CenterStop = SamplePixel(Box.LocalToAbsolute(FVector2D(1.f, BoxSize.Y * .5f - 1.f)));
                            const auto MidFade = SamplePixel(Box.LocalToAbsolute(FVector2D(1.f, BoxSize.Y * .75f)));
                            const auto Bottom = SamplePixel(Box.LocalToAbsolute(FVector2D(1.f, BoxSize.Y - 2.f)));
                            TestTrue(TEXT("The gradient is clear at the circle midpoint and strengthens towards the bottom"),
                                CenterStop.R < 10 && MidFade.R > CenterStop.R + 12 && Bottom.R > MidFade.R + 12);
                        }
                    }
                }
                const auto ModPosition = Mods->GetPaintSpaceGeometry().GetAbsolutePosition();
                const auto AttributePosition = Attributes->GetPaintSpaceGeometry().GetAbsolutePosition();
                TestTrue(TEXT("Equipment markers sit in opposite corners of the footer"),
                    ModPosition.X < Size.X * .5 && AttributePosition.X > Size.X * .5
                    && ModPosition.Y > Size.Y * .5 && AttributePosition.Y > Size.Y * .5);
            }
            BeginCleanup(Renderer);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCIInventoryCatalogWeaponsTest, "Catalyst.Inventory.CatalogWeapons",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCIInventoryCatalogWeaponsTest::RunTest(const FString&)
{
    const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("CatalystInventory"));
    FString Json;
    if (!TestTrue(TEXT("Load the catalog weapon profile"), Plugin &&
        FFileHelper::LoadFileToString(Json, *(Plugin->GetBaseDir() / TEXT("Tests/Fixtures/CatalogWeaponProfile.json")))))
    {
        return false;
    }
    std::shared_ptr<const magritte::Graph> ProfileGraph;
    const auto OriginalUser = CIInventoryProfile::DecodeUser(Json, TEXT("inventory-fixture"), &ProfileGraph);
    if (!TestTrue(TEXT("Decode the weapon profile"), OriginalUser.IsSet()))
    {
        return false;
    }

    // Exercise the same formatted values sent by the Gateway, including its extra headshot stat.
    const auto InspectableGraph = std::make_shared<magritte::Graph>(*ProfileGraph);
    auto StatsModel = InspectableGraph->objects.find("item:pathfinder-carbine:inspector:stats");
    if (!TestTrue(TEXT("The weapon fixture has a Core Stats model"), StatsModel != InspectableGraph->objects.end()))
    {
        return false;
    }
    auto StatsDescription = std::make_shared<magritte::Description>(*StatsModel->second.description);
    const auto ReloadField = std::find_if(StatsDescription->children.begin(), StatsDescription->children.end(),
        [](const auto& Field) { return CIInventoryRowData::DisplayValue(Field->property("label")).ToString() == TEXT("Reload time"); });
    if (!TestTrue(TEXT("The fixture has reload time"), ReloadField != StatsDescription->children.end()))
    {
        return false;
    }
    StatsModel->second.values[(*ReloadField)->id] = magritte::Value("1.74 s");
    auto Headshot = std::make_shared<magritte::Description>(**ReloadField);
    Headshot->id = "fixtureHeadshotDamage";
    Headshot->properties["label"] = magritte::Value("Headshot Damage");
    Headshot->properties["priority"] = magritte::Value(std::int64_t(60));
    StatsModel->second.values[Headshot->id] = magritte::Value("100%");
    StatsDescription->children.push_back(Headshot);
    StatsModel->second.description = StatsDescription;

    auto& FalloffModel = InspectableGraph->objects.at("item:pathfinder-carbine:inspector:falloff");
    auto FalloffDescription = std::make_shared<magritte::Description>(*FalloffModel.description);
    auto LastKnot = std::make_shared<magritte::Description>(*FalloffDescription->children.back());
    LastKnot->properties["metadata:ciDistanceMetres"] = magritte::Value(100.5);
    FalloffModel.values[LastKnot->id] = magritte::Value(64.5);
    FalloffDescription->children.back() = LastKnot;
    FalloffModel.description = FalloffDescription;

    auto& HandlingModel = InspectableGraph->objects.at("item:pathfinder-carbine:inspector:meters");
    auto HandlingDescription = std::make_shared<magritte::Description>(*HandlingModel.description);
    auto AccuracyField = std::make_shared<magritte::Description>(*HandlingDescription->children.front());
    AccuracyField->properties["metadata:ciHandlingMaximum"] = magritte::Value(std::int64_t(1));
    HandlingModel.values[AccuracyField->id] = magritte::Value(.734);
    HandlingDescription->children.front() = AccuracyField;
    HandlingModel.description = HandlingDescription;

    // Match the gateway's rendered order with the Classified card before the item summary.
    auto& PackInspector = InspectableGraph->objects.at("item:pack-fixture:inspector");
    auto PackDescription = std::make_shared<magritte::Description>(*PackInspector.description);
    auto& PackFields = PackDescription->children;
    const auto Slots = std::find_if(PackFields.begin(), PackFields.end(),
        [](const auto& Field) { return Field->id == "item:pack-fixture:inspector:slots:section"; });
    if (!TestTrue(TEXT("The pack fixture has a section to render as a set card"), Slots != PackFields.end()))
    {
        return false;
    }
    auto Classified = std::make_shared<magritte::Description>(**Slots);
    Classified->properties["label"] = magritte::Value("Fixture Classified Set");
    Classified->properties["metadata:ciCard"] = magritte::Value("classifiedSet");
    *Slots = Classified;
    std::rotate(PackFields.begin(), Slots, Slots + 1);
    auto Summary = std::make_shared<magritte::Description>();
    Summary->id = "itemSummary";
    Summary->properties["priority"] = magritte::Value(std::int64_t(5));
    PackDescription->children.push_back(Summary);
    PackInspector.description = PackDescription;
    PackInspector.values[Summary->id] = magritte::Value("A wearable piece of equipment.");

    const auto User = FCFMagritteBinding::Find(InspectableGraph, OriginalUser->ObjectId());
    const auto Inventory = User->Follow("profile")->Follow("inventory");
    const auto Gear = Inventory->Follow("gear");
    if (!TestTrue(TEXT("The combined preview keeps the gadget and gear slots"), Gear
        && Gear->Related("gadgets", 2).Num() == 2 && Gear->Related("equippedGear", 6).Num() == 6))
    {
        return false;
    }
    const auto Weapons = Gear ? Gear->Related("toolsWeapons", 4) : TArray<FCFMagritteBinding>();
    if (!TestEqual(TEXT("Populate the melee, off-hand and ranged slots"), Weapons.Num(), 3))
    {
        return false;
    }

    // Reproduce a paged row whose stats arrive without an inspector.
    const auto PagedGraph = std::make_shared<magritte::Graph>(*InspectableGraph);
    auto& PagedRecord = PagedGraph->objects.at(Weapons.Last().ObjectId());
    auto PagedDescription = std::make_shared<magritte::Description>(*PagedRecord.description);
    auto Fields = PagedDescription->orderedChildren();
    const auto AddField = [&](const char* Id, magritte::Value Value)
    {
        auto Field = std::make_shared<magritte::Description>();
        Field->id = Id;
        Fields.push_back(Field);
        PagedRecord.values[Id] = MoveTemp(Value);
    };
    AddField("damagePerShot", magritte::Value("403809.5"));
    AddField("roundsPerMinute", magritte::Value(std::int64_t(90)));
    AddField("magazineCapacity", magritte::Value(std::int64_t(7)));
    PagedDescription->children = magritte::DescriptionChildren(MoveTemp(Fields));
    PagedRecord.description = PagedDescription;
    PagedRecord.values.erase("inspector");
    const auto PagedWeapon = FCFMagritteBinding::Find(PagedGraph, Weapons.Last().ObjectId());
    if (TestTrue(TEXT("The paged weapon fixture has no inspector"), PagedWeapon && !PagedWeapon->Follow("inspector")))
    {
        TStrongObjectPtr<UCIWeaponToolRow> Row(NewObject<UCIWeaponToolRow>());
        Row->BindItem(*PagedWeapon);
        const auto Widget = Row->TakeWidget();
        const auto Stats = FindTag(Widget, TEXT("InventoryWeaponRowStats"));
        if (TestTrue(TEXT("A paged weapon shows exactly three stat columns"), Stats && Stats->GetChildren()->Num() == 3))
        {
            auto* Children = Stats->GetChildren();
            TestTrue(TEXT("The paged card displays compact damage first"),
                ContainsText(Children->GetChildAt(0), TEXT("DMG")) && ContainsText(Children->GetChildAt(0), TEXT("404k")));
            TestTrue(TEXT("The paged card displays integer RPM second"),
                ContainsText(Children->GetChildAt(1), TEXT("RPM")) && ContainsText(Children->GetChildAt(1), TEXT("90")));
            TestTrue(TEXT("The paged card displays the integer magazine count third"),
                ContainsText(Children->GetChildAt(2), TEXT("MAG")) && ContainsText(Children->GetChildAt(2), TEXT("7")));
        }
        const auto Title = FindTag(Widget, TEXT("InventoryWeaponRowTitle"));
        if (TestTrue(TEXT("The weapon row shows an item title"), Title.IsValid()))
        {
            const auto Font = StaticCastSharedPtr<STextBlock>(Title)->GetFont();
            TestEqual(TEXT("The title uses the gear brand font size"), Font.Size, GetDefault<UCIGearRowTheme>()->BrandFontSize);
            TestEqual(TEXT("The weapon title uses regular weight"), Font.TypefaceFontName, FName(TEXT("Regular")));
        }
        Row->BindItem(Weapons.Last());
        const auto LegacyStats = FindTag(Widget, TEXT("InventoryWeaponRowStats"));
        if (TestTrue(TEXT("The full inspector card contributes only DMG, RPM and MAG"),
            LegacyStats && LegacyStats->GetChildren()->Num() == 3))
        {
            const auto Rpm = LegacyStats->GetChildren()->GetChildAt(1);
            TestTrue(TEXT("Older profiles supply RPM from the inspector fire rate"),
                ContainsText(Rpm, TEXT("RPM")) && ContainsText(Rpm, TEXT("600")));
            TestFalse(TEXT("The weapon card omits headshot damage"), ContainsText(Widget, TEXT("HEADSHOT DAMAGE")));
        }
    }

    magritte::Description NumberLabel;
    NumberLabel.properties["metadata:ciNumberLabels"] = magritte::Value(magritte::Value::Array{
        magritte::Value(magritte::Value::Array{magritte::Value(1625.0), magritte::Value("compact"),
            magritte::Value("/s"), magritte::Value(""), magritte::Value(true)})});
    TestEqual(TEXT("Inspector and classified labels format the unrounded value with lowercase k"),
        CIInventoryRowData::FormatNumberLabel(NumberLabel, magritte::Value("+1.1K/s")).ToString(), FString(TEXT("+1.6k/s")));
    TestEqual(TEXT("Cached labels from old gateways use lowercase k"),
        CIInventoryRowData::FormatNumberLabel(magritte::Description(), magritte::Value("+1.6K/s")).ToString(), FString(TEXT("+1.6k/s")));

    TestEqual(TEXT("Whole percentages omit the fractional digit"),
        CIInventoryNumber::Format(0.05, {.bPercent = true}).ToString(), FString(TEXT("5%")));
    TestEqual(TEXT("Percentages omit the fractional digit after rounding to a whole number"),
        CIInventoryNumber::Format(0.1996, {.bPercent = true}).ToString(), FString(TEXT("20%")));

    NumberLabel.properties["metadata:ciNumberLabels"] = magritte::Value(magritte::Value::Array{
        magritte::Value(magritte::Value::Array{magritte::Value(0.2014), magritte::Value("percent"),
            magritte::Value(""), magritte::Value("PvE "), magritte::Value(true)}),
        magritte::Value(magritte::Value::Array{magritte::Value(-0.1996), magritte::Value("percent"),
            magritte::Value(""), magritte::Value("PvP "), magritte::Value(true)})});
    const FString ExpectedPercentages(TEXT("PvE +20.1% / PvP -20%"));
    TestEqual(TEXT("Inspector and classified labels format signed percentage magnitudes"),
        CIInventoryRowData::FormatNumberLabel(NumberLabel, {}).ToString(), ExpectedPercentages);
    TestEqual(TEXT("Cached percentage labels follow the same rounding rule"),
        CIInventoryRowData::LegacyNumberLabel(magritte::Value("PvE +20.14% / PvP -20.0%")).ToString(),
        ExpectedPercentages);

    const auto Resources = Inventory->Follow("resources");
    if (TestTrue(TEXT("The catalog includes resource stacks"), Resources.IsSet()))
    {
        const auto CheckMultipleStacks = [&](const char* Group, const char* Definition)
        {
            TSet<FString> StackIds;
            for (const auto& Item : Resources->Related(Group, 16))
            {
                for (const auto& Field : Item.Describe().orderedChildren())
                {
                    if (Field->id == "definitionIdentifier")
                    {
                        const auto Value = Item.Read(*Field);
                        if (const auto* Id = std::get_if<std::string>(&Value.data); Id && *Id == Definition)
                        {
                            StackIds.Add(UTF8_TO_TCHAR(Item.ObjectId().c_str()));
                        }
                    }
                }
            }
            TestEqual(TEXT("The resource definition has two distinct stacks"), StackIds.Num(), 2);
        };
        CheckMultipleStacks("rock", "Shale");
        CheckMultipleStacks("wood", "Pine");
        TestEqual(TEXT("Garden starts with Seeds only"), Resources->Related("garden", 16).Num(), 1);
        TestTrue(TEXT("Building resources are deferred"), Resources->Related("building", 16).IsEmpty());
    }

    const char* Damage[] = {"52.8", "34.0", "28.0"};
    const int32 AttachmentCount[] = {0, 2, 3};
    const double Accuracy[] = {0.0, 72.0, .734};
    const int64 DamageRollFill[] = {666667, 416667, 800000};
    const auto ReadMeterFill = [](const magritte::Description& Field)
    {
        const auto Value = Field.property("metadata:ciMeterMillionths");
        const auto* Millionths = std::get_if<std::int64_t>(&Value.data);
        return Millionths ? *Millionths : std::int64_t(-1);
    };
    for (int32 Index = 0; Index < Weapons.Num(); ++Index)
    {
        const auto Inspector = Weapons[Index].Follow("inspector");
        if (!TestTrue(TEXT("An occupied weapon slot has an inspector"), Inspector.IsSet()))
        {
            continue;
        }
        const auto Stats = Inspector->Follow(Inspector->ObjectId() + ":stats:section");
        const auto Core = Inspector->Follow(Inspector->ObjectId() + ":primary:section");
        const auto Handling = Inspector->Follow(Inspector->ObjectId() + ":meters:section");
        const auto Falloff = Inspector->Follow(Inspector->ObjectId() + ":falloff:section");
        TestEqual(TEXT("Only ranged weapons have a falloff curve"),
            Falloff ? int32(Falloff->Describe().children.size()) : 0, Index == 0 ? 0 : 4);
        if (Falloff && Falloff->Describe().children.size() == 4)
        {
            const auto& Curve = Falloff->Describe().children;
            const auto ReadDistance = [](const magritte::Description& Field)
            {
                return CIInventoryRowData::Number(Field.property("metadata:ciDistanceMetres")).Get(-1.0);
            };
            TestEqual(TEXT("Full damage extends to this weapon's optimal range"),
                ReadDistance(*Curve[1]), Index == 1 ? 18.0 : 32.0);
            TestEqual(TEXT("The curve ends at the weapon's longest plotted range"),
                ReadDistance(*Curve.back()), Index == 1 ? 60.0 : 100.5);
            const auto Retained = CIInventoryRowData::Number(Falloff->Read(*Curve.back()));
            TestTrue(TEXT("The curve shows the catalog's retained damage"), Retained && *Retained == (Index == 1 ? 55.0 : 64.5));
        }
        const auto Attachments = Inspector->Follow(Inspector->ObjectId() + ":slots:section");
        if (TestTrue(TEXT("The owned weapon exposes its core roll"), Core && !Core->Describe().children.empty()))
        {
            TestEqual(TEXT("The weapon damage meter uses the catalog roll maximum"),
                ReadMeterFill(*Core->Describe().children.front()), DamageRollFill[Index]);
        }
        TestEqual(TEXT("The attachment card uses the type's sockets"),
            Attachments ? int32(Attachments->Describe().children.size()) : 0, AttachmentCount[Index]);
        TestEqual(TEXT("Only ranged weapons have accuracy and stability"),
            Handling ? int32(Handling->Describe().children.size()) : 0, Index == 0 ? 0 : 2);
        if (Stats && !Stats->Describe().children.empty())
        {
            const auto Value = Stats->Read(*Stats->Describe().children.front());
            const auto* Text = std::get_if<std::string>(&Value.data);
            TestTrue(TEXT("Effective damage includes the weapon's own roll"), Text && *Text == Damage[Index]);
        }
        else
        {
            AddError(TEXT("Weapon stats are missing."));
        }
        if (Handling && !Handling->Describe().children.empty())
        {
            const auto Value = Handling->Read(*Handling->Describe().children.front());
            TestEqual(TEXT("Handling is a numeric value suitable for a meter"),
                CIInventoryRowData::Number(Value).Get(-1.0), Accuracy[Index]);
        }
    }
    for (const auto& Card : Gear->Related("equippedGear", 6))
    {
        const auto Inspector = Card.Follow("inspector");
        if (Inspector && Inspector->ObjectId() == "item:pack-fixture:inspector")
        {
            const auto Core = Inspector->Follow(Inspector->ObjectId() + ":primary:section");
            const auto Rolls = Inspector->Follow(Inspector->ObjectId() + ":modifiers:section");
            if (TestTrue(TEXT("The pack has core and rolled attributes"), Core && Rolls
                && Core->Describe().children.size() == 1 && Rolls->Describe().children.size() == 2))
            {
                TestEqual(TEXT("80 armor fills 80% of the 100 armor track"),
                    ReadMeterFill(*Core->Describe().children.front()), int64(800000));
                TestEqual(TEXT("8% hazard resistance fills two thirds of its 12% track"),
                    ReadMeterFill(*Rolls->Describe().children.front()), int64(666667));
            }
        }
    }
    if (FApp::CanEverRender())
    {
        const FCFViewContext Context{*GetTransientPackage(), MakeShared<FCFViewState>()};
        TStrongObjectPtr<UCIInventoryView> View(Cast<UCIInventoryView>(FCIInventoryModel(*Inventory).AsView(Context)));
        if (!TestNotNull(TEXT("Build a preview with the weapon inspector"), View.Get()))
        {
            return false;
        }
        const auto ViewWidget = View->TakeWidget();
        auto* Shell = View->GetInventoryShell();
        const auto Widget = Shell->TakeWidget();
        const auto Geometry = FGeometry::MakeRoot({1280.0, 720.0}, FSlateLayoutTransform());
        Widget->Tick(Geometry, 0.0, .2f);
        for (int32 Index = 0; Index < 2; ++Index)
        {
            Widget->OnKeyDown(Geometry, FKeyEvent(EKeys::Right, FModifierKeysState(), 0, false, 0, 0));
        }
        Widget->Tick(Geometry, .2, .2f);
        TestEqual(TEXT("The carbine is focused"), Shell->GetInspectorLabelForTest().ToString(),
            FString(TEXT("Pathfinder Carbine")));
        TestEqual(TEXT("Draw three attribute and handling meters, two plot rules, and one curve"),
            Shell->GetInspectorStrokeCountForTest(), 9);

        const auto CheckFalloffPlot = [&](const TSharedRef<SWidget>& Card, bool bFallsOff)
        {
            const auto Plot = FindTag(Card, TEXT("InventoryDamageFalloffPlot"));
            if (!TestTrue(TEXT("The handling card has a falloff plot"), Plot.IsValid()))
            {
                return;
            }
            const auto Chart = Plot.ToSharedRef();
            TestFalse(TEXT("The falloff plot has no percentage labels"),
                ContainsText(Chart, CIInventoryNumber::Format(0.0, {.bPercent = true}).ToString())
                || ContainsText(Chart, CIInventoryNumber::Format(1.0, {.bPercent = true}).ToString()));
            const auto& ChartGeometry = Chart->GetPaintSpaceGeometry();
            const FVector2D Size(ChartGeometry.GetLocalSize());
            const FVector2D Start = ChartGeometry.LocalToAbsolute({1.0, 1.0});
            const FVector2D TopRight = ChartGeometry.LocalToAbsolute({Size.X - 1.0, 1.0});
            for (int32 Index = 0; Index < Shell->GetInspectorStrokeCountForTest(); ++Index)
            {
                const auto Stroke = Shell->GetInspectorStrokeForTest(Index);
                if (Stroke.Num() == 4 && Stroke[0].Equals(Start, .01) && FMath::IsNearlyEqual(Stroke.Last().X, TopRight.X, .01))
                {
                    const auto End = ChartGeometry.LocalToAbsolute({Size.X - 1.0, bFallsOff ? 39.0 : 1.0});
                    TestTrue(TEXT("The full-width curve ends at the expected height"), Stroke.Last().Equals(End, .01));
                    if (!bFallsOff)
                    {
                        for (const FVector2D& Point : Stroke)
                        {
                            TestTrue(TEXT("Full damage stays flat"), FMath::IsNearlyEqual(Point.Y, Start.Y, .01));
                        }
                    }
                    return;
                }
            }
            AddError(TEXT("The falloff stroke does not span the full plot width."));
        };

        if (auto* Tile = const_cast<UCIInventoryTile*>(Shell->GetFocusedTileForTest()))
        {
            auto* PreviousTheme = Tile->Theme.Get();
            auto* FrameTheme = NewObject<UCIInventoryTileTheme>(Tile);
            FrameTheme->Style.Background = FLinearColor::Transparent;
            FrameTheme->Style.FocusedBackground = FLinearColor::Black;
            FrameTheme->Style.Border = FLinearColor(0.f, 1.f, 1.f);
            FrameTheme->Style.Stroke = 3.f;
            Tile->Theme = FrameTheme;
            Tile->SetVisualState(1.f, 1.f);
            FrameTheme->Style.BackdropBlur = 0.f;
            Widget->Tick(Geometry, .4f, .2f);
            const FVector2D Size(Geometry.GetLocalSize());
            const auto Flat = Shell->GetFocusedTileOutlineForTest(Size, false);
            const auto Lifted = Shell->GetFocusedTileOutlineForTest(Size, true);
            TArray<FColor> Pixels;
            auto* Renderer = new FWidgetRenderer(false);
            if (auto* Target = Renderer->DrawWidget(Widget, Size))
            {
                Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels);
            }
            BeginCleanup(Renderer);

            const auto BaselineY = [](const STextBlock& Text)
            {
                const auto& Geometry = Text.GetPaintSpaceGeometry();
                const float Scale = Geometry.GetAccumulatedLayoutTransform().GetScale();
                const auto FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
                return Geometry.LocalToAbsolute(FVector2D(0.0, Geometry.GetLocalSize().Y)).Y
                    + FontMeasure->GetBaseline(Text.GetFont(), Scale);
            };
            const auto Inspector = Shell->GetInspectorWidgetForTest();
            const auto StatsGrid = Inspector ? FindTag(Inspector.ToSharedRef(), TEXT("InventoryWeaponCoreStats")) : nullptr;
            if (TestTrue(TEXT("The weapon inspector has a widget"), Inspector.IsValid()))
            {
                TestFalse(TEXT("Core Stats has no visible heading"), ContainsText(Inspector.ToSharedRef(), TEXT("Core Stats")));
                TestTrue(TEXT("The weapon identity still shows its type"), ContainsText(Inspector.ToSharedRef(), TEXT("Carbine")));
                const auto Handling = FindTag(Inspector.ToSharedRef(), TEXT("InventoryWeaponHandling"));
                if (TestTrue(TEXT("The carbine renders a Weapon Handling card"), Handling.IsValid()))
                {
                    const auto Card = Handling.ToSharedRef();
                    const auto Parent = Card->GetParentWidget();
                    bool bHeadingPrecedesCard = false;
                    if (Parent)
                    {
                        auto* Children = Parent->GetChildren();
                        for (int32 Index = 1; Index < Children->Num(); ++Index)
                        {
                            if (Children->GetChildAt(Index) == Card)
                            {
                                bHeadingPrecedesCard = ContainsText(Children->GetChildAt(Index - 1), TEXT("Weapon Handling"));
                                break;
                            }
                        }
                    }
                    TestTrue(TEXT("Weapon Handling has a group heading immediately above its card"), bHeadingPrecedesCard);
                    TestFalse(TEXT("The card body has no duplicate heading"), ContainsText(Card, TEXT("Weapon Handling")));
                    for (const TCHAR* Label : {TEXT("Accuracy"), TEXT("Stability"),
                        TEXT("Reload Time:"), TEXT("Damage Drop Off"), TEXT("0"), TEXT("100.5m")})
                    {
                        TestTrue(FString::Printf(TEXT("The handling card contains %s"), Label), ContainsText(Card, Label));
                    }
                    const auto Reload = FindTag(Card, TEXT("InventoryHandlingReloadStat"));
                    if (TestTrue(TEXT("Weapon Handling shows reload as a stat"), Reload.IsValid()))
                    {
                        const auto Label = StaticCastSharedRef<STextBlock>(Reload->GetChildren()->GetChildAt(0));
                        const auto Line = Reload->GetChildren()->GetChildAt(1);
                        const auto Value = StaticCastSharedRef<STextBlock>(Line->GetChildren()->GetChildAt(0));
                        const auto Unit = StaticCastSharedRef<STextBlock>(Line->GetChildren()->GetChildAt(1));
                        const auto Tint = Label->GetColorAndOpacity().GetSpecifiedColor();
                        TestEqual(TEXT("Handling reload uses the theme text tint"),
                            Value->GetColorAndOpacity().GetSpecifiedColor(), Tint);
                        TestEqual(TEXT("Handling reload rounds to one decimal"), Value->GetText().ToString(),
                            FString(TEXT("1.7")));
                        TestEqual(TEXT("Handling reload shows seconds"), Unit->GetText().ToString(), FString(TEXT("s")));
                        TestTrue(TEXT("The unit is smaller and dimmer than the value"),
                            Unit->GetFont().Size < Value->GetFont().Size
                            && Unit->GetColorAndOpacity().GetSpecifiedColor().A < Tint.A);
                        TestTrue(TEXT("Handling reload shares a baseline with its seconds suffix"),
                            FMath::IsNearlyEqual(BaselineY(*Value), BaselineY(*Unit), .1));
                    }
                    CheckFalloffPlot(Card, true);
                    TestFalse(TEXT("The handling meters have no numeric score labels"),
                        ContainsText(Card, TEXT("73")) || ContainsText(Card, TEXT("100")));
                    const auto AccuracyMeter = FindTag(Card, TEXT("InventoryWeaponHandlingMeter"));
                    if (TestTrue(TEXT("The accuracy bar is rendered"), AccuracyMeter.IsValid()))
                    {
                        const auto& MeterGeometry = AccuracyMeter->GetPaintSpaceGeometry();
                        const double FillWidth = (MeterGeometry.GetLocalSize().X - 2.0) * .734;
                        const auto Start = MeterGeometry.LocalToAbsolute({1.0, 5.0});
                        const auto End = MeterGeometry.LocalToAbsolute({1.0 + FillWidth, 5.0});
                        bool bUsesFullPrecision = false;
                        for (int32 Index = 0; Index < Shell->GetInspectorStrokeCountForTest(); ++Index)
                        {
                            const auto Stroke = Shell->GetInspectorStrokeForTest(Index);
                            if (Stroke.Num() == 3 && Stroke[0].Equals(Start, .02) && Stroke[1].Equals(End, .02))
                            {
                                bUsesFullPrecision = true;
                                break;
                            }
                        }
                        TestTrue(TEXT("The accuracy bar uses the unrounded rating"), bUsesFullPrecision);
                    }
                }
                TestFalse(TEXT("The inspector has no separate falloff heading"),
                    ContainsText(Inspector.ToSharedRef(), TEXT("Damage Falloff")));
            }
            if (TestTrue(TEXT("The weapon inspector renders the Core Stats grid"), StatsGrid.IsValid())
                && TestEqual(TEXT("Core Stats uses two rows"), StatsGrid->GetChildren()->Num(), 2))
            {
                const auto Upper = StatsGrid->GetChildren()->GetChildAt(0);
                const auto Lower = StatsGrid->GetChildren()->GetChildAt(1);
                TestEqual(TEXT("The first row shows damage, fire rate and magazine"), Upper->GetChildren()->Num(), 3);
                if (TestEqual(TEXT("Only range and reload time occupy the second row"), Lower->GetChildren()->Num(), 2))
                {
                    const TCHAR* Labels[] = {TEXT("Optimal Range"), TEXT("Reload time")};
                    const TCHAR* Units[] = {TEXT("m"), TEXT("s")};
                    for (int32 Index = 0; Index < 2; ++Index)
                    {
                        const auto Cell = Lower->GetChildren()->GetChildAt(Index);
                        const auto Label = StaticCastSharedRef<STextBlock>(Cell->GetChildren()->GetChildAt(0));
                        const auto ValueLine = Cell->GetChildren()->GetChildAt(1);
                        const auto Value = StaticCastSharedRef<STextBlock>(ValueLine->GetChildren()->GetChildAt(0));
                        const auto Unit = StaticCastSharedRef<STextBlock>(ValueLine->GetChildren()->GetChildAt(1));
                        TestEqual(TEXT("The long label appears in its own cell"), Label->GetText().ToString(), FString(Labels[Index]));
                        TestTrue(TEXT("The full label fits at the rendered width"),
                            Label->GetPaintSpaceGeometry().GetLocalSize().X + .5 >= Label->GetDesiredSize().X);
                        TestEqual(TEXT("The stat retains its unit"), Unit->GetText().ToString(), FString(Units[Index]));
                        TestTrue(TEXT("The unit font is smaller than the value font"), Unit->GetFont().Size < Value->GetFont().Size);
                        TestTrue(FString::Printf(TEXT("%s shares a baseline with %s"), Labels[Index], Units[Index]),
                            FMath::IsNearlyEqual(BaselineY(*Value), BaselineY(*Unit), .1));
                        if (Index == 1)
                        {
                            TestEqual(TEXT("Reload time rounds to one decimal place"), Value->GetText().ToString(), FString(TEXT("1.7")));
                        }
                    }
                }
            }

            const int32 Width = int32(Size.X);
            if (TestTrue(TEXT("Capture the projected frame and its original tile bounds"),
                Flat.Num() == 4 && Lifted.Num() == 4 && Pixels.Num() == Width * int32(Size.Y)))
            {
                const auto NearLiftedBorder = [&](const FVector2D& Point)
                {
                    for (int32 Side = 0; Side < 4; ++Side)
                    {
                        const auto Nearest = FMath::ClosestPointOnSegment2D(Point, Lifted[Side], Lifted[(Side + 1) % 4]);
                        if (FVector2D::DistSquared(Nearest, Point) <= 16.0)
                        {
                            return true;
                        }
                    }
                    return false;
                };
                const auto RightEdgeTop = FMath::Lerp(Lifted[1], Lifted[2], .2);
                const auto RightEdgeBottom = FMath::Lerp(Lifted[1], Lifted[2], .8);
                int32 LiftedBorderPixels = 0;
                int32 RightEdgePixels = 0;
                int32 LeftBehindPixels = 0;
                for (int32 Y = 0; Y < int32(Size.Y); ++Y)
                {
                    for (int32 X = 0; X < Width; ++X)
                    {
                        const auto Color = Pixels[Y * Width + X];
                        if (Color.G <= Color.R + 8 || Color.B <= Color.R + 8)
                        {
                            continue;
                        }
                        const FVector2D Point(X + .5, Y + .5);
                        if (NearLiftedBorder(Point))
                        {
                            ++LiftedBorderPixels;
                            const auto RightEdge = FMath::ClosestPointOnSegment2D(Point, RightEdgeTop, RightEdgeBottom);
                            if (FVector2D::DistSquared(RightEdge, Point) <= 16.0)
                            {
                                ++RightEdgePixels;
                            }
                            continue;
                        }
                        for (int32 Side = 0; Side < 4; ++Side)
                        {
                            const auto Nearest = FMath::ClosestPointOnSegment2D(Point, Flat[Side], Flat[(Side + 1) % 4]);
                            if (FVector2D::DistSquared(Nearest, Point) <= 4.0)
                            {
                                ++LeftBehindPixels;
                                break;
                            }
                        }
                    }
                }
                TestTrue(TEXT("The selected tile carries its visible frame"), LiftedBorderPixels > 30);
                TestTrue(TEXT("The lifted rightmost tile keeps its right border in view"), RightEdgePixels > 15);
                TestEqual(TEXT("The flat grid leaves no frame pixels behind"), LeftBehindPixels, 0);
            }
            Tile->Theme = PreviousTheme;
            Tile->SetVisualState(1.f, 1.f);
        }
        else
        {
            AddError(TEXT("The weapon grid did not provide a focused tile for the border check."));
        }

        const auto LegacyGraph = std::make_shared<magritte::Graph>(*InspectableGraph);
        const auto RelayInspectorId = Weapons[1].Follow("inspector")->ObjectId();
        auto& LegacyInspector = LegacyGraph->objects.at(RelayInspectorId);
        auto LegacyDescription = std::make_shared<magritte::Description>(*LegacyInspector.description);
        for (auto& Field : LegacyDescription->children)
        {
            if (Field->id == RelayInspectorId + ":stats:section")
            {
                auto LegacyStats = std::make_shared<magritte::Description>(*Field);
                LegacyStats->properties["metadata:ciFalloff"] = magritte::Value("0:100,18:100,40:100,60:100");
                Field = LegacyStats;
            }
        }
        LegacyInspector.description = LegacyDescription;
        LegacyInspector.values.erase(RelayInspectorId + ":meters:section");
        LegacyInspector.values.erase(RelayInspectorId + ":falloff:section");
        auto& LargeStats = LegacyGraph->objects.at(RelayInspectorId + ":stats").values;
        LargeStats[RelayInspectorId + ":stats:1"] = magritte::Value("103000");
        LargeStats[RelayInspectorId + ":stats:2"] = magritte::Value("1250 RPM");
        LargeStats[RelayInspectorId + ":stats:3"] = magritte::Value("1000 rounds");
        const auto LegacySidearm = FCFMagritteBinding::Find(LegacyGraph, Weapons[1].ObjectId());

        const auto ClassifiedPack = Gear->Related("equippedGear", 6)[1];
        FString EquippedIdentifier;
        Shell->SetSlotPickerSource([&](const FCFMagritteBinding&)
        {
            FCIInventorySlotPicker Picker;
            Picker.Choices = {{TEXT("reserve"), FText::FromString(TEXT("Relay Sidearm")), false, LegacySidearm},
                {TEXT("equipped"), FText::FromString(TEXT("Pathfinder Carbine")), true, Weapons[2]},
                {TEXT("classified"), FText::FromString(TEXT("Classified Backpack")), false, ClassifiedPack}};
            Picker.Equip = [&](const FString& Identifier) { EquippedIdentifier = Identifier; return true; };
            return TOptional<FCIInventorySlotPicker>(MoveTemp(Picker));
        });
        const auto Press = [&](const FKey& Key)
        {
            return Widget->OnKeyDown(Geometry, FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0)).IsEventHandled();
        };
        TestEqual(TEXT("Weapon damage rounds to compact thousands"),
            CIInventoryRowData::FormatCompactNumber(12179.0).ToString(), FString(TEXT("12k")));
        TestEqual(TEXT("Armour uses compact thousands and preserves the plus sign"),
            CIInventoryRowData::FormatArmour(magritte::Value(std::string("+257800"))).ToString(),
            FString(TEXT("+258k")));
        TestEqual(TEXT("Weapon DPS rounds to the nearest thousand"),
            CIInventoryRowData::FormatCompactNumber(257800.0).ToString(), FString(TEXT("258k")));
        TestTrue(TEXT("Confirm opens a slot picker for the focused tile"), Press(EKeys::Enter));
        Widget->Tick(Geometry, .4, .2f);
        const auto PickerWidget = Shell->GetSlotPickerWidgetForTest();
        if (TestTrue(TEXT("The picker has a heading and three rows"),
            PickerWidget && PickerWidget->GetChildren()->Num() == 4))
        {
            auto* Children = PickerWidget->GetChildren();
            const auto EquippedRow = Children->GetChildAt(1);
            const auto FirstAlternative = Children->GetChildAt(2);
            const auto SecondAlternative = Children->GetChildAt(3);
            TestTrue(TEXT("The equipped item is first even when the source lists it second"),
                ContainsText(EquippedRow, TEXT("Pathfinder Carbine")));
            TestTrue(TEXT("Moving the equipped item preserves the alternatives' order"),
                ContainsText(FirstAlternative, TEXT("Relay Sidearm"))
                && ContainsText(SecondAlternative, TEXT("Classified Backpack")));
            const auto Stats = FindTag(FirstAlternative, TEXT("InventoryWeaponRowStats"));
            if (TestTrue(TEXT("The comparison row shows all three stats"), Stats && Stats->GetChildren()->Num() == 3))
            {
                const auto Details = Stats->GetParentWidget()->GetParentWidget();
                const auto Footer = Details->GetParentWidget();
                const auto& FooterGeometry = Footer->GetPaintSpaceGeometry();
                const auto& IndicatorsGeometry = Footer->GetChildren()->GetChildAt(1)->GetPaintSpaceGeometry();
                const double FooterRight = FooterGeometry.LocalToAbsolute(FooterGeometry.GetLocalSize()).X;
                const double IndicatorsRight = IndicatorsGeometry.LocalToAbsolute(IndicatorsGeometry.GetLocalSize()).X;
                TestTrue(TEXT("The comparison footer keeps its indicators within the card"),
                    IndicatorsRight <= FooterRight + .1);
                const float DetailsScale = Details->GetPaintSpaceGeometry().GetAccumulatedLayoutTransform().GetScale();
                const auto CenterX = [](const SWidget& Widget)
                {
                    const auto& Geometry = Widget.GetPaintSpaceGeometry();
                    return Geometry.LocalToAbsolute(Geometry.GetLocalSize() * .5).X;
                };
                const FString Displays[] = {TEXT("103k"), FText::AsNumber(1250).ToString(), FText::AsNumber(1000).ToString()};
                for (int32 Index = 0; Index < UE_ARRAY_COUNT(Displays); ++Index)
                {
                    const auto Column = Stats->GetChildren()->GetChildAt(Index);
                    if (Index > 0)
                    {
                        const auto Previous = Stats->GetChildren()->GetChildAt(Index - 1);
                        const double Pitch = CenterX(*Column) - CenterX(*Previous);
                        TestTrue(TEXT("The weapon stats use the tighter column spacing"),
                            FMath::IsNearlyEqual(Pitch, 72.0 * DetailsScale, .1));
                    }
                    const auto Label = FindTag(Column, TEXT("InventoryWeaponRowStatLabel"));
                    const auto Value = FindTag(Column, TEXT("InventoryWeaponRowStatValue"));
                    if (TestTrue(TEXT("Each stat shows a label, a large value and its comparison arrow"),
                        Label && Value && ContainsText(Column, Displays[Index]) && ContainsText(Column, TEXT("▲"))))
                    {
                        TestTrue(TEXT("Each value is centered beneath its label"),
                            FMath::IsNearlyEqual(CenterX(*Label), CenterX(*Value), .1));
                        const float ValueScale = Value->GetPaintSpaceGeometry().GetAccumulatedLayoutTransform().GetScale();
                        TestTrue(FString::Printf(TEXT("%s keeps its theme size (scale %.3f of %.3f)"),
                            *Displays[Index], ValueScale, DetailsScale),
                            DetailsScale > 0.f && FMath::IsNearlyEqual(ValueScale, DetailsScale, .001f));
                        if (Index == 1)
                        {
                            const auto Text = StaticCastSharedPtr<STextBlock>(Value);
                            const auto FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
                            TestTrue(TEXT("A compact value such as 12.5k fits alongside the comparison arrow"),
                                FontMeasure->Measure(TEXT("12.5k"), Text->GetFont()).X <= Text->GetDesiredSize().X);
                        }
                    }
                }
            }
            const auto Top = [](const SWidget& Row) { return Row.GetPaintSpaceGeometry().GetAbsolutePosition().Y; };
            const auto Height = [](const SWidget& Row)
            {
                const auto& RowGeometry = Row.GetPaintSpaceGeometry();
                return RowGeometry.GetLocalSize().Y * RowGeometry.GetAccumulatedLayoutTransform().GetScale();
            };
            const double NormalGap = Top(*SecondAlternative) - Top(*FirstAlternative) - Height(*FirstAlternative);
            const double EquippedGap = Top(*FirstAlternative) - Top(*EquippedRow) - Height(*EquippedRow);
            TestTrue(TEXT("The equipped row has the same gap as every other row"),
                NormalGap > 0.0 && FMath::IsNearlyEqual(EquippedGap, NormalGap, .1));
        }
        TestTrue(TEXT("Back cancels item picking"), Press(EKeys::BackSpace));
        TestEqual(TEXT("Closing the picker restores the equipped item's inspector"),
            Shell->GetInspectorLabelForTest().ToString(), FString(TEXT("Pathfinder Carbine")));
        TestTrue(TEXT("Cancelling leaves the equipped item alone"), EquippedIdentifier.IsEmpty());
        Press(EKeys::Enter);
        Press(EKeys::Down);
        Press(EKeys::Down);
        Widget->Tick(Geometry, .5, .2f);
        const auto PackWidget = Shell->GetInspectorWidgetForTest();
        const auto SetCard = PackWidget ? FindTag(PackWidget.ToSharedRef(), TEXT("InventoryClassifiedSet")) : nullptr;
        if (TestTrue(TEXT("The classified inspector renders a set card"), SetCard.IsValid()))
        {
            const auto CardParent = SetCard->GetParentWidget();
            const auto Content = CardParent ? CardParent->GetParentWidget() : nullptr;
            if (TestTrue(TEXT("The inspector has a summary and set heading above the card"),
                Content && Content->GetChildren()->Num() >= 3))
            {
                auto* Children = Content->GetChildren();
                TestTrue(TEXT("The item comment is first under the identity card"),
                    ContainsText(Children->GetChildAt(0), TEXT("A wearable piece of equipment.")));
                TestTrue(TEXT("The set name and card immediately follow the item comment"),
                    ContainsText(Children->GetChildAt(1), TEXT("Fixture Classified Set"))
                    && Children->GetChildAt(2) == CardParent);
            }
        }
        Press(EKeys::Up);
        TestEqual(TEXT("The inspector follows the highlighted weapon before equipping"),
            Shell->GetInspectorLabelForTest().ToString(), FString(TEXT("Relay Sidearm")));
        Widget->Tick(Geometry, .6, .2f);
        const auto SidearmInspector = Shell->GetInspectorWidgetForTest();
        const auto SidearmHandling = SidearmInspector
            ? FindTag(SidearmInspector.ToSharedRef(), TEXT("InventoryWeaponHandling")) : nullptr;
        if (TestTrue(TEXT("The legacy sidearm renders a handling card"), SidearmHandling.IsValid()))
        {
            const auto Card = SidearmHandling.ToSharedRef();
            TestTrue(TEXT("Plot falloff metadata alongside reload time"), ContainsText(Card, TEXT("60m"))
                && ContainsText(Card, TEXT("Damage Drop Off")) && ContainsText(Card, TEXT("Reload Time:")));
            CheckFalloffPlot(Card, false);
            TestFalse(TEXT("Weapons without handling meters do not invent their values"),
                ContainsText(Card, TEXT("Accuracy")) || ContainsText(Card, TEXT("Stability")));
        }
        Press(EKeys::Enter);
        TestEqual(TEXT("The picker equips the selected compatible item"), EquippedIdentifier, FString(TEXT("reserve")));

        Shell->SetSlotPickerSource([&](const FCFMagritteBinding&)
        {
            FCIInventorySlotPicker Picker;
            for (int32 Index = 0; Index < 8; ++Index)
            {
                Picker.Choices.Add({FString::FromInt(Index), FText::AsNumber(Index), Index == 0, Weapons[2]});
            }
            Picker.Equip = [&](const FString& Identifier) { EquippedIdentifier = Identifier; return true; };
            return TOptional<FCIInventorySlotPicker>(MoveTemp(Picker));
        });
        TestTrue(TEXT("Open the overflowing picker"), Press(EKeys::Enter));
        for (int32 Index = 0; Index < 7; ++Index)
        {
            Press(EKeys::Down);
            Widget->Tick(Geometry, .6 + Index * .2, .2f);
        }
        Press(EKeys::Enter);
        TestEqual(TEXT("Navigation reaches choices below the visible rows"), EquippedIdentifier, FString(TEXT("7")));
        Shell->SetSlotPickerSource({});
        Press(EKeys::E);
        Widget->Tick(Geometry, 2.1, .2f);
        TestEqual(TEXT("Resources opens the focused stack inspector"), Shell->GetInspectorLabelForTest().ToString(),
            FString(TEXT("Credits")));
        const auto Release = [&](const FKey& Key)
        {
            Widget->OnKeyUp(Geometry, FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0));
        };
        auto* ResourcesPanel = Shell->GetMainPanel()->GetActiveWidget();
        auto* ResourcesSlot = Cast<UNamedSlot>(ResourcesPanel);
        auto* ResourceGrid = Cast<UScrollBox>(ResourcesSlot ? ResourcesSlot->GetContent() : ResourcesPanel);
        if (TestNotNull(TEXT("Resources uses the shared scrolling grid"), ResourceGrid))
        {
            const auto RightStick = [&](float Axis)
            {
                return Widget->OnAnalogValueChanged(Geometry,
                    FAnalogInputEvent(EKeys::Gamepad_RightY, FModifierKeysState(), 0, false, 0, 0, Axis)).IsEventHandled();
            };
            TestTrue(TEXT("Resources handles right-stick scrolling"), RightStick(-1.f));
            Widget->Tick(Geometry, 2.12, .02f);
            RightStick(0.f);
            TestTrue(TEXT("Full right-stick deflection scrolls Resources at three times the original speed"),
                FMath::IsNearlyEqual(ResourceGrid->GetScrollOffset(), 38.4f, .1f));
            Press(EKeys::Gamepad_DPad_Up);
            Release(EKeys::Gamepad_DPad_Up);
            Widget->Tick(Geometry, 2.15, .2f);
            TestEqual(TEXT("Up at the first resource row reveals the top heading"), ResourceGrid->GetScrollOffset(), 0.f);
        }
        bool bRadialsOpen = false;
        bool bPlaced = false;
        bool bCleared = false;
        double RightWheelY = 0.0;
        FCIInventoryResourceActions RadialActions;
        RadialActions.SetRadialsOpen = [&](bool bOpen) { bRadialsOpen = bOpen; };
        RadialActions.UpdateRadials = [&](const FCIInventoryResourceRadialInput& Input) {
            bPlaced |= Input.bPlace && Input.DefinitionId == TEXT("Credits") && Input.Sticks[0].Y > .5;
            RightWheelY = Input.Sticks[1].Y;
            bCleared |= Input.bClear && RightWheelY > .5;
            return FCIInventoryResourceRadialAvailability{Input.Sticks[0].Y > .5, Input.Sticks[1].Y > .5};
        };
        Shell->SetResourceActions(MoveTemp(RadialActions));
        TestTrue(TEXT("F2 opens Radials on Resources"), Press(EKeys::F2) && bRadialsOpen);
        Press(EKeys::Enter);
        Widget->Tick(Geometry, 2.11, .02f);
        TestFalse(TEXT("Place is disabled until a wheel slot is targeted"), bPlaced);
        Widget->OnAnalogValueChanged(Geometry, FAnalogInputEvent(EKeys::Gamepad_LeftY, {}, 0, false, 0, 0, .8f));
        Widget->OnAnalogValueChanged(Geometry, FAnalogInputEvent(EKeys::Gamepad_RightY, {}, 0, false, 0, 0, .8f));
        Widget->Tick(Geometry, 2.12, .02f);
        Press(EKeys::Enter);
        Press(EKeys::Delete);
        Widget->Tick(Geometry, 2.13, .02f);
        TestTrue(TEXT("Place passes the selected resource and left stick to the wheel editor"), bPlaced);
        TestTrue(TEXT("Clear sends physical Right Stick Up to the upper wheel slot"), bCleared);
        Widget->OnAnalogValueChanged(Geometry, FAnalogInputEvent(EKeys::Gamepad_RightY, {}, 0, false, 0, 0, -.8f));
        Widget->Tick(Geometry, 2.14, .02f);
        TestTrue(TEXT("Physical Right Stick Down reaches the lower wheel slot"), RightWheelY < -.5);
        TestTrue(TEXT("Back closes Radials"), Press(EKeys::BackSpace) && !bRadialsOpen);
        TestFalse(TEXT("Radial placement does not open a quantity preview"), Shell->HasResourceInteraction());

        FGuid DropRequest;
        TArray<int32> Dropped;
        FCIInventoryResourceActions DropActions;
        DropActions.Read = [](const FString&) -> TOptional<FCIInventoryStackState> {
            return FCIInventoryStackState{240, true, false, true};
        };
        DropActions.Drop = [&](const FGuid& Request, const FString&, int32 Expected, int32 Quantity) {
            DropRequest = Request;
            Dropped.Add(Quantity);
            return Expected == 240;
        };
        DropActions.Poll = [&](const FGuid& Request) -> TOptional<FCIInventoryStackResult> {
            if (Request != DropRequest) { return {}; }
            // Leave the fixture in place after the whole-stack request so the selected amount can be tested.
            return FCIInventoryStackResult{Dropped.Last() == 240 ? FString() : FString(TEXT("dropped")), {}};
        };
        Shell->SetResourceActions(MoveTemp(DropActions));
        Press(EKeys::Delete);
        Widget->Tick(Geometry, 2.20, .4f);
        Release(EKeys::Delete);
        Widget->Tick(Geometry, 2.21, .7f);
        TestTrue(TEXT("Releasing early cancels a resource drop"), Dropped.IsEmpty());
        Press(EKeys::Gamepad_RightThumbstick);
        Widget->Tick(Geometry, 2.22, .9f);
        TestTrue(TEXT("A drop still requires a full one-second hold"), Dropped.IsEmpty());
        Widget->Tick(Geometry, 2.23, .15f);
        Release(EKeys::Gamepad_RightThumbstick);
        Widget->Tick(Geometry, 2.24, .4f);
        TestTrue(TEXT("A held R3 drops the entire focused stack exactly once"), Dropped == TArray<int32>{240});
        Press(EKeys::Enter);
        Press(EKeys::Down);
        Press(EKeys::Delete);
        Widget->Tick(Geometry, 2.25, 1.05f);
        Release(EKeys::Delete);
        Widget->Tick(Geometry, 2.26, .02f);
        TestTrue(TEXT("Drop in the quantity picker sends only the chosen amount"), Dropped == TArray<int32>{240, 239});
        TestFalse(TEXT("A confirmed partial drop closes the quantity picker"), Shell->HasResourceInteraction());
        Shell->SetResourceActions({});

        FGuid SplitRequest;
        int32 SplitCount = 0;
        FCIInventoryResourceActions Actions;
        Actions.Read = [](const FString&) -> TOptional<FCIInventoryStackState> {
            return FCIInventoryStackState{240, true, false};
        };
        Actions.Commit = [&](const FGuid& Request, const FString&, int32 Expected, int32 Count, bool bJoin) {
            SplitRequest = Request;
            SplitCount = Count;
            return Expected == 240 && !bJoin;
        };
        Actions.Poll = [&](const FGuid& Request) -> TOptional<FCIInventoryStackResult> {
            return Request == SplitRequest ? TOptional<FCIInventoryStackResult>(
                FCIInventoryStackResult{TEXT("split-result"), {}}) : TOptional<FCIInventoryStackResult>();
        };
        Shell->SetResourceActions(MoveTemp(Actions));
        TestTrue(TEXT("Select opens the projected quantity tile"), Press(EKeys::Enter));
        Widget->Tick(Geometry, 2.16, .12f);
        TestTrue(TEXT("A stack preview captures input"), Shell->HasResourceInteraction());
        Press(EKeys::S);
        Press(EKeys::F2);
        TestEqual(TEXT("A full stack cannot split and an incompatible stack cannot join"), SplitCount, 0);
        Press(EKeys::Down);
        Press(EKeys::S);
        TestEqual(TEXT("Split receives the adjusted quantity"), SplitCount, 239);
        Widget->Tick(Geometry, 2.16, .08f);
        TestEqual(TEXT("Following stacks make room while the split tile travels"),
            Shell->GetResourceReflowTileCountForTest(), 2);
        for (int32 Frame = 0; Frame < 4; ++Frame)
        {
            Widget->Tick(Geometry, 2.17 + Frame * .03, .08f);
        }
        TestFalse(TEXT("The split completes its projected landing"), Shell->HasResourceInteraction());

        FGuid JoinRequest;
        int32 JoinCount = 0;
        FCIInventoryResourceActions JoinActions;
        JoinActions.Read = [](const FString&) -> TOptional<FCIInventoryStackState> {
            return FCIInventoryStackState{240, false, true};
        };
        JoinActions.Commit = [&](const FGuid& Request, const FString&, int32 Expected, int32 Count, bool bJoin) {
            JoinRequest = Request;
            JoinCount = Count;
            return Expected == 240 && bJoin;
        };
        JoinActions.Poll = [&](const FGuid& Request) -> TOptional<FCIInventoryStackResult> {
            if (Request != JoinRequest) { return {}; }
            const FString Receiver = TEXT("inventory-fixture:inventory:resources:currencies:Tokens");
            return FCIInventoryStackResult{Receiver, {{Receiver, 34, JoinCount}}};
        };
        Shell->SetResourceActions(MoveTemp(JoinActions));
        Press(EKeys::Enter);
        Press(EKeys::Down);
        Press(EKeys::F2);
        Widget->Tick(Geometry, 2.20, .30f);
        TestEqual(TEXT("A partial join leaves the remaining source in place"), Shell->GetResourceReflowTileCountForTest(), 0);
        Widget->Tick(Geometry, 2.21, .45f);

        Press(EKeys::Enter);
        Press(EKeys::F2);
        Widget->Tick(Geometry, 2.22, .12f);
        TestEqual(TEXT("A full join closes the gap while the transfer tile is still moving"),
            Shell->GetResourceReflowTileCountForTest(), 2);
        Widget->Tick(Geometry, 2.23, .12f);
        TestTrue(TEXT("The receiver is fully selected as soon as the join card lands"),
            Shell->GetGridTileLiftForTest({1, 0}) > 10.0);
        Widget->Tick(Geometry, 2.24, .32f);
        TestFalse(TEXT("The full join completes its projected landing"), Shell->HasResourceInteraction());
        Press(EKeys::Right);
        Press(EKeys::Right);
        TestEqual(TEXT("Focus the last stack in the partial row"),
            Shell->GetInspectorLabelForTest().ToString(), FString(TEXT("Marks")));
        Press(EKeys::Enter);
        Press(EKeys::F2);
        Widget->Tick(Geometry, 2.25, .12f);
        TestEqual(TEXT("Removing the last stack animates the surviving tiles to their new widths"),
            Shell->GetResourceReflowTileCountForTest(), 2);
        Widget->Tick(Geometry, 2.26, .45f);
        Press(EKeys::Left);
        Press(EKeys::Left);
        Shell->SetResourceActions({});

        TestTrue(TEXT("L2 opens resource categories"), Press(EKeys::Gamepad_LeftTrigger));
        Release(EKeys::Gamepad_LeftTrigger);
        Widget->Tick(Geometry, 2.2, .2f);
        TestEqual(TEXT("Opening categories keeps the focused stack"), Shell->GetInspectorLabelForTest().ToString(),
            FString(TEXT("Credits")));
        Press(EKeys::Down);
        Widget->Tick(Geometry, 2.3, .2f);
        TestTrue(TEXT("L2 closes resource categories"), Press(EKeys::Gamepad_LeftTrigger));
        Release(EKeys::Gamepad_LeftTrigger);
        TestEqual(TEXT("Selecting Keys focuses the first key"), Shell->GetInspectorLabelForTest().ToString(),
            FString(TEXT("Depot Key")));
        Press(EKeys::Q);
        Widget->Tick(Geometry, 2.5, .2f);
        Press(EKeys::E);
        Widget->Tick(Geometry, 2.7, .2f);
        TestEqual(TEXT("Resources restores the selected stack after changing tabs"),
            Shell->GetInspectorLabelForTest().ToString(), FString(TEXT("Depot Key")));
        FCIInventoryResourceActions RefreshSplitActions;
        RefreshSplitActions.bPublishesAfterLanding = true;
        RefreshSplitActions.Read = [](const FString&) -> TOptional<FCIInventoryStackState> {
            return FCIInventoryStackState{2, true, false};
        };
        RefreshSplitActions.Commit = [](const FGuid&, const FString&, int32, int32, bool) { return true; };
        RefreshSplitActions.Poll = [](const FGuid&) -> TOptional<FCIInventoryStackResult> {
            // Stand in for the split stack with an existing fixture tile in the refreshed grid.
            return FCIInventoryStackResult{TEXT("inventory-fixture:inventory:resources:keys:RelayKey"), {}};
        };
        Shell->SetResourceActions(MoveTemp(RefreshSplitActions));
        Press(EKeys::Enter);
        Press(EKeys::Down);
        Press(EKeys::S);
        Widget->Tick(Geometry, 2.8, .08f);
        TestTrue(TEXT("The committed split is still animating"), Shell->HasResourceInteraction());
        Press(EKeys::Enter);
        TestFalse(TEXT("Select releases the committed split before the animation ends"), Shell->HasResourceInteraction());
        const auto GetActiveGrid = [](UCIInventoryShell* InShell)
        {
            auto* Panel = InShell->GetMainPanel()->GetActiveWidget();
            const auto* Slot = Cast<UNamedSlot>(Panel);
            return Cast<UScrollBox>(Slot ? Slot->GetContent() : Panel);
        };
        if (auto* BeforeRefresh = GetActiveGrid(Shell))
        {
            const float Scroll = FMath::Min(90.f, BeforeRefresh->GetScrollOffsetOfEnd());
            TestTrue(TEXT("The Resources grid is tall enough to scroll before the refresh"), Scroll > 0.f);
            BeforeRefresh->ScrollWidgetIntoView(nullptr);
            BeforeRefresh->SetScrollOffset(Scroll);
            TStrongObjectPtr<UCIInventoryView> Refreshed(
                Cast<UCIInventoryView>(FCIInventoryModel(*Inventory).AsView(Context)));
            if (TestNotNull(TEXT("Rebuild the Magritte inventory"), Refreshed.Get()))
            {
                const auto RefreshedRoot = Refreshed->TakeWidget();
                auto* RefreshedShell = Refreshed->GetInventoryShell();
                const auto RefreshedWidget = RefreshedShell->TakeWidget();
                RefreshedShell->GetMenu()->SelectItem(2);
                RefreshedShell->RestoreSavedSetsState(*Shell);
                FCIInventoryResourceActions FollowupActions;
                FollowupActions.Read = [](const FString&) -> TOptional<FCIInventoryStackState> {
                    return FCIInventoryStackState{1, false, true};
                };
                RefreshedShell->SetResourceActions(MoveTemp(FollowupActions));
                RefreshedWidget->Tick(Geometry, 2.9, .01f);
                TestEqual(TEXT("The refreshed selection is the split destination"),
                    RefreshedShell->GetInspectorLabelForTest().ToString(), FString(TEXT("Relay Key")));
                TestTrue(TEXT("The split destination is fully lifted on the first refreshed frame"),
                    RefreshedShell->GetGridTileLiftForTest(RefreshedShell->GetFocusedGridCellForTest()) > 10.0);
                TestTrue(TEXT("Select opens the committed stack on the first refreshed frame"),
                    RefreshedShell->HasResourceInteraction());
                auto* AfterRefresh = GetActiveGrid(RefreshedShell);
                if (TestNotNull(TEXT("The rebuilt Resources tab has a scrollable grid"), AfterRefresh))
                {
                    TestEqual(TEXT("Refreshing Resources preserves its viewport offset"),
                        AfterRefresh->GetScrollOffset(), Scroll);
                }
            }
        }
    }
    return true;
}

#endif
