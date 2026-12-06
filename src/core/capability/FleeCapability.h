#pragma once

#include "core/interfaces/IAgentCapability.h"
#include "core/types/Aliases.h"
#include "core/types/Vec2.h"

#include <vector>

namespace neuro {

class FleeCapability final : public IAgentCapability {
public:
    // Two-stage prey flee mode ("被打才逃+喘息窗口"). Default-constructed
    // params reproduce the exact legacy flee behavior (enabled=false), so
    // existing callers are unchanged unless they opt in explicitly.
    struct TwoStageFleeParams {
        bool enabled = false;
        float burst_seconds = 0.4f;          // flee at full boost for this long
        float rest_seconds = 2.5f;           // then rest (no flee movement) this long
        float damage_memory_seconds = 6.0f;  // protagonist-like hunters are threats only within this window after last damage
    };

    FleeCapability(float flee_radius, float flee_speed_boost, float flee_cost);
    FleeCapability(float flee_radius, float flee_speed_boost, float flee_cost,
                   TwoStageFleeParams params,
                   float refuge_seek_strength = 0.0f,
                   float refuge_search_radius = 100.0f);

    // When enabled, flee direction is the inverse-distance weighted sum of
    // repulsion from ALL nearby threats; opposing threats cancel the net
    // escape velocity, so encirclement mechanically traps prey.
    void setVectorSum(bool enabled) { vector_sum_ = enabled; }

    std::size_t consumedOutputs() const override;
    void apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) override;
    const char* name() const override;

private:
    float flee_radius_;
    float flee_speed_boost_;
    float flee_cost_;
    TwoStageFleeParams params_;
    float refuge_seek_strength_;
    float refuge_search_radius_;
    bool vector_sum_ = false;
    bool refuge_cache_built_ = false;
    std::vector<Vec2> refuge_cells_;
    // Burst/rest cycle state (two-stage mode only).
    bool cycle_active_ = false;
    bool resting_ = false;
    SimTimeSeconds phase_started_ = 0.0;
};

}  // namespace neuro
