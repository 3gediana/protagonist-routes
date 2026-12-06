#include "capability/MateSeekCapability.h"

#include "core/agent/Agent.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/AgentLayer.h"
#include "core/world/layers/terrain/TerrainLayer.h"

#include <algorithm>
#include <cmath>

namespace neuro::routes::protagonist {

MateSeekCapability::MateSeekCapability(float sense_radius,
                                       float local_radius,
                                       float seek_speed,
                                       float cost,
                                       float threat_abort_radius,
                                       float min_energy)
    : sense_radius_(sense_radius),
      local_radius_(local_radius),
      seek_speed_(seek_speed),
      cost_(cost),
      threat_abort_radius_(threat_abort_radius),
      min_energy_(min_energy) {}

void MateSeekCapability::apply(IAgent& agent, IWorld& world, std::span<const float> /*outputs*/, float dt) {
    auto* concrete = dynamic_cast<Agent*>(&agent);
    if (concrete == nullptr || !concrete->alive()) return;
    if (concrete->lifecycleStage() != Agent::LifecycleStage::Adult) return;
    if (concrete->reproductionCooldown() > 0.0f) return;
    if (concrete->energy() < min_energy_) return;

    auto* agent_layer = world.getLayer<AgentLayer>();
    if (agent_layer == nullptr) return;

    const auto* terrain = world.getLayer<TerrainLayer>();
    const bool self_in_cave = concrete->isInCave();
    const Vec2 self_pos = agent.position();
    const float threat_r2 = threat_abort_radius_ * threat_abort_radius_;

    for (const auto* other : agent_layer->agents()) {
        if (other == &agent) continue;
        const auto* other_concrete = dynamic_cast<const Agent*>(other);
        if (other_concrete == nullptr || !other_concrete->alive() || !other_concrete->isPredator()) continue;
        // Same-species predators are potential mates, not threats: without
        // this exclusion a predator would abort mate seeking whenever a mate
        // (or even itself) is near, making the instinct dead code for predators.
        if (other_concrete->archetypeTag() == concrete->archetypeTag()) continue;
        const bool other_in_cave = other_concrete->isInCave();
        if (self_in_cave != other_in_cave) continue;
        if (self_in_cave && terrain != nullptr
            && !terrain->sameCaveRegion(self_pos, other->position())) {
            continue;
        }
        if (Vec2::distanceSquared(self_pos, other->position()) <= threat_r2) return;
    }

    const Agent* best_target = nullptr;
    float best_d2 = sense_radius_ * sense_radius_;
    for (const auto* other : agent_layer->agents()) {
        if (other == &agent) continue;
        const auto* other_concrete = dynamic_cast<const Agent*>(other);
        if (other_concrete == nullptr || !other_concrete->alive()) continue;
        if (other_concrete->archetypeTag() != concrete->archetypeTag()) continue;
        if (other_concrete->lifecycleStage() != Agent::LifecycleStage::Adult) continue;
        if (other_concrete->reproductionCooldown() > 0.0f) continue;
        if (other_concrete->energy() < min_energy_) continue;

        const bool other_in_cave = other_concrete->isInCave();
        if (self_in_cave != other_in_cave) continue;
        if (self_in_cave && terrain != nullptr
            && !terrain->sameCaveRegion(self_pos, other->position())) {
            continue;
        }

        const float d2 = Vec2::distanceSquared(self_pos, other->position());
        if (d2 < best_d2) {
            best_d2 = d2;
            best_target = other_concrete;
        }
    }
    if (best_target == nullptr) return;

    const float dist = std::sqrt(best_d2);
    if (dist <= local_radius_) return;

    float step = seek_speed_ * dt;
    const Vec2 delta = best_target->position() - self_pos;
    const Vec2 seek_dir = delta / dist;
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
