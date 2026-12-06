#include "core/perception/FoodKindPerception.h"

#include "core/interfaces/IAgent.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/ResourceLayer.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace neuro {

void FoodKindPerception::sense(const IAgent& self, const IWorld& world, std::span<float> out) const {
    if (out.size() < kDim) return;
    std::fill(out.begin(), out.begin() + kDim, 0.0f);
    for (std::size_t kind = 0; kind < kKinds; ++kind) {
        out[kind * 3 + 2] = 1.0f;
    }

    const auto* resources = world.getLayer<ResourceLayer>();
    if (resources == nullptr) return;

    const float diag = std::sqrt(world.size().x * world.size().x + world.size().y * world.size().y);
    const float inv_diag = 1.0f / (diag > 0.0f ? diag : 1.0f);
    float best_sq[kKinds];
    std::size_t best_index[kKinds];
    for (std::size_t kind = 0; kind < kKinds; ++kind) {
        best_sq[kind] = std::numeric_limits<float>::max();
        best_index[kind] = resources->resources().size();
    }

    const auto& all = resources->resources();
    for (std::size_t i = 0; i < all.size(); ++i) {
        const auto& resource = all[i];
        if (!resource.available) continue;
        const std::size_t kind = static_cast<std::size_t>(resource.kind);
        if (kind >= kKinds) continue;
        const float dist_sq = Vec2::distanceSquared(self.position(), resource.position);
        if (dist_sq < best_sq[kind]) {
            best_sq[kind] = dist_sq;
            best_index[kind] = i;
        }
    }

    for (std::size_t kind = 0; kind < kKinds; ++kind) {
        if (best_index[kind] == all.size()) continue;
        const auto& resource = all[best_index[kind]];
        const Vec2 delta = resource.position - self.position();
        const float distance = std::sqrt(best_sq[kind]);
        if (distance > 0.0001f) {
            out[kind * 3] = delta.x / distance;
            out[kind * 3 + 1] = delta.y / distance;
        }
        out[kind * 3 + 2] = std::clamp(distance * inv_diag, 0.0f, 1.0f);
    }
}

const char* FoodKindPerception::name() const {
    return "food_kind";
}

}  // namespace neuro
