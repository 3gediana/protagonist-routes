#pragma once

#include "core/interfaces/IPerception.h"

namespace neuro {

// Kind-aware food perception. For each resource kind, expose the direction
// and normalized distance of the nearest available cell. This lets species
// learn different food niches instead of every agent following the same
// kind-blind nearest-food vector.
class FoodKindPerception final : public IPerception {
public:
    static constexpr std::size_t kKinds = 4;
    static constexpr std::size_t kDim = kKinds * 3;

    std::size_t dim() const override { return kDim; }
    void sense(const IAgent& self, const IWorld& world, std::span<float> out) const override;
    const char* name() const override;
};

}  // namespace neuro
