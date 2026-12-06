#include "core/perception/DirectionalSignalPerception.h"

#include "core/interfaces/IAgent.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/signal/SignalLayer.h"
#include "core/types/Vec2.h"

#include <algorithm>
#include <cmath>

namespace neuro {

DirectionalSignalPerception::DirectionalSignalPerception(std::size_t channels, float perception_radius)
    : channels_(channels), perception_radius_(perception_radius) {}

void DirectionalSignalPerception::sense(const IAgent& agent, const IWorld& world, std::span<float> output) const {
    if (output.size() < dim()) return;
    for (std::size_t i = 0; i < dim(); ++i) output[i] = 0.0f;

    const auto* signal_layer = world.getLayer<SignalLayer>();
    if (signal_layer == nullptr) return;

    // Estimate the local field gradient by sampling the field at small
    // offsets around the listener. The gradient points toward higher
    // intensity, i.e. roughly toward the most recent nearby emitter.
    const float eps = 2.0f;
    const auto pos = agent.position();
    const auto xp = signal_layer->sample(Vec2{pos.x + eps, pos.y}, perception_radius_);
    const auto xm = signal_layer->sample(Vec2{pos.x - eps, pos.y}, perception_radius_);
    const auto yp = signal_layer->sample(Vec2{pos.x, pos.y + eps}, perception_radius_);
    const auto ym = signal_layer->sample(Vec2{pos.x, pos.y - eps}, perception_radius_);
    const auto c0 = signal_layer->sample(pos, perception_radius_);

    for (std::size_t ch = 0; ch < channels_; ++ch) {
        if (ch >= xp.size()) break;
        const float base = c0[ch] + 1e-6f;
        // Gradient relative to local intensity: directionally meaningful
        // even when the field is strong, and zero when there is no signal.
        float gx = (xp[ch] - xm[ch]) / (2.0f * eps);
        float gy = (yp[ch] - ym[ch]) / (2.0f * eps);
        // Scale by presence so a silent world reads as zero rather than noise.
        const float presence = std::min(1.0f, base);
        const float mag = std::sqrt(gx * gx + gy * gy) + 1e-9f;
        output[ch * kFeaturesPerChannel] = std::clamp((gx / mag) * presence, -1.0f, 1.0f);
        output[ch * kFeaturesPerChannel + 1] = std::clamp((gy / mag) * presence, -1.0f, 1.0f);
    }
}

}  // namespace neuro
