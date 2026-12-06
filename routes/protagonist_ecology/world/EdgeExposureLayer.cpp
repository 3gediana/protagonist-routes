#include "world/EdgeExposureLayer.h"

#include "core/agent/Agent.h"
#include "core/events/EventBus.h"
#include "core/events/EventPayloads.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/AgentLayer.h"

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
        const bool use_exp = coeffs_.push_decay_scale > 0.0f;
        const float edge_dist = std::min(std::min(pos.x, size.x - pos.x),
                                         std::min(pos.y, size.y - pos.y));
        if (!use_exp && edge_dist >= coeffs_.margin) continue;
        // Energy drain stays a hard-cutoff margin effect even in exponential
        // push mode: clamp so interior agents are never drained.
        const float linear = std::max(0.0f, 1.0f - std::max(0.0f, edge_dist) / coeffs_.margin);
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
                if (use_exp) return std::exp(-std::max(0.0f, dist) / coeffs_.push_decay_scale);
                const float side_linear = 1.0f - std::max(0.0f, dist) / coeffs_.margin;
                return side_linear;
            };
            if (use_exp || pos.x < coeffs_.margin) push.x += side_exposure(pos.x);
            if (use_exp || size.x - pos.x < coeffs_.margin) push.x -= side_exposure(size.x - pos.x);
            if (use_exp || pos.y < coeffs_.margin) push.y += side_exposure(pos.y);
            if (use_exp || size.y - pos.y < coeffs_.margin) push.y -= side_exposure(size.y - pos.y);
            Vec2 shifted = pos + push * (coeffs_.inward_push_per_second * dt);
            shifted.x = std::clamp(shifted.x, 0.0f, size.x);
            shifted.y = std::clamp(shifted.y, 0.0f, size.y);
            agent->setPosition(shifted);
        }
    }
}

}  // namespace neuro::routes::protagonist
