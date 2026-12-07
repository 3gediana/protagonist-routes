#include "capability/PreySeekCapability.h"

#include "core/agent/Agent.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/AgentLayer.h"
#include "core/world/layers/terrain/TerrainLayer.h"

#include <algorithm>
#include <cmath>

namespace neuro::routes::protagonist {

PreySeekCapability::PreySeekCapability(float sense_radius,
                                       float stop_distance,
                                       float seek_speed,
                                       float cost)
    : sense_radius_(sense_radius),
      stop_distance_(stop_distance),
      seek_speed_(seek_speed),
      cost_(cost) {}

void PreySeekCapability::apply(IAgent& agent, IWorld& world, std::span<const float> /*outputs*/, float dt) {
    auto* concrete = dynamic_cast<Agent*>(&agent);
    if (concrete == nullptr || !concrete->alive() || !concrete->isPredator()) return;

    auto* agent_layer = world.getLayer<AgentLayer>();
    if (agent_layer == nullptr) return;

    const auto* terrain = world.getLayer<TerrainLayer>();
    const Vec2 self_pos = agent.position();
    if (terrain != nullptr) {
        concrete->setInCave(terrain->inCave(self_pos.x, self_pos.y));
    }
    const bool self_in_cave = concrete->isInCave();
    const Agent* best_target = nullptr;
    float best_d2 = sense_radius_ * sense_radius_;

    for (const auto* other : agent_layer->agents()) {
        if (other == &agent) continue;
        const auto* other_concrete = dynamic_cast<const Agent*>(other);
        if (other_concrete == nullptr || !other_concrete->alive() || other_concrete->isPredator()) continue;
        if (other_concrete->archetypeTag() == 0) continue;  // cursorial species do not seek out armed protagonists

        const bool target_in_cave = terrain != nullptr && !other_concrete->isAerial()
            && other_concrete->isInCave();
        if (target_in_cave) {
            if (!self_in_cave) continue;
            if (!terrain->sameCaveRegion(self_pos, other->position())) continue;
        }

        const float d2 = Vec2::distanceSquared(self_pos, other->position());
        if (d2 < best_d2) {
            best_d2 = d2;
            best_target = other_concrete;
        }
    }
    if (best_target == nullptr) return;

    const float dist = std::sqrt(best_d2);
    if (dist <= stop_distance_) return;
    float step = std::min(seek_speed_ * dt, dist - stop_distance_);
    if (step <= 0.0f) return;

    const Vec2 delta = best_target->position() - self_pos;
    const Vec2 seek_dir = delta / dist;
    Vec2 terrain_slope{0.0f, 0.0f};
    float terrain_cost_factor = 1.0f;
    if (terrain != nullptr) {
        terrain_slope = terrain->slopeAt(self_pos.x, self_pos.y);
        const float slope_mag = terrain_slope.length();
        const float speed_factor = std::max(terrain->minVelocityFactor(),
                                            1.0f / (1.0f + slope_mag * terrain->slopeResistance()));
        step *= speed_factor;
        const float uphill = Vec2::dot(seek_dir, terrain_slope);
        if (uphill > 0.0f) {
            terrain_cost_factor += uphill * terrain->slopeResistance();
        }
    }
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
