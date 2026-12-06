#pragma once

#include "core/interfaces/IPerception.h"

#include <cstddef>

namespace neuro {

// Directional signal hearing: for each channel, the local gradient
// direction (dx, dy) of the signal field around the listener, normalized.
// Animals localize sound; the base SignalPerception only carries undirected
// intensity, which makes converging on a cry source impossible. Implemented
// as a separate perception so it can be appended after the existing input
// layout without disturbing genome compatibility.
class DirectionalSignalPerception final : public IPerception {
public:
    static constexpr std::size_t kFeaturesPerChannel = 2;
    static std::size_t featureDim(std::size_t channels) {
        return channels * kFeaturesPerChannel;
    }

    DirectionalSignalPerception(std::size_t channels, float perception_radius);

    std::size_t dim() const override { return featureDim(channels_); }
    void sense(const IAgent& agent, const IWorld& world, std::span<float> output) const override;
    const char* name() const override { return "directional_signal"; }

private:
    std::size_t channels_;
    float perception_radius_;
};

}  // namespace neuro
