#pragma once

#include "core/interfaces/IWorldLayer.h"
#include "core/types/Vec2.h"

namespace neuro {
class AgentLayer;
class ObjectLayer;
}

namespace neuro::routes::protagonist {

// Keeps carried objects physically attached to their carrier group. Heavy
// objects require their full carrier team to stay together; if the team
// breaks apart or loses a required carrier, the object is dropped instead of
// being magically transported by one protagonist.
class CollectiveCarriageLayer final : public IWorldLayer {
public:
    static constexpr const char* kName = "collective_carriage";
    static constexpr float kBreakRadius = 3.0f;

    const char* layerName() const override { return kName; }
    void onAttach(IWorld& world) override;
    void tick(IWorld& world, float dt) override;
    int tickOrder() const override { return 150; }

private:
    AgentLayer* agents_ = nullptr;
    ObjectLayer* objects_ = nullptr;
    float break_radius_{kBreakRadius};
};

}  // namespace neuro::routes::protagonist
