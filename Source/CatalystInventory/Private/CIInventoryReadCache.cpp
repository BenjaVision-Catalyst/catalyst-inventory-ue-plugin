#include "CIInventoryReadCache.h"

#include "Async/Async.h"
#include "CIInventoryProfile.h"
#include "Dom/JsonValue.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Serialization/JsonSerializer.h"
#include "Widgets/Notifications/SNotificationList.h"

namespace
{
FString ReadString(const FCFMagritteBinding& Row, const char* Id)
{
    for (const auto& Field : Row.Describe().children)
    {
        if (Field->id == Id)
        {
            const auto Value = Row.Read(*Field);
            if (const auto* String = std::get_if<std::string>(&Value.data))
            {
                return UTF8_TO_TCHAR(String->c_str());
            }
            break;
        }
    }
    return {};
}
}

bool FCIInventoryReadCache::Fetch(uint16 Operation, const TArray<FString>& Fields, FDecoded OnReply)
{
    TArray<TSharedPtr<FJsonValue>> Values;
    for (const auto& Field : Fields)
    {
        Values.Add(MakeShared<FJsonValueString>(Field));
    }
    FString Json;
    if (!FJsonSerializer::Serialize(Values, TJsonWriterFactory<>::Create(&Json)))
    {
        return false;
    }
    const FTCHARToUTF8 Bytes(*Json);
    return Request(Operation, MakeArrayView(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length()),
        [Weak = AsWeak(), OnReply = MoveTemp(OnReply)](TArray<uint8> Body) mutable
        {
            Async(EAsyncExecution::ThreadPool, [Weak, Body = MoveTemp(Body), OnReply = MoveTemp(OnReply)]() mutable
            {
                std::shared_ptr<const magritte::Graph> Graph;
                auto Page = CIInventoryProfile::DecodePageReply(Body, Graph);
                AsyncTask(ENamedThreads::GameThread,
                    [Weak, Page = MoveTemp(Page), Graph = MoveTemp(Graph), OnReply = MoveTemp(OnReply)]() mutable
                    {
                        if (const auto Cache = Weak.Pin())
                        {
                            OnReply(MoveTemp(Page), MoveTemp(Graph));
                        }
                    });
            });
        });
}

bool FCIInventoryReadCache::Load(const FString& Collection, bool bMore)
{
    auto& State = Collections.FindOrAdd(Collection);
    if (State.bLoading || (State.bLoaded && (!bMore || State.Next.IsEmpty()))
        || FPlatformTime::Seconds() < State.RetryAfter)
    {
        return false;
    }
    State.bLoading = true;
    if (!Fetch(CIInventoryProfile::InventoryPageOperation, {Collection, State.Next},
        [this, Collection, Epoch = ResourceEpoch, Generation = CollectionEpoch](TOptional<FCFMagritteBinding> Page, std::shared_ptr<const magritte::Graph> Graph)
        {
            if (Generation != CollectionEpoch) return;
            if (Collection == TEXT("resources") && Epoch != ResourceEpoch) return;
            auto& Result = Collections.FindChecked(Collection);
            Result.bLoading = false;
            if (!Page)
            {
                Result.RetryAfter = FPlatformTime::Seconds() + 5.;
                ReportReadError();
                return;
            }
            auto Rows = Page->Related("pageRows", MAX_int32);
            if (Collection == TEXT("resources"))
            {
                // An acknowledged split can also turn up beyond the current page cursor.
                TSet<FString> Loaded;
                for (const auto& Row : Result.Rows) Loaded.Add(ReadString(Row, "itemIdentifier"));
                Rows.RemoveAll([&](const auto& Row) { return Loaded.Contains(ReadString(Row, "itemIdentifier")); });
            }
            Result.Rows.Append(Rows);
            Result.Pages.Add({MoveTemp(Rows), MoveTemp(Graph)});
            Result.bLoaded = true;
            Result.Next = ReadString(*Page, "nextCursor");
            if (Result.Rows.Num() < ReloadTargets.FindRef(Collection) && !Result.Next.IsEmpty()
                && Load(Collection, true)) return;
            ReloadTargets.Remove(Collection);
            if (Collection == TEXT("resources"))
            {
                ResourcesChanged.Broadcast();
            }
        }))
    {
        State.bLoading = false;
        State.RetryAfter = FPlatformTime::Seconds() + 5.;
        ReportReadError();
        return false;
    }
    return true;
}

const TArray<FCFMagritteBinding>& FCIInventoryReadCache::Rows(const FString& Collection) const
{
    static const TArray<FCFMagritteBinding> Empty;
    const auto* State = Collections.Find(Collection);
    return State ? State->Rows : Empty;
}

bool FCIInventoryReadCache::HasMore(const FString& Collection) const
{
    const auto* State = Collections.Find(Collection);
    return !State || !State->bLoaded || !State->Next.IsEmpty();
}

bool FCIInventoryReadCache::HasLoaded(const FString& Collection) const
{
    const auto* State = Collections.Find(Collection);
    return State && State->bLoaded;
}

TOptional<FCFMagritteBinding> FCIInventoryReadCache::Inspect(const FString& Item)
{
    if (const auto* Page = Details.Find(Item))
    {
        DetailOrder.Remove(Item);
        DetailOrder.Add(Item);
        return Page->Rows[0];
    }
    if (Item.IsEmpty() || LoadingDetails.Num() >= 6 || LoadingDetails.Contains(Item)
        || FPlatformTime::Seconds() < DetailRetryAfter.FindRef(Item))
    {
        return {};
    }
    LoadingDetails.Add(Item);
    if (!Fetch(CIInventoryProfile::InspectorOperation, {Item},
        [this, Item](TOptional<FCFMagritteBinding> Page, std::shared_ptr<const magritte::Graph> Graph)
        {
            LoadingDetails.Remove(Item);
            auto Rows = Page ? Page->Related("pageRows", 1) : TArray<FCFMagritteBinding>{};
            if (Rows.IsEmpty() || ReadString(Rows[0], "itemIdentifier") != Item)
            {
                DetailRetryAfter.Add(Item, FPlatformTime::Seconds() + 5.);
                ReportReadError();
                return;
            }
            DetailRetryAfter.Remove(Item);
            constexpr int32 MaxCachedInspectors = 64;
            if (DetailOrder.Num() == MaxCachedInspectors)
            {
                Details.Remove(DetailOrder[0]);
                DetailOrder.RemoveAt(0);
            }
            DetailOrder.Add(Item);
            Details.Add(Item, {MoveTemp(Rows), MoveTemp(Graph)});
        }))
    {
        LoadingDetails.Remove(Item);
        DetailRetryAfter.Add(Item, FPlatformTime::Seconds() + 5.);
        ReportReadError();
    }
    return {};
}

std::shared_ptr<const magritte::Graph> FCIInventoryReadCache::FindItemGraph(const FString& Collection, const FString& Item) const
{
    const auto* State = Collections.Find(Collection);
    if (!State)
    {
        return {};
    }
    for (const auto& Page : State->Pages)
    {
        if (Page.Rows.ContainsByPredicate([&Item](const auto& Row) { return ReadString(Row, "itemIdentifier") == Item; }))
        {
            const auto* Detail = Details.Find(Item);
            return Detail ? Detail->Graph : Page.Graph;
        }
    }
    return {};
}

void FCIInventoryReadCache::RefreshLoadedCollections()
{
    // Keep the page depth across transfers, including a second move while a reload is in flight.
    ++CollectionEpoch;
    for (const auto& Pair : Collections)
    {
        auto& Target = ReloadTargets.FindOrAdd(Pair.Key);
        Target = FMath::Max(Target, Pair.Value.Rows.Num());
    }
    Collections.Reset();
    Details.Reset();
    DetailOrder.Reset();
    TArray<FString> Keys;
    ReloadTargets.GetKeys(Keys);
    for (const auto& Key : Keys) Load(Key);
}

void FCIInventoryReadCache::ReloadResources()
{
    ++ResourceEpoch;
    Collections.Remove(TEXT("resources"));
    Load(TEXT("resources"));
}

void FCIInventoryReadCache::ApplyResourceEdit(const FString& Source, int32 Remaining,
    TConstArrayView<FCIInventoryStackTransfer> Changes, bool bNotify)
{
    auto* Collection = Collections.Find(TEXT("resources"));
    if (!Collection || Changes.IsEmpty()) return;
    TMap<FString, int32> Counts;
    Counts.Add(Source, Remaining);
    for (const auto& Change : Changes)
        Counts.Add(Change.Destination, Change.PreviousCount + Change.Moved);

    // Keep the old bindings immutable until the transaction animation has landed.
    Collection->Rows.Reset();
    for (auto& Page : Collection->Pages)
    {
        if (Page.Rows.ContainsByPredicate([&](const auto& Row) {
                return Counts.Contains(ReadString(Row, "itemIdentifier"));
            }))
        {
            auto Graph = std::make_shared<magritte::Graph>(*Page.Graph);
            TArray<std::string> Ids;
            for (const auto& Row : Page.Rows)
            {
                const FString Key = ReadString(Row, "itemIdentifier");
                const auto& Id = Row.ObjectId();
                const auto* Count = Counts.Find(Key);
                if (Count && *Count == 0)
                {
                    Graph->objects.erase(Id);
                    continue;
                }
                Ids.Add(Id);
                auto& Record = Graph->objects.at(Id);
                if (Count) Record.values["count"] = magritte::Value(std::int64_t(*Count));
                if (Source == Key && Changes[0].PreviousCount == 0)
                {
                    const std::string NewKey(TCHAR_TO_UTF8(*Changes[0].Destination));
                    auto Split = Record;
                    Split.id = Id.substr(0, Id.size() - FTCHARToUTF8(*Key).Length()) + NewKey;
                    Split.values["itemIdentifier"] = magritte::Value(NewKey);
                    Split.values["count"] = magritte::Value(std::int64_t(Changes[0].Moved));
                    Ids.Add(Split.id);
                    Graph->objects.insert_or_assign(Ids.Last(), MoveTemp(Split));
                }
            }
            Page.Graph = Graph;
            Page.Rows.Reset();
            for (const auto& Id : Ids)
                if (auto Row = FCFMagritteBinding::Find(Graph, Id)) Page.Rows.Add(*Row);
        }
        Collection->Rows.Append(Page.Rows);
    }
    if (bNotify) ResourcesChanged.Broadcast();
}

void FCIInventoryReadCache::AddResources(magritte::Graph& Graph, const std::string& ResourcesId) const
{
    if (const auto* Collection = Collections.Find(TEXT("resources")))
    {
        auto& Resources = Graph.objects.at(ResourcesId);
        const std::string Prefix = ResourcesId + ':';
        std::map<std::string, magritte::Value::Array> Groups;
        for (const auto& Page : Collection->Pages)
        {
            for (const auto& Row : Page.Rows)
            {
                const auto& Id = Row.ObjectId();
                if (!Id.starts_with(Prefix))
                {
                    continue;
                }
                const auto Category = Id.substr(Prefix.size(), Id.find(':', Prefix.size()) - Prefix.size());
                if (!Resources.values.contains(Category))
                {
                    continue;
                }
                auto Record = Page.Graph->objects.at(Id);
                Record.description = Graph.descriptions.at("resourceStack");
                Graph.objects.insert_or_assign(Id, MoveTemp(Record));
                Groups[Category].emplace_back(magritte::Value::Reference{Id});
            }
        }
        for (auto& [Category, Entries] : Groups)
        {
            Resources.values[Category] = magritte::Value(MoveTemp(Entries));
        }
    }
}

void FCIInventoryReadCache::ReportReadError() const
{
    FSlateNotificationManager::Get().AddNotification(FNotificationInfo(
        NSLOCTEXT("Inventory", "ReadPageFailed", "Inventory could not load this data. Try again shortly.")));
}
