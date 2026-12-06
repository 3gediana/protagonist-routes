#pragma once

#include "core/interfaces/IAgentCapability.h"
#include "core/types/Aliases.h"
#include "core/types/Vec2.h"

#include <functional>
#include <optional>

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

    // Optional diagnostic/experiment hook: when present, fleeing moves toward
    // this escape anchor instead of directly away from the threat. Kept generic
    // so core does not depend on route-specific shelter/worksite types.
    using EscapeAnchorProvider = std::function<std::optional<Vec2>(const IAgent&, const IWorld&)>;

    FleeCapability(float flee_radius, float flee_speed_boost, float flee_cost);
    FleeCapability(float flee_radius, float flee_speed_boost, float flee_cost,
                   TwoStageFleeParams params,
                   EscapeAnchorProvider escape_anchor_provider = {},
                   bool force_anchor_activation = false,
                   float activation_threshold = 0.3f,
                   float forced_anchor_intensity = 0.7f);

    std::size_t consumedOutputs() const override;
    void apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) override;
    const char* name() const override;

private:
    float flee_radius_;
    float flee_speed_boost_;
    float flee_cost_;
    TwoStageFleeParams params_;
    EscapeAnchorProvider escape_anchor_provider_;
    bool force_anchor_activation_ = false;
    float activation_threshold_ = 0.3f;
    float forced_anchor_intensity_ = 0.7f;
    // Burst/rest cycle state (two-stage mode only).
    bool cycle_active_ = false;
    bool resting_ = false;
    SimTimeSeconds phase_started_ = 0.0;
};

}  // namespace neuro
