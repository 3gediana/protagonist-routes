#pragma once

#include "core/interfaces/IPerception.h"

namespace neuro::routes::protagonist {

// Peer-aware social perception (2026-12-07 Devin research: spatial-selection
// and signal-ablation nulls both point to within-generation cognition as the
// coordination bottleneck). AgentSocialPerception only encodes peer COUNT;
// this module encodes WHERE peers are plus the encirclement geometry that
// cooperative hunting under vector-sum flee actually requires.
//
// Dimensions:
//   [0,1] nearest protagonist peer direction (normalized dx, dy)
//   [2]   nearest peer distance (normalized to sense_radius)
//   [3]   nearest peer presence flag
//   [4,5] second nearest peer direction
//   [6]   second peer distance (normalized)
//   [7]   encirclement cosine: cos(angle) between (self -> nearest prey)
//         and (nearest peer -> nearest prey). -1 = peer exactly opposite
//         side of prey (ideal encirclement), +1 = same side. 0 when either
//         prey or peer absent.
class PeerAwarePerception final : public IPerception {
public:
    static constexpr std::size_t kDim = 8;

    explicit PeerAwarePerception(float sense_radius) : sense_radius_(sense_radius) {}

    std::size_t dim() const override { return kDim; }
    void sense(const IAgent& self, const IWorld& world, std::span<float> out) const override;
    const char* name() const override { return "peer_aware"; }

private:
    float sense_radius_;
};

}  // namespace neuro::routes::protagonist
