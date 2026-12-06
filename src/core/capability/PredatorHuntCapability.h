#pragma once

#include "core/interfaces/IAgentCapability.h"

#include <atomic>
#include <cstddef>

namespace neuro {

class PredatorHuntCapability final : public IAgentCapability {
public:
    PredatorHuntCapability(float hunt_radius, float damage, float energy_gain, float cost,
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
    float hunt_radius_;
    float damage_;
    float energy_gain_;
    float cost_;
    bool exclude_same_archetype_;
    float group_defense_radius_;
    float group_defense_per_ally_;
    float group_defense_max_reduction_;
    float pack_hunt_radius_;
    float pack_hunt_base_mult_;
    float pack_hunt_per_predator_;
    float pack_hunt_max_mult_;

public:
    static inline std::atomic<std::size_t> hunt_attempts{0};
    static inline std::atomic<std::size_t> hunt_successes{0};

    static void resetCounters() { hunt_attempts.store(0); hunt_successes.store(0); }
};

}  // namespace neuro
