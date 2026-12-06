#include "capability/JuvenileForageSeekCapability.h"

#include "core/agent/Agent.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/ResourceLayer.h"

#include <algorithm>
#include <cmath>

namespace neuro::routes::protagonist {

JuvenileForageSeekCapability::JuvenileForageSeekCapability(float sense_radius,
                                                           float stop_distance,
                                                           float seek_speed,
                                                           float cost)
    : sense_radius_(sense_radius),
      stop_distance_(stop_distance),
      seek_speed_(seek_speed),
      cost_(cost) {}

void JuvenileForageSeekCapability::apply(neuro::IAgent& agent, neuro::IWorld& world, std::span<const float> /*outputs*/, float dt) {
    auto* concrete = dynamic_cast<neuro::Agent*>(&agent);
    if (concrete == nullptr || !concrete->alive()) return;
    if (concrete->lifecycleStage() != neuro::Agent::LifecycleStage::Juvenile) return;

    const auto* resources = world.getLayer<neuro::ResourceLayer>();
    if (resources == nullptr) return;

    const auto nearest = resources->nearestAvailableMatching(agent.position(), [concrete](neuro::ResourceKind kind) {
        return concrete->eatEfficiencyOf(kind) > 0.0f;
    });
    if (!nearest.has_value() || nearest->distance > sense_radius_ || nearest->distance <= stop_distance_) return;

    const float step = std::min(seek_speed_ * dt, nearest->distance - stop_distance_);
    if (step <= 0.0f) return;

    const neuro::Vec2 self_pos = agent.position();
    const neuro::Vec2 delta = nearest->position - self_pos;
    const neuro::Vec2 next = self_pos + (delta / nearest->distance) * step;
    const neuro::Vec2 size = world.size();
    neuro::Vec2 clamped{std::clamp(next.x, 0.0f, size.x), std::clamp(next.y, 0.0f, size.y)};
    concrete->setPosition(clamped);
    if (dt > 0.0f) {
        concrete->setVelocity(concrete->velocity() + (clamped - self_pos) / dt);
    }
    concrete->setEnergy(concrete->energy() - cost_ * dt);
}

}  // namespace neuro::routes::protagonist
