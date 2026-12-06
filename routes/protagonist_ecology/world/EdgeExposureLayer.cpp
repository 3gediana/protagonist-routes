#include "world/EdgeExposureLayer.h"

#include "core/agent/Agent.h"
#include "core/events/EventBus.h"
#include "core/events/EventPayloads.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/AgentLayer.h"
#include "core/world/layers/terrain/TerrainLayer.h"

#include <algorithm>
#include <cmath>

namespace neuro::routes::protagonist {

void EdgeExposureLayer::onAttach(IWorld& world) {
    (void)world;
}

void EdgeExposureLayer::tick(IWorld& world, float dt) {
    if (dt <= 0.0f || coeffs_.margin <= 0.0f
        || (coeffs_.energy_drain_per_second <= 0.0f && coeffs_.inward_push_per_second <= 0.0f)) return;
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
        if (coeffs_.energy_drain_per_second > 0.0f) {
            const float drain = coeffs_.energy_drain_per_second * exposure * dt;
            if (drain >= agent->energy()) {
                agent->killWithCause(Agent::DeathCause::Starvation);
                world.eventBus().publish(events::Event{events::EventType::AgentDied,
                                                       events::AgentDied{agent->id(), "edge_exposure"},
                                                       world.currentTick(),
                                                       world.currentTimeSeconds()});
                continue;
            }
            agent->setEnergy(agent->energy() - drain);
        }
        if ((coeffs_.push_predators || !agent->isPredator())
            && std::isfinite(coeffs_.inward_push_per_second) && coeffs_.inward_push_per_second > 0.0f) {
            Vec2 push{0.0f, 0.0f};
            const auto side_exposure = [&](float dist) {
                const float side_linear = 1.0f - std::max(0.0f, dist) / coeffs_.margin;
                return side_linear;
            };
            if (pos.x < coeffs_.margin) push.x += side_exposure(pos.x);
            if (size.x - pos.x < coeffs_.margin) push.x -= side_exposure(size.x - pos.x);
            if (pos.y < coeffs_.margin) push.y += side_exposure(pos.y);
            if (size.y - pos.y < coeffs_.margin) push.y -= side_exposure(size.y - pos.y);
            Vec2 shifted = pos + push * (coeffs_.inward_push_per_second * dt);
            shifted.x = std::clamp(shifted.x, 0.0f, size.x);
            shifted.y = std::clamp(shifted.y, 0.0f, size.y);
            agent->setPosition(shifted);
            // Keep cave occupancy consistent with the pushed position:
            // social perception and predator targeting read the cached flag
            // before the next movement capability refreshes it.
            if (auto* concrete = dynamic_cast<Agent*>(agent); concrete != nullptr) {
                if (const auto* terrain = world.getLayer<TerrainLayer>(); terrain != nullptr) {
                    concrete->setInCave(!concrete->isAerial() && terrain->inCave(shifted.x, shifted.y));
                }
            }
        }
    }
}

}  // namespace neuro::routes::protagonist
