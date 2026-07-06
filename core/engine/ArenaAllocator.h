#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include <new>
#include <utility>

namespace mtg {
namespace core {

class ArenaAllocator {
private:
    std::vector<uint8_t> buffer;
    size_t offset;

public:
    explicit ArenaAllocator(size_t capacity) : buffer(capacity), offset(0) {}

    // Bump allocate raw memory
    void* allocate(size_t size, size_t alignment = alignof(std::max_align_t)) {
        // Calculate the alignment adjustment
        size_t adjustment = alignment - (reinterpret_cast<uintptr_t>(buffer.data() + offset) % alignment);
        if (adjustment == alignment) {
            adjustment = 0;
        }

        if (offset + adjustment + size > buffer.size()) {
            return nullptr; // Out of memory in this arena
        }

        offset += adjustment;
        void* ptr = buffer.data() + offset;
        offset += size;
        return ptr;
    }

    // Allocate and construct an object
    template<typename T, typename... Args>
    T* allocateObject(Args&&... args) {
        void* mem = allocate(sizeof(T), alignof(T));
        if (!mem) return nullptr;
        return new (mem) T(std::forward<Args>(args)...);
    }

    // Reset the bump pointer (does not call destructors, expected for POD ECS)
    void reset() {
        offset = 0;
    }

    size_t getCapacity() const { return buffer.size(); }
    size_t getUsed() const { return offset; }
};

} // namespace core
} // namespace mtg
