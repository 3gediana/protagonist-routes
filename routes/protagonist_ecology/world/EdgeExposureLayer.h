#pragma once

#include "core/interfaces/IWorldLayer.h"

namespace neuro::routes::protagonist {

// Exposed-border badlands: cells near the hard map edge cost extra energy and
// can optionally exert an inward pressure, like difficult sloping terrain.
// This reduces the geometric "edge is safer" exploit without directly
// rewarding or penalizing any particular behavior.
class EdgeExposureLayer final : public IWorldLayer {
public:
    static constexpr const char* kName = "edge_exposure";

    struct Coefficients {
        float margin = 20.0f;
        float energy_drain_per_second = 0.08f;
        float inward_push_per_second = 0.0f;
        // When > 0, use exponential decay exp(-dist/scale) instead of the hard
        // linear cutoff at margin, so no accumulation ring forms at the boundary.
        float push_decay_scale = 0.0f;
        bool push_predators = true;
    };

    explicit EdgeExposureLayer(Coefficients coeffs) : coeffs_(coeffs) {}

    const char* layerName() const override { return kName; }
    int tickOrder() const override { return 101; }
    void onAttach(IWorld& world) override;
    void tick(IWorld& world, float dt) override;

private:
    Coefficients coeffs_;
};

}  // namespace neuro::routes::protagonist
