#include "capability/NurseryPickUpCapability.h"

#include "core/agent/Agent.h"
#include "core/events/EventBus.h"
#include "core/events/EventPayloads.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/AgentLayer.h"
#include "core/world/layers/object/ObjectLayer.h"
#include "world/BaseLayer.h"
#include "world/CollectiveCarriageLayer.h"
#include "world/WorksiteLayer.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace neuro::routes::protagonist {

namespace {

std::vector<Agent*> heavyPickupHelpers(Agent* concrete,
                                       const MovableObject& object,
                                       AgentLayer* agent_layer,
                                       float pick_radius) {
    std::vector<Agent*> candidates;
    if (!object.heavy || object.carriers_required <= 1 || agent_layer == nullptr) {
        return candidates;
    }

    const float radius = pick_radius * 1.5f;
    const float radius_sq = radius * radius;
    for (Agent* a : agent_layer->agents()) {
        if (a == concrete || a == nullptr || !a->alive() || a->isCarrying() || a->archetypeTag() != 0) {
            continue;
        }
        if (Vec2::distanceSquared(a->position(), object.pos) <= radius_sq) {
            candidates.push_back(a);
        }
    }
    std::sort(candidates.begin(), candidates.end(), [&](const Agent* lhs, const Agent* rhs) {
        return Vec2::distanceSquared(lhs->position(), object.pos)
            < Vec2::distanceSquared(rhs->position(), object.pos);
    });

    const std::size_t needed = object.carriers_required - 1;
    if (candidates.size() < needed) {
        return {};
    }

    const float formation_radius = CollectiveCarriageLayer::kBreakRadius * 0.75f;
    const float formation_radius_sq = formation_radius * formation_radius;
    const auto validFormation = [&](const std::vector<Agent*>& team) {
        Vec2 centroid = concrete->position();
        for (const auto* helper : team) {
            centroid += helper->position();
        }
        centroid /= static_cast<float>(team.size() + 1);
        if (Vec2::distanceSquared(concrete->position(), centroid) > formation_radius_sq) {
            return false;
        }
        for (const auto* helper : team) {
            if (Vec2::distanceSquared(helper->position(), centroid) > formation_radius_sq) {
                return false;
            }
        }
        return true;
    };

    // Usually only one helper is required. Search combinations rather than
    // committing to the nearest helper: the nearest candidate can be on the
    // wrong side of the lifter while a slightly farther one forms a valid team.
    const std::size_t searchable = std::min(candidates.size(), std::size_t(10));
    std::vector<Agent*> chosen;
    const auto search = [&](auto&& self, std::size_t start_index) -> bool {
        if (chosen.size() == needed) {
            return validFormation(chosen);
        }
        for (std::size_t i = start_index; i < searchable; ++i) {
            chosen.push_back(candidates[i]);
            if (self(self, i + 1)) {
                return true;
            }
            chosen.pop_back();
        }
        return false;
    };
    if (!search(search, 0)) {
        return {};
    }
    return chosen;
}

bool canCoordinateHeavyPickup(Agent* concrete, const MovableObject& object, AgentLayer* agent_layer, float pick_radius) {
    if (!object.heavy || object.carriers_required <= 1) {
        return true;
    }
    return heavyPickupHelpers(concrete, object, agent_layer, pick_radius).size() >= object.carriers_required - 1;
}

}  // namespace

NurseryPickUpCapability::NurseryPickUpCapability(float pick_radius, float energy_cost, float action_cooldown_seconds)
    : pick_radius_(pick_radius),
      energy_cost_(energy_cost),
      action_cooldown_seconds_(std::max(0.0f, action_cooldown_seconds)) {}

void NurseryPickUpCapability::apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) {
    (void)dt;
    if (outputs.empty() || outputs[0] < 0.5f) {
        return;
    }

    auto* concrete = dynamic_cast<Agent*>(&agent);
    if (concrete == nullptr || concrete->isCarrying()) {
        return;
    }
    if (world.currentTimeSeconds() < next_allowed_time_seconds_) {
        return;
    }

    auto* obj_layer = world.getLayer<ObjectLayer>();
    const auto* base = world.getLayer<BaseLayer>();
    const auto* worksite = world.getLayer<WorksiteLayer>();
    auto* agent_layer = world.getLayer<AgentLayer>();
    if (obj_layer == nullptr) {
        return;
    }

    const auto nearby = obj_layer->nearestObjects(agent.position(), pick_radius_);
    if (nearby.empty()) {
        return;
    }

    const bool allow_stockpile_pickup = worksite != nullptr && worksite->activeSiteCount() > 0;
    const MovableObject* selected = nullptr;
    for (const auto* candidate : nearby) {
        if (candidate == nullptr) {
            continue;
        }
        const bool in_stockpile = base != nullptr && base->inStockpile(candidate->pos);
        if (in_stockpile && !allow_stockpile_pickup && candidate->type != ObjectType::Spear) {
            continue;
        }
        if (candidate->heavy && canCoordinateHeavyPickup(concrete, *candidate, agent_layer, pick_radius_)) {
            selected = candidate;
            break;
        }
    }
    if (selected == nullptr) {
        for (const auto* candidate : nearby) {
            if (candidate == nullptr) {
                continue;
            }
            const bool in_stockpile = base != nullptr && base->inStockpile(candidate->pos);
            if (in_stockpile && !allow_stockpile_pickup && candidate->type != ObjectType::Spear) {
                continue;
            }
            if (candidate->heavy && !canCoordinateHeavyPickup(concrete, *candidate, agent_layer, pick_radius_)) {
                continue;
            }
            selected = candidate;
            break;
        }
    }
    if (selected == nullptr) {
        return;
    }

    auto* obj = obj_layer->findById(selected->id);
    if (obj == nullptr) {
        return;
    }

    if (!canCoordinateHeavyPickup(concrete, *obj, agent_layer, pick_radius_)) {
        return;
    }

    obj->carried = true;
    obj->carried_since_seconds = world.currentTimeSeconds();
    concrete->setCarriedObject(obj->id);
    concrete->setEnergy(concrete->energy() - energy_cost_);
    if (obj->heavy && obj->carriers_required > 1) {
        for (Agent* helper : heavyPickupHelpers(concrete, *obj, agent_layer, pick_radius_)) {
            helper->setCarriedObject(obj->id);
            helper->setEnergy(helper->energy() - energy_cost_ * 0.5f);
        }
    }
    next_allowed_time_seconds_ = world.currentTimeSeconds() + action_cooldown_seconds_;
    // L2.7 v13 HRL sub-reward: GatherStick (GoalType=3) / GatherStone (4).
    // Retrieval from the base stockpile or a completed Storage depot is logistics,
    // not new gathering, so it must not retrigger dense gather rewards.
    const bool retrieval_from_stock = (base != nullptr && base->inStockpile(obj->pos))
        || (worksite != nullptr && worksite->buildingAt(obj->pos, BuildingType::Storage).has_value());
    if (!retrieval_from_stock
        && (obj->type == ObjectType::Stick || obj->type == ObjectType::Stone)
        && gather_credited_object_ids_.insert(obj->id).second) {
        if (obj->type == ObjectType::Stick) {
            concrete->noteGoalCompletion(3);
        } else {
            concrete->noteGoalCompletion(4);
        }
    }
    world.eventBus().publish(events::Event{events::EventType::ObjectPickedUp,
                                           events::ObjectPickedUp{agent.id(), obj->id, obj->pos, static_cast<std::uint8_t>(obj->type)},
                                           world.currentTick(),
                                           world.currentTimeSeconds()});
}

}  // namespace neuro::routes::protagonist
