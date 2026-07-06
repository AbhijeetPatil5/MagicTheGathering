#pragma once
#include <cstdint>

namespace mtg {
namespace core {

struct EntityId {
    uint64_t value;

    // High 32 bits = generation, Low 32 bits = slot index
    static constexpr uint64_t INDEX_MASK = 0xFFFFFFFF;
    static constexpr uint64_t GENERATION_SHIFT = 32;

    constexpr uint32_t getIndex() const {
        return static_cast<uint32_t>(value & INDEX_MASK);
    }

    constexpr uint32_t getGeneration() const {
        return static_cast<uint32_t>(value >> GENERATION_SHIFT);
    }

    static constexpr EntityId create(uint32_t generation, uint32_t index) {
        return { (static_cast<uint64_t>(generation) << GENERATION_SHIFT) | index };
    }

    constexpr bool operator==(const EntityId& other) const {
        return value == other.value;
    }

    constexpr bool operator!=(const EntityId& other) const {
        return value != other.value;
    }
};

} // namespace core
} // namespace mtg
