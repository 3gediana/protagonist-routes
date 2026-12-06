#include "capability/ForageSeekCapability.h"

#include "core/agent/Agent.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/AgentLayer.h"
#include "core/world/layers/ResourceLayer.h"
#include "core/world/layers/terrain/TerrainLayer.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace neuro::routes::protagonist {

ForageSeekCapability::ForageSeekCapability(float sense_radius,
                                           float local_radius,
                                           float seek_speed,
                                           float cost,
                                           float threat_abort_radius,
                                           float hunger_threshold,
                                           bool include_meat)
    : sense_radius_(sense_radius),
      local_radius_(local_radius),
      seek_speed_(seek_speed),
      cost_(cost),
      threat_abort_radius_(threat_abort_radius),
      hunger_threshold_(hunger_threshold),
      include_meat_(include_meat) {}

void ForageSeekCapability::apply(IAgent& agent, IWorld& world, std::span<const float> /*outputs*/, float dt) {
    auto* concrete = dynamic_cast<Agent*>(&agent);
    if (concrete == nullptr || !concrete->alive()) return;
    if (concrete->driveState().hunger < hunger_threshold_) return;

    const Vec2 self_pos = agent.position();
    const auto* terrain = world.getLayer<TerrainLayer>();
    const bool self_in_cave = concrete->isInCave();
    const auto* resources = world.getLayer<ResourceLayer>();
    if (resources == nullptr) return;

    const ResourceLayer::Resource* best = nullptr;
    float best_score = std::numeric_limits<float>::max();
    for (const auto& resource : resources->resources()) {
        if (!resource.available || resource.amount <= 0.5f) continue;
        if (resource.kind == ResourceKind::Meat && !include_meat_) continue;
        const float efficiency = concrete->eatEfficiencyOf(resource.kind);
        if (efficiency <= 0.05f) continue;
        const float distance = Vec2::distance(self_pos, resource.position);
        if (distance > sense_radius_) continue;
        const float score = distance / (0.5f + efficiency);
        if (score < best_score) {
            best_score = score;
            best = &resource;
        }
    }
    if (best == nullptr) return;

    // Cave safety is only preserved when the food itself is inside the same
    // connected cave region. If the foraging target would require stepping
    // outside, nearby outside predators must still abort the instinct.
    const bool target_in_cave = terrain != nullptr && !concrete->isAerial()
        && terrain->inCave(best->position.x, best->position.y);
    const bool target_preserves_cave_safety = self_in_cave && target_in_cave
        && terrain != nullptr && terrain->sameCaveRegion(self_pos, best->position);
    if (const auto* agent_layer = world.getLayer<AgentLayer>(); agent_layer != nullptr) {
        const float threat_r2 = threat_abort_radius_ * threat_abort_radius_;
        for (const auto* other : agent_layer->agents()) {
            const auto* other_concrete = dynamic_cast<const Agent*>(other);
            if (other_concrete == nullptr || !other_concrete->alive() || !other_concrete->isPredator()) continue;
            if (self_in_cave && target_preserves_cave_safety) {
                const bool other_in_cave = other_concrete->isInCave();
                if (!other_in_cave) continue;
                if (terrain != nullptr && !terrain->sameCaveRegion(self_pos, other->position())) continue;
            }
            if (Vec2::distanceSquared(self_pos, other->position()) <= threat_r2) return;
        }
    }

    const Vec2 delta = best->position - self_pos;
    const float dist = delta.length();
    if (dist <= local_radius_) return;

    const Vec2 seek_dir = delta / dist;
    float step = seek_speed_ * dt;
    float terrain_cost_factor = 1.0f;
    if (terrain != nullptr && !concrete->isAerial()) {
        const Vec2 terrain_slope = terrain->slopeAt(self_pos.x, self_pos.y);
        const float slope_mag = terrain_slope.length();
        const float speed_factor = std::max(terrain->minVelocityFactor(),
                                            1.0f / (1.0f + slope_mag * terrain->slopeResistance()));
        step *= speed_factor;
        const float uphill = Vec2::dot(seek_dir, terrain_slope);
        if (uphill > 0.0f) {
            terrain_cost_factor += uphill * terrain->slopeResistance();
        }
    }
    step = std::min(step, dist - local_radius_);
    if (step <= 0.0f) return;

    Vec2 next = self_pos + seek_dir * step;
    const Vec2 size = world.size();
    next.x = std::clamp(next.x, 0.0f, size.x);
    next.y = std::clamp(next.y, 0.0f, size.y);
    concrete->setPosition(next);
    if (dt > 0.0f) {
        concrete->setVelocity(concrete->velocity() + (next - self_pos) / dt);
    }
    concrete->setEnergy(concrete->energy() - cost_ * terrain_cost_factor * dt);
    if (terrain != nullptr) {
        concrete->setInCave(!concrete->isAerial() && terrain->inCave(next.x, next.y));
    }
}

}  // namespace neuro::routes::protagonist
