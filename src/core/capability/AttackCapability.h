#pragma once

#include "core/interfaces/IAgentCapability.h"

namespace neuro {

class AttackCapability final : public IAgentCapability {
public:
    AttackCapability(float attack_range,
                     float damage_factor,
                     float energy_transfer_rate,
                     float attack_cost,
                     float attack_threshold = 0.5f,
                     bool exclude_same_archetype = false,
                     float group_defense_radius = 0.0f,
                     float group_defense_per_ally = 0.0f,
                     float group_defense_max_reduction = 0.0f,
                     float pack_hunt_radius = 0.0f,
                     float pack_hunt_base_mult = 1.0f,
                     float pack_hunt_per_predator = 0.0f,
                     float pack_hunt_max_mult = 1.0f);

    std::size_t consumedOutputs() const override;
    void apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) override;
    const char* name() const override;

private:
    float attack_range_;
    float damage_factor_;
    float energy_transfer_rate_;
    float attack_cost_;
    float attack_threshold_;
    bool exclude_same_archetype_;
    float group_defense_radius_;
    float group_defense_per_ally_;
    float group_defense_max_reduction_;
    float pack_hunt_radius_;
    float pack_hunt_base_mult_;
    float pack_hunt_per_predator_;
    float pack_hunt_max_mult_;
};

}  // namespace neuro
