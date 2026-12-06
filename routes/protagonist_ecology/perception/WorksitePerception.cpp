#include "perception/WorksitePerception.h"

#include "core/agent/Agent.h"
#include "core/interfaces/IAgent.h"
#include "core/interfaces/IWorld.h"
#include "world/WorksiteLayer.h"

#include <algorithm>

namespace neuro::routes::protagonist {

void WorksitePerception::sense(const IAgent& self, const IWorld& world, std::span<float> out) const {
    if (out.size() < kDim) {
        return;
    }

    std::fill(out.begin(), out.end(), 0.0f);
    const auto* worksites = world.getLayer<WorksiteLayer>();
    if (worksites == nullptr) {
        return;
    }

    const auto nearest = worksites->nearestActiveSite(self.position());
    if (!nearest.has_value()) {
        out[4] = 1.0f;
        return;
    }

    const Vec2 delta = nearest->position - self.position();
    const float dist = delta.length();
    const bool in_target_site = dist <= nearest->radius;
    const bool cue_limited = direction_cue_duration_seconds_ > 0.0f;
    const bool cue_active = cue_limited
        && world.currentTimeSeconds() < static_cast<double>(direction_cue_duration_seconds_);
    if (cue_limited && !cue_active) {
        if (!in_target_site) {
            out[4] = 1.0f;
            return;
        }
        out[3] = 1.0f;
        out[4] = nearest->completed ? 1.0f : 0.0f;
        out[5] = nearest->build_progress;
        const float expired_remaining_sticks = static_cast<float>(nearest->required_sticks > nearest->stored_sticks ? nearest->required_sticks - nearest->stored_sticks : 0u);
        const float expired_remaining_stones = static_cast<float>(nearest->required_stones > nearest->stored_stones ? nearest->required_stones - nearest->stored_stones : 0u);
        const float expired_remaining_heavy = static_cast<float>(nearest->required_heavy_stones > nearest->stored_heavy_stones ? nearest->required_heavy_stones - nearest->stored_heavy_stones : 0u);
        const float expired_stone_demand = static_cast<float>(nearest->required_stones + nearest->required_heavy_stones);
        out[6] = nearest->required_sticks > 0 ? expired_remaining_sticks / static_cast<float>(nearest->required_sticks) : 0.0f;
        out[7] = expired_stone_demand > 0.0f ? (expired_remaining_stones + expired_remaining_heavy) / expired_stone_demand : 0.0f;
        return;
    }
    const auto* concrete = dynamic_cast<const Agent*>(&self);
    const float scale = concrete != nullptr ? concrete->senseRadiusScale() : 1.0f;
    const float effective_radius = sense_radius_ * scale;
    if (require_visibility_ && !cue_active && dist > effective_radius) {
        out[4] = 1.0f;
        return;
    }
    if (dist > 0.0001f) {
        out[0] = delta.x / dist;
        out[1] = delta.y / dist;
    }
    out[2] = std::clamp(dist / (effective_radius > 0.0f ? effective_radius : 1.0f), 0.0f, 1.0f);
    out[3] = in_target_site ? 1.0f : 0.0f;
    out[4] = nearest->completed ? 1.0f : 0.0f;
    out[5] = nearest->build_progress;
    const float remaining_sticks = static_cast<float>(nearest->required_sticks > nearest->stored_sticks ? nearest->required_sticks - nearest->stored_sticks : 0u);
    const float remaining_stones = static_cast<float>(nearest->required_stones > nearest->stored_stones ? nearest->required_stones - nearest->stored_stones : 0u);
    const float remaining_heavy = static_cast<float>(nearest->required_heavy_stones > nearest->stored_heavy_stones ? nearest->required_heavy_stones - nearest->stored_heavy_stones : 0u);
    const float stone_demand = static_cast<float>(nearest->required_stones + nearest->required_heavy_stones);
    out[6] = nearest->required_sticks > 0 ? remaining_sticks / static_cast<float>(nearest->required_sticks) : 0.0f;
    out[7] = stone_demand > 0.0f ? (remaining_stones + remaining_heavy) / stone_demand : 0.0f;
}

}  // namespace neuro::routes::protagonist
