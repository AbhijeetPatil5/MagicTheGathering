#include "Version.h"
#include "EntityId.h"
#include "ArenaAllocator.h"
#include "ComponentArray.h"
#include "ZoneIndex.h"

namespace mtg {
namespace core {

const char* Version::getVersionString() {
    // Just a quick compile test of the new memory model
    ArenaAllocator arena(1024);
    EntityId id = EntityId::create(1, 42);
    (void)id;

    // Quick compile test of the ECS structure
    struct DummyComponent { int value; };
    ComponentArray<DummyComponent> dummyStore;
    dummyStore.insert(id, { 100 });
    
    ZoneIndex zoneIndex;
    zoneIndex.addEntityToZone(1, id);

    return "1.0.0";
}

} // namespace core
} // namespace mtg
