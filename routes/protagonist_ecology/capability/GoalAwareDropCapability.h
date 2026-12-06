#pragma once

#include "core/interfaces/IAgentCapability.h"

#include <cstddef>

namespace neuro::routes::protagonist {

class GoalAwareDropCapability final : public IAgentCapability {
public:
    explicit GoalAwareDropCapability(float energy_cost, float action_cooldown_seconds = 0.0f, float heavy_commitment_seconds = 3.0f);

    std::size_t consumedOutputs() const override { return 1; }
    void apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) override;
    const char* name() const override { return "drop"; }

private:
    float energy_cost_;
    float action_cooldown_seconds_;
    float heavy_commitment_seconds_;
    double next_allowed_time_seconds_{0.0};
};

}  // namespace neuro::routes::protagonist
