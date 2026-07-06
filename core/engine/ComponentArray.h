#pragma once
#include <cstdint>
#include <cstddef>
#include <cassert>
#include "EntityId.h"

namespace mtg {
namespace core {

template<typename T, size_t MAX_ENTITIES = 2048>
class ComponentArray {
private:
    T components[MAX_ENTITIES];
    bool active[MAX_ENTITIES];

public:
    ComponentArray() {
        for (size_t i = 0; i < MAX_ENTITIES; ++i) {
            active[i] = false;
        }
    }

    void insert(EntityId entity, const T& component) {
        uint32_t index = entity.getIndex();
        assert(index < MAX_ENTITIES && "Entity index out of bounds");
        components[index] = component;
        active[index] = true;
    }

    void remove(EntityId entity) {
        uint32_t index = entity.getIndex();
        assert(index < MAX_ENTITIES && "Entity index out of bounds");
        active[index] = false;
    }

    T& get(EntityId entity) {
        uint32_t index = entity.getIndex();
        assert(index < MAX_ENTITIES && active[index] && "Component does not exist for entity");
        return components[index];
    }

    const T& get(EntityId entity) const {
        uint32_t index = entity.getIndex();
        assert(index < MAX_ENTITIES && active[index] && "Component does not exist for entity");
        return components[index];
    }

    bool has(EntityId entity) const {
        uint32_t index = entity.getIndex();
        return index < MAX_ENTITIES && active[index];
    }
};

} // namespace core
} // namespace mtg
