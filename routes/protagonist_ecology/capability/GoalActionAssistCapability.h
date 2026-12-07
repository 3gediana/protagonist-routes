#pragma once

#include "core/interfaces/IAgentCapability.h"

#include <cstdint>
#include <random>

namespace neuro::routes::protagonist {

class GoalActionAssistCapability final : public IAgentCapability {
public:
    GoalActionAssistCapability(float assist_speed = 5.0f, float pick_radius = 5.0f, float assist_probability = 1.0f, std::uint32_t seed = 0);

    std::size_t consumedOutputs() const override { return 0; }
    void apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) override;
    const char* name() const override { return "goal_action_assist"; }

private:
    float assist_speed_;
    float pick_radius_;
    float assist_probability_;
    std::mt19937 rng_;
    std::uniform_real_distribution<float> unit_dist_{0.0f, 1.0f};
};

}  // namespace neuro::routes::protagonist
