#pragma once

#include "core/interfaces/IAgentCapability.h"

#include <cstdint>
#include <unordered_set>

namespace neuro::routes::protagonist {

class NurseryPickUpCapability final : public IAgentCapability {
public:
    NurseryPickUpCapability(float pick_radius, float energy_cost, float action_cooldown_seconds = 0.0f);

    std::size_t consumedOutputs() const override { return 1; }
    void apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) override;
    const char* name() const override { return "nursery_pick_up"; }

private:
    float pick_radius_;
    float energy_cost_;
    float action_cooldown_seconds_;
    double next_allowed_time_seconds_{0.0};
    std::unordered_set<std::uint64_t> gather_credited_object_ids_;
};

}  // namespace neuro::routes::protagonist
