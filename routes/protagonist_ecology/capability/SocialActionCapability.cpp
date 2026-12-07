#include "capability/SocialActionCapability.h"

#include "brain/ProtagonistBrain.h"
#include "core/agent/Agent.h"
#include "core/events/Event.h"
#include "core/events/EventBus.h"
#include "core/events/EventPayloads.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/AgentLayer.h"
#include "world/BaseLayer.h"
#include "world/TerritoryMarkLayer.h"

#include <algorithm>
#include <cmath>

namespace neuro::routes::protagonist {

namespace {

const ProtagonistBrain* asProtagonistBrain(const IBrain& brain) {
    return dynamic_cast<const ProtagonistBrain*>(&brain);
}

// Cosine of two genetic fingerprints mapped to [0,1] (same measure as Kin).
float relatednessFromFingerprints(std::span<const float> a, std::span<const float> b) {
    if (a.empty() || a.size() != b.size()) {
        return 0.0f;
    }
    float dot = 0.0f, na = 0.0f, nb = 0.0f;
    for (std::size_t i = 0; i < a.size(); ++i) {
        dot += a[i] * b[i];
        na += a[i] * a[i];
        nb += b[i] * b[i];
    }
    if (na <= 1.0e-12f || nb <= 1.0e-12f) {
        return 0.0f;
    }
    return std::clamp(dot / std::sqrt(na * nb), 0.0f, 1.0f);
}

constexpr float kAllyRelatedness = 0.6f;  // >= this == kin/ally (see Territory)

}  // namespace

void SocialActionCapability::apply(IAgent& agent, IWorld& world,
                                   std::span<const float> outputs, float /*dt*/) {
    if (!enabled_) {
        return;
    }
    auto* self = dynamic_cast<Agent*>(&agent);
    if (self == nullptr) {
        return;
    }
    auto* agent_layer = world.getLayer<AgentLayer>();
    if (agent_layer == nullptr) {
        return;
    }
    const ProtagonistBrain* self_brain = asProtagonistBrain(self->brain());
    if (self_brain == nullptr) {
        return;
    }
    const std::span<const float> self_fp = self_brain->geneticFingerprint();
    const Vec2 pos = self->position();
    const float r2 = sense_radius_ * sense_radius_;
    const bool self_in_cave = self->isInCave();

    const auto triggered = [&](std::size_t index) {
        if (outputs.size() <= index) return false;
        return previous_outputs_[index] < activation_threshold_ && outputs[index] >= activation_threshold_;
    };
    const auto publish_action = [&](std::uint8_t action, const Agent* target, float amount, float relatedness,
                                      float actor_energy_before, float target_energy_before) {
        const events::AgentSocialAction payload{
            self->id(),
            target != nullptr ? target->id() : kInvalidAgentId,
            action,
            true,
            amount,
            relatedness,
            pos,
            target != nullptr ? target->position() : pos,
            actor_energy_before,
            target_energy_before};
        world.eventBus().publish(events::Event{events::EventType::AgentSocialAction,
                                               payload,
                                               world.currentTick(),
                                               world.currentTimeSeconds()});
    };

    // ---- [0] feed-kin (D): give surplus energy to the nearest close relative.
    if (feed_enabled_ && triggered(0)) {
        feed_attempts.fetch_add(1, std::memory_order_relaxed);
        const float self_energy = self->energy();
        if (self_energy >= feed_min_surplus_) {  // only share when I'm well-fed
            Agent* nearest_kin = nullptr;
            float best_d2 = r2;
            for (auto* other : agent_layer->agents()) {
                if (other == nullptr || !other->alive() || other->id() == self->id()) {
                    continue;
                }
                if (other->isInCave() && !self_in_cave) {
                    continue;
                }
                if (other->speciesId() != self->speciesId()) {
                    continue;
                }
                const ProtagonistBrain* ob = asProtagonistBrain(other->brain());
                if (ob == nullptr) {
                    continue;
                }
                const float d2 = Vec2::distanceSquared(other->position(), pos);
                if (d2 > r2) {
                    continue;
                }
                if (relatednessFromFingerprints(self_fp, ob->geneticFingerprint()) < kAllyRelatedness) {
                    continue;
                }
                if (d2 < best_d2) {
                    best_d2 = d2;
                    nearest_kin = other;
                }
            }
            if (nearest_kin != nullptr) {
                const float give = std::min(feed_amount_, self_energy - 1.0f);
                if (give > 0.0f) {
                    const float target_energy_before = nearest_kin->energy();
                    self->setEnergy(self_energy - give);
                    nearest_kin->setEnergy(target_energy_before + give);
                    feed_successes.fetch_add(1, std::memory_order_relaxed);
                    const float relatedness = relatednessFromFingerprints(
                        self_fp,
                        asProtagonistBrain(nearest_kin->brain())->geneticFingerprint());
                    publish_action(0, nearest_kin, give, relatedness, self_energy, target_energy_before);
                }
            }
        }
    }

    // ---- [1] mark-territory (E): drop/refresh my own scent-mark on the ground
    // here. Real effect recorded in TerritoryMarkLayer, real energy cost, with
    // causal gates: needs a minimum energy to spend, and re-marking on top of an
    // existing owned mark refreshes it instead of spamming duplicates.
    if (mark_enabled_ && triggered(1)) {
        mark_attempts.fetch_add(1, std::memory_order_relaxed);
        auto* territory = world.getLayer<TerritoryMarkLayer>();
        const float self_energy = self->energy();
        if (territory != nullptr && self_energy >= mark_min_energy_ && !self_fp.empty()) {
            if (territory->placeOrRefresh(pos, self_fp)) {
                self->setEnergy(self_energy - mark_energy_cost_);
                mark_successes.fetch_add(1, std::memory_order_relaxed);
                publish_action(1, nullptr, mark_energy_cost_, 0.0f, self_energy, 0.0f);
            }
        }
    }

    // ---- [2] evict-intruder (E): shove the nearest non-kin off land I hold.
    // "Land I hold" = my colony base OR territory I've marked as mine. This is
    // the payoff that makes marking matter: mark ground -> you can defend it.
    if (evict_enabled_ && triggered(2)) {
        evict_attempts.fetch_add(1, std::memory_order_relaxed);
        const auto* base = world.getLayer<BaseLayer>();
        const auto* territory = world.getLayer<TerritoryMarkLayer>();
        const auto inMyLand = [&](Vec2 p) {
            if (base != nullptr && base->inBase(p)) {
                return true;
            }
            if (territory != nullptr && !self_fp.empty() &&
                territory->inOwnedTerritory(p, self_fp)) {
                return true;
            }
            return false;
        };
        if (inMyLand(pos)) {
            Agent* nearest_intruder = nullptr;
            float best_d2 = r2;
            for (auto* other : agent_layer->agents()) {
                if (other == nullptr || !other->alive() || other->id() == self->id()) {
                    continue;
                }
                if (!inMyLand(other->position())) {
                    continue;  // intruder must be standing on land I hold
                }
                // Non-kin = a co-species protagonist below the ally threshold, or
                // anything that isn't a co-species protagonist at all (predator,
                // prey, other species).
                bool non_kin = true;
                const ProtagonistBrain* ob = asProtagonistBrain(other->brain());
                if (ob != nullptr && other->speciesId() == self->speciesId() && !self_fp.empty()) {
                    non_kin = relatednessFromFingerprints(self_fp, ob->geneticFingerprint()) < kAllyRelatedness;
                }
                if (!non_kin) {
                    continue;
                }
                const float d2 = Vec2::distanceSquared(other->position(), pos);
                if (d2 > r2) {
                    continue;
                }
                if (d2 < best_d2) {
                    best_d2 = d2;
                    nearest_intruder = other;
                }
            }
            if (nearest_intruder != nullptr) {
                // Push outward: away from the base center when the intruder is in
                // my base, otherwise directly away from me (the defender) on the
                // marked ground.
                const float actor_energy_before = self->energy();
                const float target_energy_before = nearest_intruder->energy();
                Vec2 repel_center = pos;
                if (base != nullptr && base->inBase(nearest_intruder->position())) {
                    repel_center = base->baseCenter();
                }
                Vec2 dir = nearest_intruder->position() - repel_center;
                if (dir.lengthSquared() < 1.0e-8f) {
                    dir = Vec2{1.0f, 0.0f};
                }
                const Vec2 intruder_pos = nearest_intruder->position();
                const Vec2 newpos = intruder_pos + dir.normalized() * evict_push_;
                nearest_intruder->setPosition(newpos);
                evict_successes.fetch_add(1, std::memory_order_relaxed);
                float relatedness = 0.0f;
                if (const ProtagonistBrain* ob = asProtagonistBrain(nearest_intruder->brain()); ob != nullptr) {
                    relatedness = relatednessFromFingerprints(self_fp, ob->geneticFingerprint());
                }
                publish_action(2, nearest_intruder, evict_push_, relatedness, actor_energy_before, target_energy_before);
            }
        }
    }
    for (std::size_t i = 0; i < previous_outputs_.size() && i < outputs.size(); ++i) {
        previous_outputs_[i] = outputs[i];
    }

}

}  // namespace neuro::routes::protagonist
