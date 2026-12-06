#include "capability/GoalAwareDropCapability.h"

#include "brain/GoalMemory.h"
#include "brain/ProtagonistBrain.h"
#include "core/agent/Agent.h"
#include "core/events/EventBus.h"
#include "core/events/EventPayloads.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/object/ObjectLayer.h"
#include "core/world/layers/AgentLayer.h"

#include <algorithm>

namespace neuro::routes::protagonist {

namespace {

bool shouldHoldLogisticsMaterial(const Agent& agent, const MovableObject& object) {
    if (object.type != ObjectType::Stick && object.type != ObjectType::Stone) {
        return false;
    }

    const auto* brain = dynamic_cast<const ProtagonistBrain*>(&agent.brain());
    if (brain == nullptr) {
        return false;
    }

    switch (brain->goalMemory().currentGoal()) {
        case GoalType::GatherStick:
        case GoalType::GatherStone:
        case GoalType::BuildWorksite:
            return true;
        default:
            return false;
    }
}

}  // namespace

GoalAwareDropCapability::GoalAwareDropCapability(float energy_cost, float action_cooldown_seconds, float heavy_commitment_seconds)
    : energy_cost_(energy_cost),
      action_cooldown_seconds_(std::max(0.0f, action_cooldown_seconds)),
      heavy_commitment_seconds_(std::max(0.0f, heavy_commitment_seconds)) {}

void GoalAwareDropCapability::apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) {
    (void)dt;
    if (outputs.empty() || outputs[0] < 0.5f) {
        return;
    }

    auto* concrete = dynamic_cast<Agent*>(&agent);
    if (concrete == nullptr || !concrete->isCarrying()) {
        return;
    }
    if (world.currentTimeSeconds() < next_allowed_time_seconds_) {
        return;
    }

    auto* obj_layer = world.getLayer<ObjectLayer>();
    if (obj_layer == nullptr) {
        return;
    }

    auto* obj = obj_layer->findById(concrete->carriedObject());
    if (obj == nullptr) {
        concrete->setCarriedObject(0);
        return;
    }
    const bool collective = obj->heavy || obj->carriers_required > 1;
    if (collective && obj->carried_since_seconds >= 0.0
        && world.currentTimeSeconds() - obj->carried_since_seconds < heavy_commitment_seconds_) {
        return;
    }
    if (!collective && shouldHoldLogisticsMaterial(*concrete, *obj)) {
        return;
    }
    if (collective) {
        auto* agent_layer = world.getLayer<AgentLayer>();
        std::size_t carrier_count = 0;
        if (agent_layer != nullptr) {
            for (auto* carrier : agent_layer->agents()) {
                if (carrier != nullptr && carrier->alive() && carrier->carriedObject() == obj->id) {
                    ++carrier_count;
                }
            }
        }
        concrete->setCarriedObject(0);
        concrete->setEnergy(concrete->energy() - energy_cost_);
        next_allowed_time_seconds_ = world.currentTimeSeconds() + action_cooldown_seconds_;
        if (carrier_count > obj->carriers_required) {
            return;
        }
        if (agent_layer != nullptr) {
            for (auto* carrier : agent_layer->agents()) {
                if (carrier != nullptr && carrier->carriedObject() == obj->id) {
                    carrier->setCarriedObject(0);
                }
            }
        }
    } else {
        concrete->setCarriedObject(0);
        concrete->setEnergy(concrete->energy() - energy_cost_);
        next_allowed_time_seconds_ = world.currentTimeSeconds() + action_cooldown_seconds_;
    }

    obj->pos = agent.position();
    obj->velocity = agent.velocity() * 2.0f;
    obj->carried = false;
    world.eventBus().publish(events::Event{events::EventType::ObjectDropped,
                                           events::ObjectDropped{agent.id(), obj->id},
                                           world.currentTick(),
                                           world.currentTimeSeconds()});
}

}  // namespace neuro::routes::protagonist
