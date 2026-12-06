#include "core/capability/FleeCapability.h"
#include "core/agent/Agent.h"
#include "core/events/EventBus.h"
#include "core/events/EventPayloads.h"
#include "core/interfaces/IAgent.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/AgentLayer.h"
#include "core/world/layers/TimeOfDayLayer.h"
#include "core/world/layers/terrain/TerrainLayer.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace neuro {

FleeCapability::FleeCapability(float flee_radius, float flee_speed_boost, float flee_cost)
    : FleeCapability(flee_radius, flee_speed_boost, flee_cost, TwoStageFleeParams{}) {}

FleeCapability::FleeCapability(float flee_radius, float flee_speed_boost, float flee_cost,
                               TwoStageFleeParams params,
                               float refuge_seek_strength,
                               float refuge_search_radius,
                               bool multi_threat_flee)
    : flee_radius_(flee_radius),
      flee_speed_boost_(flee_speed_boost),
      flee_cost_(flee_cost),
      params_(params),
      refuge_seek_strength_(refuge_seek_strength),
      refuge_search_radius_(refuge_search_radius),
      multi_threat_flee_(multi_threat_flee) {}

std::size_t FleeCapability::consumedOutputs() const {
    return 1;  // flee intensity [0,1]
}

void FleeCapability::apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) {
    if (outputs.empty()) return;
    const bool reflexive_refuge_flee = refuge_seek_strength_ > 0.0f;
    if (outputs[0] < 0.3f && !reflexive_refuge_flee) return;

    auto* concrete = dynamic_cast<Agent*>(&agent);
    if (concrete == nullptr) return;
    if (concrete->isPredator()) return;  // predators don't flee

    auto* agent_layer = world.getLayer<AgentLayer>();
    if (agent_layer == nullptr) return;

    const bool two_stage = params_.enabled;
    const auto* terrain = world.getLayer<TerrainLayer>();
    const bool refuge_seeker = refuge_seek_strength_ > 0.0f && terrain != nullptr;
    const bool self_in_cave = concrete->isInCave();
    const SimTimeSeconds now = world.currentTimeSeconds();
    // Two-stage mode: protagonist-like hunters (archetype tag 0) only
    // count as threats while the prey was damaged recently. Legacy mode
    // (two_stage == false) keeps the predator-only threat set.
    const bool hunters_are_threats =
        two_stage && concrete->lastDamageTimeSeconds() >= 0.0
        && (now - concrete->lastDamageTimeSeconds())
               <= static_cast<SimTimeSeconds>(params_.damage_memory_seconds);

    // Find nearest predator
    float nearest_dx = 0.0f;
    float nearest_dy = 0.0f;
    float nearest_dist = flee_radius_;
    float summed_dx = 0.0f;
    float summed_dy = 0.0f;
    float summed_weight = 0.0f;
    bool threat_found = false;

    for (const auto* other : agent_layer->agents()) {
        if (other == &agent || !other->alive()) continue;
        const auto* other_concrete = dynamic_cast<const Agent*>(other);
        if (other_concrete == nullptr) continue;
        if (refuge_seeker) {
            const bool other_in_cave = other_concrete->isInCave();
            if (self_in_cave != other_in_cave) continue;
            if (self_in_cave && other_in_cave
                && !terrain->sameCaveRegion(agent.position(), other->position())) {
                continue;
            }
        }
        const bool is_predator = other_concrete->isPredator();
        if (!is_predator && !(hunters_are_threats && other_concrete->archetypeTag() == 0)) continue;

        const float dx = agent.position().x - other->position().x;
        const float dy = agent.position().y - other->position().y;
        const float dist = std::sqrt(dx * dx + dy * dy);

        if (dist < flee_radius_) {
            threat_found = true;
            if (dist > 0.001f) {
                const float weight = 1.0f / std::max(dist, 1.0f);
                summed_dx += (dx / dist) * weight;
                summed_dy += (dy / dist) * weight;
                summed_weight += weight;
            }
        }
        if (dist < nearest_dist) {
            nearest_dist = dist;
            nearest_dx = dx;
            nearest_dy = dy;
        }
    }

    if (!threat_found) {
        if (two_stage) cycle_active_ = false;
        return;
    }

    // Two-stage burst/rest cycle. Starts on the first threatened tick;
    // while threatened it alternates burst_seconds of fleeing with
    // rest_seconds of no flee movement. Threat-free ticks reset the
    // cycle so the next hit starts with a fresh burst.
    if (two_stage) {
        if (!cycle_active_) {
            cycle_active_ = true;
            resting_ = false;
            phase_started_ = now;
        } else {
            const float phase_len = resting_ ? params_.rest_seconds : params_.burst_seconds;
            if ((now - phase_started_) >= static_cast<SimTimeSeconds>(phase_len)) {
                resting_ = !resting_;
                phase_started_ = now;
            }
        }
        if (resting_) return;  // respite window: no flee movement
    }

    // Day/night: prey flee more effectively during day (1.0x), worse at night (0.6x)
    float time_mult = 1.0f;
    const auto* tod = world.getLayer<TimeOfDayLayer>();
    if (tod != nullptr) {
        const float light = tod->lightLevel();
        time_mult = 0.6f + 0.4f * light;
    }

    // Flee direction: legacy mode uses the nearest threat only. Multi-threat
    // mode integrates inverse-distance threat gradients, so attackers on one
    // side produce a coherent escape direction while attackers on opposite
    // sides cancel the prey's escape vector.
    const float flee_x = multi_threat_flee_ ? summed_dx : nearest_dx;
    const float flee_y = multi_threat_flee_ ? summed_dy : nearest_dy;
    const float len = std::sqrt(flee_x * flee_x + flee_y * flee_y);
    if (len < 0.001f) return;

    // Refuge-seeking prey have an innate close-range panic response; the
    // evolved output can still increase the intensity above that floor.
    const float flee_intensity = reflexive_refuge_flee ? std::max(outputs[0], 0.75f) : outputs[0];
    const float escape_coherence = multi_threat_flee_
        ? std::clamp(len / std::max(summed_weight, 1.0e-6f), 0.0f, 1.0f)
        : 1.0f;
    const float boost = flee_speed_boost_ * flee_intensity * time_mult * escape_coherence;
    Vec2 flee_dir{flee_x / len, flee_y / len};

    if (refuge_seeker) {
        if (!refuge_cache_built_) {
            const auto& mask = terrain->caveMask();
            const float cell_size = mask.cellSize();
            const Vec2 world_size = world.size();
            for (std::size_t gy = 0; gy < mask.height(); ++gy) {
                for (std::size_t gx = 0; gx < mask.width(); ++gx) {
                    if (mask.at(gx, gy)) {
                        const Vec2 center{(static_cast<float>(gx) + 0.5f) * cell_size,
                                          (static_cast<float>(gy) + 0.5f) * cell_size};
                        if (center.x < world_size.x && center.y < world_size.y) {
                            refuge_cells_.push_back(center);
                        }
                    }
                }
            }
            refuge_cache_built_ = true;
        }
        const Vec2* nearest_refuge = nullptr;
        float best_refuge_d2 = refuge_search_radius_ * refuge_search_radius_;
        for (const auto& cell : refuge_cells_) {
            const float d2 = Vec2::distanceSquared(cell, agent.position());
            if (d2 < best_refuge_d2) {
                best_refuge_d2 = d2;
                nearest_refuge = &cell;
            }
        }
        if (nearest_refuge != nullptr) {
            const Vec2 to_refuge = *nearest_refuge - agent.position();
            const float refuge_len = to_refuge.length();
            if (refuge_len > 0.001f) {
                const Vec2 refuge_dir = to_refuge / refuge_len;
                Vec2 blended = flee_dir + refuge_dir * refuge_seek_strength_;
                const float blended_len = blended.length();
                if (blended_len > 0.001f) {
                    flee_dir = blended / blended_len;
                }
            }
        }
    }

    // Apply flee velocity boost on top of normal movement
    Vec2 flee_velocity = flee_dir * boost;
    const Vec2 previous_position = agent.position();
    const float previous_energy = concrete->energy();
    Vec2 new_pos = agent.position() + flee_velocity * dt;

    // Clamp to world bounds
    const Vec2 ws = world.size();
    new_pos.x = std::clamp(new_pos.x, 0.0f, ws.x);
    new_pos.y = std::clamp(new_pos.y, 0.0f, ws.y);

    agent.setPosition(new_pos);
    concrete->setEnergy(concrete->energy() - flee_cost_ * flee_intensity * dt);
    world.eventBus().publish(events::Event{events::EventType::AgentMoved,
                                           events::AgentMoved{agent.id(), previous_position, new_pos},
                                           world.currentTick(),
                                           world.currentTimeSeconds()});
    world.eventBus().publish(events::Event{events::EventType::AgentFled,
                                           events::AgentFled{agent.id(), previous_position, new_pos, flee_intensity},
                                           world.currentTick(),
                                           world.currentTimeSeconds()});
    world.eventBus().publish(events::Event{events::EventType::AgentEnergyChanged,
                                           events::AgentEnergyChanged{agent.id(), previous_energy, concrete->energy()},
                                           world.currentTick(),
                                           world.currentTimeSeconds()});
}

const char* FleeCapability::name() const {
    return "flee";
}

}  // namespace neuro
