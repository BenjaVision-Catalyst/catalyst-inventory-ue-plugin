#include "CIInventoryProfile.h"

#include "Misc/Compression.h"
#include "SubSystem/CCSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogCIInventoryProfile, Log, All);

namespace
{
constexpr int32 MaximumGraphBytes = 8 * 1024 * 1024;
constexpr int32 MaximumReplyBytes = MaximumGraphBytes;
constexpr int32 MaximumPreviewGraphBytes = 512 * 1024;
constexpr int32 ZlibHeaderBytes = 8;

// Each description's properties and tagged values generate several parser events.
// Keep the byte, depth, graph node and traversal limits in force for network data.
constexpr magritte::Limits GatewayGraphLimits{.bytes = MaximumGraphBytes, .items = 1024 * 1024};
constexpr magritte::Limits PreviewGraphLimits{.bytes = MaximumPreviewGraphBytes};

TOptional<FCFMagritteBinding> DecodeUserUtf8(const std::string& Json, const FString* UserId, magritte::Limits Limits,
    std::shared_ptr<const magritte::Graph>* OutGraph = nullptr, bool bPage = false)
{
    if (UserId && UserId->IsEmpty())
    {
        return {};
    }
    try
    {
        auto Graph = std::make_shared<magritte::Graph>(magritte::Graph::decode(Json, Limits));
        if (bPage)
        {
            auto Page = Graph->root == "inventoryPage" ? FCFMagritteBinding::Find(Graph, "inventoryPage")
                                                         : TOptional<FCFMagritteBinding>();
            if (Page && OutGraph)
            {
                *OutGraph = MoveTemp(Graph);
            }
            return Page;
        }
        if (Graph->root != "user")
        {
            return {};
        }

        std::string ObjectId;
        if (UserId)
        {
            ObjectId = TCHAR_TO_UTF8(**UserId);
        }
        else
        {
            for (const auto& [Id, Object] : Graph->objects)
            {
                if (Object.description && Object.description->id == Graph->root)
                {
                    if (!ObjectId.empty())
                    {
                        return {};
                    }
                    ObjectId = Id;
                }
            }
        }
        const auto User = FCFMagritteBinding::Find(Graph, ObjectId);
        if (!User || User->Describe().id != Graph->root)
        {
            return {};
        }
        const auto Profile = User->Follow("profile");
        if (!Profile || !Profile->Follow("inventory"))
        {
            return {};
        }
        if (OutGraph)
        {
            *OutGraph = MoveTemp(Graph);
        }
        return User;
    }
    catch (const magritte::Error& Error)
    {
        UE_LOG(LogCIInventoryProfile, Warning, TEXT("Could not decode Inventory profile (%llu bytes): %hs"),
            static_cast<unsigned long long>(Json.size()), Error.what());
        return {};
    }
}
}

TOptional<FCFMagritteBinding> CIInventoryProfile::DecodeUser(const FString& Json, const FString& UserId,
    std::shared_ptr<const magritte::Graph>* OutGraph)
{
    const auto Utf8 = StringCast<UTF8CHAR>(*Json, Json.Len());
    return DecodeUserUtf8(std::string(reinterpret_cast<const char*>(Utf8.Get()), Utf8.Length()), &UserId, PreviewGraphLimits, OutGraph);
}

namespace
{
TOptional<FCFMagritteBinding> DecodeProfileReply(TConstArrayView<uint8> Body, const FString* UserId,
    std::shared_ptr<const magritte::Graph>* OutGraph = nullptr, bool bPage = false)
{
    if (Body.IsEmpty() || Body.Num() > MaximumReplyBytes)
    {
        return {};
    }

    if (Body.Num() < 4 || FMemory::Memcmp(Body.GetData(), "ZLIB", 4) != 0)
    {
        return DecodeUserUtf8(std::string(reinterpret_cast<const char*>(Body.GetData()), Body.Num()), UserId, GatewayGraphLimits, OutGraph, bPage);
    }
    if (Body.Num() <= ZlibHeaderBytes)
    {
        return {};
    }

    const uint32 UncompressedSize = uint32(Body[4]) | (uint32(Body[5]) << 8)
        | (uint32(Body[6]) << 16) | (uint32(Body[7]) << 24);
    if (UncompressedSize == 0 || UncompressedSize > MaximumGraphBytes)
    {
        return {};
    }

    std::string Json(UncompressedSize, '\0');
    if (!FCompression::UncompressMemory(NAME_Zlib, Json.data(), UncompressedSize,
        Body.GetData() + ZlibHeaderBytes, Body.Num() - ZlibHeaderBytes))
    {
        return {};
    }
    return DecodeUserUtf8(Json, UserId, GatewayGraphLimits, OutGraph, bPage);
}

}

TOptional<FCFMagritteBinding> CIInventoryProfile::DecodeReply(TConstArrayView<uint8> Body, const FString& UserId,
    std::shared_ptr<const magritte::Graph>* OutGraph)
{
    return DecodeProfileReply(Body, &UserId, OutGraph);
}

TOptional<FCFMagritteBinding> CIInventoryProfile::DecodePageReply(TConstArrayView<uint8> Body,
    std::shared_ptr<const magritte::Graph>& OutGraph)
{
    return DecodeProfileReply(Body, nullptr, &OutGraph, true);
}

TOptional<FCFMagritteBinding> CIInventoryProfile::DecodeCurrentUserReply(TConstArrayView<uint8> Body)
{
    return DecodeProfileReply(Body, nullptr);
}

FCCConnectRequestResult CIInventoryProfile::RequestUser(UCCSubsystem& Connect, FName Connection, UObject& Owner,
    UWorld* World, const FString& VerifiedUserId, uint64 AuthenticatedGeneration,
    TFunction<void(const FCCConnectReply&, TOptional<FCFMagritteBinding>)> OnReply)
{
    if (VerifiedUserId.IsEmpty() || AuthenticatedGeneration == 0 || !OnReply)
    {
        return {ECCConnectResult::InvalidArgument};
    }

    return Connect.TryRequest(Connection, &Owner, World, CurrentUserOperation, {},
        FCCConnectReplyCallback::CreateLambda(
            [VerifiedUserId, AuthenticatedGeneration, OnReply = MoveTemp(OnReply)](const FCCConnectReply& Reply)
            {
                TOptional<FCFMagritteBinding> User;
                if (Reply.Status == 0 && Reply.Operation == CurrentUserOperation && Reply.Generation == AuthenticatedGeneration)
                {
                    User = DecodeReply(Reply.Body, VerifiedUserId);
                }
                OnReply(Reply, MoveTemp(User));
            }), 10.0, AuthenticatedGeneration);
}
