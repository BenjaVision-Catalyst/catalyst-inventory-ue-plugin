#pragma once

#include "Presentation/CFMagritteBinding.h"
#include "CIInventoryResourceActions.h"

/** A cache owned by one verified Inventory session. The host supplies the authenticated request path. */
class CATALYSTINVENTORY_API FCIInventoryReadCache : public TSharedFromThis<FCIInventoryReadCache>
{
public:
    using FReply = TFunction<void(TArray<uint8>)>;
    using FRequest = TFunction<bool(uint16, TConstArrayView<uint8>, FReply)>;

    explicit FCIInventoryReadCache(FRequest InRequest) : Request(MoveTemp(InRequest)) {}

    bool Load(const FString& Collection, bool bMore = false);
    const TArray<FCFMagritteBinding>& Rows(const FString& Collection) const;
    bool HasMore(const FString& Collection) const;
    bool HasLoaded(const FString& Collection) const;
    TOptional<FCFMagritteBinding> Inspect(const FString& Item);
    std::shared_ptr<const magritte::Graph> FindItemGraph(const FString& Collection, const FString& Item) const;
    void AddResources(magritte::Graph& Graph, const std::string& ResourcesId) const;
    void ReloadResources();
    void RefreshLoadedCollections();
    void ApplyResourceEdit(const FString& Source, int32 Remaining, TConstArrayView<FCIInventoryStackTransfer> Changes, bool bNotify);
    FSimpleMulticastDelegate& OnResourcesChanged() { return ResourcesChanged; }

private:
    struct FPage
    {
        TArray<FCFMagritteBinding> Rows;
        std::shared_ptr<const magritte::Graph> Graph;
    };

    struct FCollection
    {
        TArray<FPage> Pages;
        TArray<FCFMagritteBinding> Rows;
        FString Next;
        bool bLoaded = false;
        bool bLoading = false;
        double RetryAfter = 0.;
    };

    using FDecoded = TFunction<void(TOptional<FCFMagritteBinding>, std::shared_ptr<const magritte::Graph>)>;
    bool Fetch(uint16 Operation, const TArray<FString>& Fields, FDecoded OnReply);
    void ReportReadError() const;

    FRequest Request;
    TMap<FString, FCollection> Collections;
    TMap<FString, FPage> Details;
    TArray<FString> DetailOrder;
    TSet<FString> LoadingDetails;
    TMap<FString, double> DetailRetryAfter;
    TMap<FString, int32> ReloadTargets;
    uint64 CollectionEpoch = 0;
    uint64 ResourceEpoch = 0;
    FSimpleMulticastDelegate ResourcesChanged;
};
