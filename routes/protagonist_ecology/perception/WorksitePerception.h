#pragma once

#include "core/interfaces/IPerception.h"

namespace neuro::routes::protagonist {

class WorksitePerception final : public IPerception {
public:
    static constexpr std::size_t kDim = 8;

    explicit WorksitePerception(float sense_radius,
                                bool require_visibility = false,
                                float direction_cue_duration_seconds = 0.0f)
        : sense_radius_(sense_radius),
          require_visibility_(require_visibility),
          direction_cue_duration_seconds_(direction_cue_duration_seconds) {}

    std::size_t dim() const override { return kDim; }
    void sense(const IAgent& self, const IWorld& world, std::span<float> out) const override;
    const char* name() const override { return "worksite"; }

private:
    float sense_radius_;
    bool require_visibility_;
    float direction_cue_duration_seconds_;
};

}  // namespace neuro::routes::protagonist
