#pragma once

#include "core/interfaces/IAgentCapability.h"

namespace neuro::routes::protagonist {

// Hunger-driven plant-foraging instinct for background species. It uses the
// real ResourceLayer rather than a hidden teleport/feeding rule: the animal
// still has to physically reach the cell before EatCapability can consume it.
class ForageSeekCapability final : public IAgentCapability {
public:
    ForageSeekCapability(float sense_radius,
                         float local_radius,
                         float seek_speed,
                         float cost,
                         float threat_abort_radius,
                         float hunger_threshold,
                         bool include_meat = false);

    std::size_t consumedOutputs() const override { return 0; }
    void apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) override;
    const char* name() const override { return "forage_seek"; }

private:
    float sense_radius_;
    float local_radius_;
    float seek_speed_;
    float cost_;
    float threat_abort_radius_;
    float hunger_threshold_;
    bool include_meat_;
};

}  // namespace neuro::routes::protagonist
