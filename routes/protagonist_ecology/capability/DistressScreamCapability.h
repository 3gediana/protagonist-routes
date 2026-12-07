#pragma once

#include "core/interfaces/IAgentCapability.h"
#include "core/types/Aliases.h"

#include <cstddef>

namespace neuro::routes::protagonist {

// Passive pain scream: prey that recently took damage involuntarily emits
// a distress signal on a fixed channel, no brain output and no energy
// cost involved. This is the victim-mediated coordination channel: a
// herbivore being attacked advertises its location to every nearby
// listener, so predators can evolve to converge on scream sources --
// enabling pack coordination without any new input dimensions (the
// shared SignalPerception input layer already carries it).
class DistressScreamCapability final : public IAgentCapability {
public:
    // damage_window: how long after the last damage the prey keeps screaming
    // cooldown: minimum seconds between screams (spam/energy cost control)
    DistressScreamCapability(std::size_t channel, float intensity,
                             double damage_window = 1.5, double cooldown = 0.8);

    std::size_t consumedOutputs() const override { return 0; }
    void apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) override;
    const char* name() const override { return "distress_scream"; }

private:
    std::size_t channel_;
    float intensity_;
    double damage_window_;
    double cooldown_;
    SimTimeSeconds last_scream_time_ = -1000.0;
};

}  // namespace neuro::routes::protagonist
