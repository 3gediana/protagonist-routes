#include "world/EdgeExposureLayer.h"

#include "core/agent/Agent.h"
#include "core/events/EventBus.h"
#include "core/events/EventPayloads.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/AgentLayer.h"

#include <algorithm>

namespace neuro::routes::protagonist {

void EdgeExposureLayer::onAttach(IWorld& world) {
    (void)world;
}

void EdgeExposureLayer::tick(IWorld& world, float dt) {
    if (dt <= 0.0f || coeffs_.margin <= 0.0f || coeffs_.energy_drain_per_second <= 0.0f) return;
    auto* agent_layer = world.getLayer<AgentLayer>();
    if (agent_layer == nullptr) return;
    const Vec2 size = world.size();
    for (auto* agent : agent_layer->agents()) {
        if (agent == nullptr || !agent->alive()) continue;
        const Vec2 pos = agent->position();
        const float edge_dist = std::min(std::min(pos.x, size.x - pos.x),
                                         std::min(pos.y, size.y - pos.y));
        if (edge_dist >= coeffs_.margin) continue;
        const float linear = 1.0f - std::max(0.0f, edge_dist) / coeffs_.margin;
        const float exposure = linear * linear;
        const float drain = coeffs_.energy_drain_per_second * exposure * dt;
        if (drain >= agent->energy()) {
            agent->killWithCause(Agent::DeathCause::Starvation);
            world.eventBus().publish(events::Event{events::EventType::AgentDied,
                                                   events::AgentDied{agent->id(), "edge_exposure"},
                                                   world.currentTick(),
                                                   world.currentTimeSeconds()});
        } else {
            agent->setEnergy(agent->energy() - drain);
        }
    }
}

}  // namespace neuro::routes::protagonist
