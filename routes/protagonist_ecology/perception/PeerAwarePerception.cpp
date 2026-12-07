#include "perception/PeerAwarePerception.h"

#include "brain/ProtagonistBrain.h"
#include "core/agent/Agent.h"
#include "core/interfaces/IAgent.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/AgentLayer.h"

#include <algorithm>

namespace neuro::routes::protagonist {

void PeerAwarePerception::sense(const IAgent& self, const IWorld& world, std::span<float> out) const {
    if (out.size() < kDim) {
        return;
    }
    std::fill(out.begin(), out.end(), 0.0f);

    const auto* agent_layer = world.getLayer<AgentLayer>();
    if (agent_layer == nullptr) {
        out[2] = 1.0f;
        out[6] = 1.0f;
        return;
    }

    const auto* self_concrete = dynamic_cast<const Agent*>(&self);
    const float scale = self_concrete != nullptr ? self_concrete->senseRadiusScale() : 1.0f;
    const float effective_radius = sense_radius_ * scale;
    const float effective_r2 = effective_radius * effective_radius;
    const bool self_in_cave = self_concrete != nullptr && self_concrete->isInCave();

    constexpr float kStealthAdjacentRadius = 2.0f;
    constexpr float kStealthAdjacentSq = kStealthAdjacentRadius * kStealthAdjacentRadius;

    const Agent* nearest_peer = nullptr;
    const Agent* second_peer = nullptr;
    float nearest_peer_d2 = effective_r2;
    float second_peer_d2 = effective_r2;
    const Agent* nearest_prey = nullptr;
    float nearest_prey_d2 = effective_r2;

    for (const auto* other : agent_layer->agents()) {
        if (other == nullptr || !other->alive() || other->id() == self.id()) {
            continue;
        }
        const auto* concrete = dynamic_cast<const Agent*>(other);
        if (concrete == nullptr) {
            continue;
        }
        const float dist_sq = Vec2::distanceSquared(other->position(), self.position());
        if (dist_sq > effective_r2) {
            continue;
        }
        if (concrete->isInCave() && !self_in_cave) {
            continue;
        }
        if (concrete->isStealth() && dist_sq > kStealthAdjacentSq) {
            continue;
        }
        if (concrete->isPredator()) {
            continue;
        }
        const bool is_protagonist = dynamic_cast<const ProtagonistBrain*>(&concrete->brain()) != nullptr;
        if (is_protagonist) {
            if (dist_sq < nearest_peer_d2) {
                second_peer = nearest_peer;
                second_peer_d2 = nearest_peer_d2;
                nearest_peer = concrete;
                nearest_peer_d2 = dist_sq;
            } else if (dist_sq < second_peer_d2) {
                second_peer = concrete;
                second_peer_d2 = dist_sq;
            }
            continue;
        }
        if (dist_sq < nearest_prey_d2) {
            nearest_prey = concrete;
            nearest_prey_d2 = dist_sq;
        }
    }

    const float norm = sense_radius_ > 0.0f ? sense_radius_ : 1.0f;
    if (nearest_peer != nullptr) {
        const Vec2 delta = nearest_peer->position() - self.position();
        const float dist = delta.length();
        if (dist > 0.0001f) {
            out[0] = delta.x / dist;
            out[1] = delta.y / dist;
        }
        out[2] = std::clamp(dist / norm, 0.0f, 1.0f);
        out[3] = 1.0f;
    } else {
        out[2] = 1.0f;
    }

    if (second_peer != nullptr) {
        const Vec2 delta = second_peer->position() - self.position();
        const float dist = delta.length();
        if (dist > 0.0001f) {
            out[4] = delta.x / dist;
            out[5] = delta.y / dist;
        }
        out[6] = std::clamp(dist / norm, 0.0f, 1.0f);
    } else {
        out[6] = 1.0f;
    }

    // Encirclement geometry: cos of angle between self->prey and peer->prey
    // bearing vectors. Independent of self->peer separation, so it directly
    // encodes whether the pair straddles the prey (vector-sum flee payoff).
    if (nearest_prey != nullptr && nearest_peer != nullptr) {
        const Vec2 self_to_prey = nearest_prey->position() - self.position();
        const Vec2 peer_to_prey = nearest_prey->position() - nearest_peer->position();
        const float len_a = self_to_prey.length();
        const float len_b = peer_to_prey.length();
        if (len_a > 0.0001f && len_b > 0.0001f) {
            const float dot = (self_to_prey.x * peer_to_prey.x + self_to_prey.y * peer_to_prey.y) / (len_a * len_b);
            out[7] = std::clamp(dot, -1.0f, 1.0f);
        }
    }
}

}  // namespace neuro::routes::protagonist
