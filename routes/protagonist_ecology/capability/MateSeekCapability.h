#pragma once

#include "core/interfaces/IAgentCapability.h"

namespace neuro::routes::protagonist {

// Species-specific mating instinct: reproductive adults move toward the
// nearest visible conspecific when isolated, but abort while a predator is
// close. This creates temporary local mating aggregations rather than a
// permanent global clump.
class MateSeekCapability final : public IAgentCapability {
public:
    MateSeekCapability(float sense_radius,
                       float local_radius,
                       float seek_speed,
                       float cost,
                       float threat_abort_radius,
                       float min_energy);

    std::size_t consumedOutputs() const override { return 0; }
    void apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) override;
    const char* name() const override { return "mate_seek"; }

private:
    float sense_radius_;
    float local_radius_;
    float seek_speed_;
    float cost_;
    float threat_abort_radius_;
    float min_energy_;
};

}  // namespace neuro::routes::protagonist
