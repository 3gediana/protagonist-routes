#include "perception/SharedCarriagePerception.h"

#include "core/agent/Agent.h"
#include "core/interfaces/IAgent.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/object/ObjectLayer.h"

namespace neuro::routes::protagonist {

void SharedCarriagePerception::sense(const IAgent& agent, const IWorld& world, std::span<float> out) const {
    if (out.size() < kDim) return;
    std::fill(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(kDim), 0.0f);
    const auto* concrete = dynamic_cast<const Agent*>(&agent);
    if (concrete == nullptr || !concrete->isCarrying()) return;
    const auto* objects = world.getLayer<ObjectLayer>();
    if (objects == nullptr) return;
    const auto* carried = objects->findById(concrete->carriedObject());
    if (carried != nullptr && (carried->heavy || carried->carriers_required > 1)) {
        out[0] = 1.0f;
    }
}

}  // namespace neuro::routes::protagonist
