#pragma once

#include "CCConnectTypes.h"
#include "Presentation/CFMagritteBinding.h"

class UCCSubsystem;

namespace CIInventoryProfile
{
inline constexpr uint16 CurrentUserOperation = 103;
inline constexpr uint16 OpenInventoryOperation = 112;
inline constexpr uint16 InventoryPageOperation = 113;
inline constexpr uint16 InspectorOperation = 114;

CATALYSTINVENTORY_API TOptional<FCFMagritteBinding> DecodePageReply(TConstArrayView<uint8> Body,
    std::shared_ptr<const magritte::Graph>& OutGraph);
/** Decode a local inventory preview for the supplied profile identity. */
CATALYSTINVENTORY_API TOptional<FCFMagritteBinding> DecodeUser(const FString& Json, const FString& UserId,
    std::shared_ptr<const magritte::Graph>* OutGraph = nullptr);
/** Decode a successful operation 103 reply, including the bounded ZLIB envelope. */
CATALYSTINVENTORY_API TOptional<FCFMagritteBinding> DecodeReply(TConstArrayView<uint8> Body, const FString& UserId,
    std::shared_ptr<const magritte::Graph>* OutGraph = nullptr);

/** Read the single User selected by the Gateway for an authorized current-profile request. */
CATALYSTINVENTORY_API TOptional<FCFMagritteBinding> DecodeCurrentUserReply(TConstArrayView<uint8> Body);

/** The host supplies the identity and generation of its already authenticated connection. */
CATALYSTINVENTORY_API FCCConnectRequestResult RequestUser(UCCSubsystem& Connect, FName Connection, UObject& Owner,
    UWorld* World, const FString& VerifiedUserId, uint64 AuthenticatedGeneration,
    TFunction<void(const FCCConnectReply&, TOptional<FCFMagritteBinding>)> OnReply);
}
