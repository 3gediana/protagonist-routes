#pragma once

#include "core/interfaces/IAgentCapability.h"

namespace neuro::routes::protagonist {

// Species-specific scent-tracking instinct for cursorial predators. The
// predator moves toward the nearest perceptible non-predator, respecting
// cave concealment, but still has to use its normal hunt/attack actions to
// kill once close.
class PreySeekCapability final : public IAgentCapability {
public:
    PreySeekCapability(float sense_radius,
                       float stop_distance,
                       float seek_speed,
                       float cost);

    std::size_t consumedOutputs() const override { return 0; }
    void apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) override;
    const char* name() const override { return "prey_seek"; }

private:
    float sense_radius_;
    float stop_distance_;
    float seek_speed_;
    float cost_;
};

}  // namespace neuro::routes::protagonist
