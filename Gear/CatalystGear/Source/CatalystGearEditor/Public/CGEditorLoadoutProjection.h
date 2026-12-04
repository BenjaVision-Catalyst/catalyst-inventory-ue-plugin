#pragma once

#include "CoreMinimal.h"

#include <memory>
#include <string>

namespace magritte { struct Graph; }

namespace CGEditorLoadoutProjection
{
/** Apply an owned Gear choice to a private presentation snapshot. */
CATALYSTGEAREDITOR_API bool ApplyEquip(const std::shared_ptr<magritte::Graph>& Graph, const std::string& UserId,
    const FString& Slot, const FString& Item, const std::string& CachedChoice = {});
}
