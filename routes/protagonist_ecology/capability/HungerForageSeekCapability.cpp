#include "capability/HungerForageSeekCapability.h"

#include "core/agent/Agent.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/ResourceLayer.h"
#include "core/world/layers/terrain/TerrainLayer.h"

#include <algorithm>
#include <cmath>

namespace neuro::routes::protagonist {

HungerForageSeekCapability::HungerForageSeekCapability(float sense_radius,
                                                       float stop_distance,
                                                       float seek_speed,
                                                       float cost,
                                                       float energy_threshold,
                                                       std::size_t exploration_grid_size)
    : sense_radius_(sense_radius),
      stop_distance_(stop_distance),
      seek_speed_(seek_speed),
      cost_(cost),
      energy_threshold_(energy_threshold),
      exploration_grid_size_(exploration_grid_size) {}

void HungerForageSeekCapability::apply(neuro::IAgent& agent, neuro::IWorld& world, std::span<const float> /*outputs*/, float dt) {
    auto* concrete = dynamic_cast<neuro::Agent*>(&agent);
    if (concrete == nullptr || !concrete->alive()) return;
    if (concrete->energy() > energy_threshold_) return;

    const auto* resources = world.getLayer<neuro::ResourceLayer>();
    if (resources == nullptr) return;

    const auto nearest = resources->nearestAvailableMatching(agent.position(), [concrete](neuro::ResourceKind kind) {
        return concrete->eatEfficiencyOf(kind) > 0.0f;
    });
    if (!nearest.has_value() || nearest->distance > sense_radius_ || nearest->distance <= stop_distance_) return;

    float step = std::min(seek_speed_ * dt, nearest->distance - stop_distance_);
    if (step <= 0.0f) return;

    const neuro::Vec2 self_pos = agent.position();
    const neuro::Vec2 delta = nearest->position - self_pos;
    const neuro::Vec2 seek_dir = delta / nearest->distance;
    const auto* terrain = world.getLayer<neuro::TerrainLayer>();
    float terrain_cost_factor = 1.0f;
    if (terrain != nullptr && !concrete->isAerial()) {
        const neuro::Vec2 terrain_slope = terrain->slopeAt(self_pos.x, self_pos.y);
        const float slope_mag = terrain_slope.length();
        const float speed_factor = std::max(terrain->minVelocityFactor(),
                                            1.0f / (1.0f + slope_mag * terrain->slopeResistance()));
        step *= speed_factor;
        const float uphill = neuro::Vec2::dot(seek_dir, terrain_slope);
        if (uphill > 0.0f) {
            terrain_cost_factor += uphill * terrain->slopeResistance();
        }
    }
    const neuro::Vec2 next = self_pos + seek_dir * step;
    const neuro::Vec2 size = world.size();
    neuro::Vec2 clamped{std::clamp(next.x, 0.0f, size.x), std::clamp(next.y, 0.0f, size.y)};
    concrete->setPosition(clamped);
    if (dt > 0.0f) {
        concrete->setVelocity(concrete->velocity() + (clamped - self_pos) / dt);
    }
    concrete->setEnergy(concrete->energy() - cost_ * terrain_cost_factor * dt);
    const float cell_width = size.x / static_cast<float>(exploration_grid_size_);
    const float cell_height = size.y / static_cast<float>(exploration_grid_size_);
    const std::size_t cell_x = std::min(exploration_grid_size_ - 1,
                                        static_cast<std::size_t>(clamped.x / (cell_width > 0.0f ? cell_width : 1.0f)));
    const std::size_t cell_y = std::min(exploration_grid_size_ - 1,
                                        static_cast<std::size_t>(clamped.y / (cell_height > 0.0f ? cell_height : 1.0f)));
    concrete->noteExplorationCell(cell_y * exploration_grid_size_ + cell_x);
    if (terrain != nullptr) {
        concrete->setInCave(!concrete->isAerial() && terrain->inCave(clamped.x, clamped.y));
    }
}

}  // namespace neuro::routes::protagonist
