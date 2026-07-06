#pragma once
#include <cstdint>
#include <vector>
#include <algorithm>
#include "EntityId.h"

namespace mtg {
namespace core {

using ZoneKey = uint32_t;

class ZoneIndex {
private:
    struct ZoneEntry {
        ZoneKey zone;
        std::vector<EntityId> entities;
    };
    std::vector<ZoneEntry> zones;

public:
    // Adds an entity to the specified zone if it isn't already there.
    void addEntityToZone(ZoneKey zone, EntityId entity) {
        for (auto& z : zones) {
            if (z.zone == zone) {
                if (std::find(z.entities.begin(), z.entities.end(), entity) == z.entities.end()) {
                    z.entities.push_back(entity);
                }
                return;
            }
        }
        zones.push_back({zone, {entity}});
    }

    // Removes an entity from the specified zone.
    void removeEntityFromZone(ZoneKey zone, EntityId entity) {
        for (auto& z : zones) {
            if (z.zone == zone) {
                auto it = std::find(z.entities.begin(), z.entities.end(), entity);
                if (it != z.entities.end()) {
                    z.entities.erase(it);
                }
                return;
            }
        }
    }

    // Retrieves all entities in the specified zone.
    const std::vector<EntityId>& getEntitiesInZone(ZoneKey zone) const {
        static const std::vector<EntityId> empty;
        for (const auto& z : zones) {
            if (z.zone == zone) {
                return z.entities;
            }
        }
        return empty;
    }
    
    // Clear all zones (e.g. on match reset)
    void reset() {
        zones.clear();
    }
};

} // namespace core
} // namespace mtg
