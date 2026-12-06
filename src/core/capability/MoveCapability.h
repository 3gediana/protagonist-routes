#pragma once

#include "core/interfaces/IAgentCapability.h"

namespace neuro {

class MoveCapability final : public IAgentCapability {
public:
    MoveCapability(float max_speed,
                   float decision_cost,
                   float movement_cost_factor,
                   std::size_t exploration_grid_size = 20,
                   bool aerial = false,
                   float velocity_inertia = 0.0f,
                   float boundary_repulsion_strength = 0.0f);

    std::size_t consumedOutputs() const override;
    void apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) override;
    const char* name() const override;

private:
    float max_speed_;
    float decision_cost_;
    float movement_cost_factor_;
    std::size_t exploration_grid_size_;
    bool aerial_;  // aerial agents bypass terrain slope/cave penalties
    float velocity_inertia_;  // fraction of momentum retained after one simulated second
    float boundary_repulsion_strength_;  // inward speed at the wall, as a fraction of max speed
};

}  // namespace neuro
