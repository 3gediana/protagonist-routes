#pragma once

#include "core/interfaces/IWorldLayer.h"

namespace neuro::routes::protagonist {

class EdgeExposureLayer final : public IWorldLayer {
public:
    static constexpr const char* kName = "edge_exposure";

    struct Coefficients {
        float margin = 20.0f;
        float energy_drain_per_second = 0.0f;
        float inward_push_per_second = 0.0f;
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
