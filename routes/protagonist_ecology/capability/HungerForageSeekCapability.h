#pragma once

#include "core/interfaces/IAgentCapability.h"
#include "core/types/Vec2.h"

namespace neuro::routes::protagonist {

class HungerForageSeekCapability final : public neuro::IAgentCapability {
public:
    HungerForageSeekCapability(float sense_radius,
                               float stop_distance,
                               float seek_speed,
                               float cost,
                               float energy_threshold,
                               std::size_t exploration_grid_size = 20);

    std::size_t consumedOutputs() const override { return 0; }
    void apply(neuro::IAgent& agent, neuro::IWorld& world, std::span<const float> outputs, float dt) override;
    const char* name() const override { return "hunger_forage_seek"; }

private:
    float sense_radius_;
    float stop_distance_;
    float seek_speed_;
    float cost_;
    float energy_threshold_;
    std::size_t exploration_grid_size_;
};

}  // namespace neuro::routes::protagonist
