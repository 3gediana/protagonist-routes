#include "world/CollectiveCarriageLayer.h"

#include "core/agent/Agent.h"
#include "core/events/EventBus.h"
#include "core/events/EventPayloads.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/AgentLayer.h"
#include "core/world/layers/object/ObjectLayer.h"

#include <algorithm>
#include <unordered_map>
#include <vector>

namespace neuro::routes::protagonist {

namespace {

Vec2 centroidOf(const std::vector<Agent*>& carriers) {
    Vec2 sum{0.0f, 0.0f};
    for (const auto* agent : carriers) {
        sum += agent->position();
    }
    return carriers.empty() ? sum : sum / static_cast<float>(carriers.size());
}

Vec2 meanVelocityOf(const std::vector<Agent*>& carriers) {
    Vec2 sum{0.0f, 0.0f};
    for (const auto* agent : carriers) {
        sum += agent->velocity();
    }
    return carriers.empty() ? sum : sum / static_cast<float>(carriers.size());
}

void releaseCarriers(IWorld& world,
                     MovableObject& object,
                     const std::vector<Agent*>& carriers) {
    object.pos = centroidOf(carriers);
    object.velocity = kZeroVec2;
    object.carried = false;
    for (auto* agent : carriers) {
        agent->setCarriedObject(0);
    }
    if (!carriers.empty()) {
        world.eventBus().publish(events::Event{
            events::EventType::ObjectDropped,
            events::ObjectDropped{carriers.front()->id(), object.id},
            world.currentTick(),
            world.currentTimeSeconds()});
    }
}

}  // namespace

void CollectiveCarriageLayer::onAttach(IWorld& world) {
    agents_ = world.getLayer<AgentLayer>();
    objects_ = world.getLayer<ObjectLayer>();
}

void CollectiveCarriageLayer::tick(IWorld& world, float dt) {
    if (agents_ == nullptr || objects_ == nullptr) {
        return;
    }

    std::unordered_map<ObjectId, std::vector<Agent*>> carriers_by_object;
    for (auto* agent : agents_->agents()) {
        if (agent == nullptr || !agent->alive() || !agent->isCarrying()) {
            continue;
        }
        auto* object = objects_->findById(agent->carriedObject());
        if (object == nullptr) {
            agent->setCarriedObject(0);
            continue;
        }
        carriers_by_object[object->id].push_back(agent);
    }

    for (auto& [object_id, carriers] : carriers_by_object) {
        auto* object = objects_->findById(object_id);
        if (object == nullptr || carriers.empty()) {
            continue;
        }
        object->carried = true;
        const std::size_t required = object->carriers_required == 0 ? 1 : object->carriers_required;
        const bool collective = object->heavy || required > 1;
        if (!collective) {
            object->pos = carriers.front()->position();
            object->velocity = carriers.front()->velocity();
            for (std::size_t i = 1; i < carriers.size(); ++i) {
                carriers[i]->setCarriedObject(0);
            }
            continue;
        }

        if (carriers.size() < required) {
            releaseCarriers(world, *object, carriers);
            continue;
        }

        const Vec2 centroid = centroidOf(carriers);
        bool broken = false;
        for (const auto* agent : carriers) {
            if (Vec2::distanceSquared(agent->position(), centroid) > break_radius_ * break_radius_) {
                broken = true;
                break;
            }
        }
        if (broken) {
            releaseCarriers(world, *object, carriers);
            continue;
        }

        const Vec2 mean_velocity = meanVelocityOf(carriers);
        const float coupling = std::min(1.0f, 4.0f * dt);
        for (auto* agent : carriers) {
            const Vec2 desired = mean_velocity + (centroid - agent->position()) * 1.2f;
            agent->setVelocity(agent->velocity() + (desired - agent->velocity()) * coupling);
        }
        object->pos = centroid;
        object->velocity = mean_velocity;
    }
}

}  // namespace neuro::routes::protagonist
