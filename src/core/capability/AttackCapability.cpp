#include "core/capability/AttackCapability.h"

#include "core/agent/Agent.h"
#include "core/events/EventBus.h"
#include "core/events/EventPayloads.h"
#include "core/interfaces/IAgent.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/AgentLayer.h"
#include "core/world/layers/object/ObjectLayer.h"
#include "core/world/layers/terrain/TerrainLayer.h"

#include <algorithm>
#include <cmath>

namespace neuro {

AttackCapability::AttackCapability(float attack_range,
                                   float damage_factor,
                                   float energy_transfer_rate,
                                   float attack_cost,
                                   float attack_threshold,
                                   bool exclude_same_archetype,
                                   float group_defense_radius,
                                   float group_defense_per_ally,
                                   float group_defense_max_reduction,
                                   float pack_hunt_radius,
                                   float pack_hunt_base_mult,
                                   float pack_hunt_per_predator,
                                   float pack_hunt_max_mult)
    : attack_range_(attack_range),
      damage_factor_(damage_factor),
      energy_transfer_rate_(energy_transfer_rate),
      attack_cost_(attack_cost),
      attack_threshold_(attack_threshold),
      exclude_same_archetype_(exclude_same_archetype),
      group_defense_radius_(group_defense_radius),
      group_defense_per_ally_(group_defense_per_ally),
      group_defense_max_reduction_(group_defense_max_reduction),
      pack_hunt_radius_(pack_hunt_radius),
      pack_hunt_base_mult_(pack_hunt_base_mult),
      pack_hunt_per_predator_(pack_hunt_per_predator),
      pack_hunt_max_mult_(pack_hunt_max_mult) {}

std::size_t AttackCapability::consumedOutputs() const {
    return 3;
}

void AttackCapability::apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) {
    if (outputs.size() != 3) return;

    const float intensity = outputs[0];
    if (intensity < attack_threshold_) return;

    const float attack_dx = outputs[1];
    const float attack_dy = outputs[2];
    const float dir_len = std::sqrt(attack_dx * attack_dx + attack_dy * attack_dy);
    if (dir_len < 0.01f) return;

    const Vec2 attack_dir{attack_dx / dir_len, attack_dy / dir_len};
    const auto& pos = agent.position();

    auto* agent_layer = world.getLayer<AgentLayer>();
    if (agent_layer == nullptr) return;

    // L2.7 v13 Detail #1+#6: weapon bonus in melee. If the attacker
    // is carrying an object, the object type multiplies damage:
    //   Spear x1.6 (forged tool, primary melee weapon)
    //   Stone x1.3 (improvised weapon)
    //   Stick x1.1 (small bonus over bare hands)
    // Without this the v9 craft chain (chop->carry->craft spear) had
    // zero melee benefit, so the network had no reason to invest in
    // the spear loop.
    float weapon_mult = 1.0f;
    if (auto* attacker_concrete = dynamic_cast<Agent*>(&agent);
        attacker_concrete != nullptr && attacker_concrete->isCarrying()) {
        if (auto* objects = world.getLayer<ObjectLayer>(); objects != nullptr) {
            if (const auto* carried = objects->findById(attacker_concrete->carriedObject()); carried != nullptr) {
                switch (carried->type) {
                    case ObjectType::Spear: weapon_mult = 1.6f; break;
                    case ObjectType::Stone: weapon_mult = 1.3f; break;
                    case ObjectType::Stick: weapon_mult = 1.1f; break;
                    default: break;
                }
            }
        }
    }
    const float damage = intensity * damage_factor_ * weapon_mult * dt;
    float total_damage_dealt = 0.0f;

    const auto* terrain = world.getLayer<TerrainLayer>();
    bool attacker_in_cave = false;
    if (terrain != nullptr) {
        if (const auto* attacker = dynamic_cast<const Agent*>(&agent)) {
            attacker_in_cave = !attacker->isAerial() && terrain->inCave(pos.x, pos.y);
        }
    }

    for (auto* other : agent_layer->agents()) {
        if (other->id() == agent.id()) continue;
        if (!other->alive()) continue;

        const auto& other_pos = other->position();
        const auto* other_concrete = dynamic_cast<const Agent*>(other);
        if (exclude_same_archetype_ && other_concrete != nullptr) {
            if (const auto* attacker = dynamic_cast<const Agent*>(&agent);
                attacker != nullptr && other_concrete->archetypeTag() == attacker->archetypeTag()) {
                continue;
            }
        }
        if (terrain != nullptr) {
            const bool target_in_cave = other_concrete != nullptr && !other_concrete->isAerial()
                && terrain->inCave(other_pos.x, other_pos.y);
            if (target_in_cave) {
                if (!attacker_in_cave) continue;
                if (!terrain->sameCaveRegion(pos, other_pos)) continue;
            }
        }
        const Vec2 diff{other_pos.x - pos.x, other_pos.y - pos.y};
        const float dist = std::sqrt(diff.x * diff.x + diff.y * diff.y);
        if (dist > attack_range_) continue;

        const Vec2 dir_to_other{diff.x / (dist + 0.001f), diff.y / (dist + 0.001f)};
        const float dot = attack_dir.x * dir_to_other.x + attack_dir.y * dir_to_other.y;
        if (dot < 0.3f) continue;

        // Prey group defense, victim-centric: same-archetype allies near the
        // victim blunt melee the same way they blunt predator hunting, so
        // attackers cannot bypass herd protection through the melee channel.
        float victim_defense_mult = 1.0f;
        if (group_defense_radius_ > 0.0f && group_defense_per_ally_ > 0.0f
            && group_defense_max_reduction_ > 0.0f && other_concrete != nullptr) {
            int defenders = 0;
            const float radius_sq = group_defense_radius_ * group_defense_radius_;
            for (const auto* ally : agent_layer->agents()) {
                if (ally == other || ally == &agent || !ally->alive()) continue;
                const auto* ally_concrete = dynamic_cast<const Agent*>(ally);
                if (ally_concrete == nullptr
                    || ally_concrete->archetypeTag() != other_concrete->archetypeTag()) continue;
                const float adx = ally->position().x - other_pos.x;
                const float ady = ally->position().y - other_pos.y;
                if (adx * adx + ady * ady <= radius_sq) ++defenders;
            }
            const float reduction = std::min(group_defense_max_reduction_,
                                             group_defense_per_ally_ * static_cast<float>(defenders));
            victim_defense_mult = std::max(0.0f, 1.0f - reduction);
        }
        float pack_hunt_mult = 1.0f;
        if (pack_hunt_radius_ > 0.0f && other_concrete != nullptr
            && other_concrete->archetypeTag() == 1) {
            int engaging_predators = 0;
            const float pr_sq = pack_hunt_radius_ * pack_hunt_radius_;
            for (const auto* pred : agent_layer->agents()) {
                if (pred == &agent || !pred->alive() || !pred->isPredator()) continue;
                const float pdx = pred->position().x - other->position().x;
                const float pdy = pred->position().y - other->position().y;
                if (pdx * pdx + pdy * pdy <= pr_sq) ++engaging_predators;
            }
            pack_hunt_mult = std::min(pack_hunt_max_mult_,
                pack_hunt_base_mult_ + pack_hunt_per_predator_ * static_cast<float>(engaging_predators));
        }
        const float victim_damage = damage * victim_defense_mult * pack_hunt_mult;

        const float prev_energy = other->energy();
        other->setEnergy(prev_energy - victim_damage);
        total_damage_dealt += victim_damage;
        // Two-stage prey flee: note last combat damage on the victim.
        if (auto* victim = dynamic_cast<Agent*>(other)) {
            victim->noteDamageReceived(world.currentTimeSeconds());
        }

        const float gained = victim_damage * energy_transfer_rate_;
        agent.setEnergy(agent.energy() + gained);

        world.eventBus().publish(events::Event{
            events::EventType::AgentAttacked,
            events::AgentAttacked{agent.id(), other->id(), victim_damage},
            world.currentTick()});

        if (auto* attacker = dynamic_cast<Agent*>(&agent)) {
            attacker->noteDamageDealt(victim_damage);
        }

        if (other->energy() <= 0.0f && prev_energy > 0.0f) {
            if (auto* attacker = dynamic_cast<Agent*>(&agent)) {
                attacker->noteKill();
            }
        }
    }

    if (total_damage_dealt > 0.0f) {
        agent.setEnergy(agent.energy() - attack_cost_ * dt);
    }
}

const char* AttackCapability::name() const {
    return "attack";
}

}  // namespace neuro
