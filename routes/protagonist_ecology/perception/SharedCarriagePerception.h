#pragma once

#include "core/interfaces/IPerception.h"

namespace neuro::routes::protagonist {

// Append-only channel marking whether the currently carried object is a
// shared heavy object. Kept separate from CarriedObjectPerception so adding
// it does not shift any legacy perception channel offsets.
class SharedCarriagePerception final : public IPerception {
public:
    static constexpr std::size_t kDim = 1;

    std::size_t dim() const override { return kDim; }
    void sense(const IAgent& agent, const IWorld& world, std::span<float> out) const override;
    const char* name() const override { return "shared_carriage"; }
};

}  // namespace neuro::routes::protagonist
