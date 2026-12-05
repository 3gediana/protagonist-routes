#include "core/agent/Agent.h"
#include "core/brain/neat/NeatBrain.h"
#include "core/brain/neat/NeatGenome.h"
#include "core/world/World2D.h"
#include "core/world/layers/AgentLayer.h"
#include "world/BaseLayer.h"
#include "world/NurseryLogisticsLayer.h"

#include <gtest/gtest.h>

#include <memory>
#include <vector>

namespace {

using neuro::Agent;
using neuro::AgentId;
using neuro::AgentLayer;
using neuro::ConnectionGene;
using neuro::GenomeId;
using neuro::NeatBrain;
using neuro::NeatGenome;
using neuro::NodeGene;
using neuro::NodeGeneType;
using neuro::NodeId;
using neuro::ObjectId;
using neuro::ObjectLayer;
using neuro::ObjectType;
using neuro::Vec2;
using neuro::World2D;
using neuro::WorldId;
using neuro::routes::protagonist::BaseLayer;
using neuro::routes::protagonist::NurseryLogisticsLayer;

std::unique_ptr<NeatGenome> makeTinyGenome() {
    std::vector<NodeGene> nodes{
        NodeGene{static_cast<NodeId>(1), NodeGeneType::Input, 0.0f, 1.0f, 1.0f},
        NodeGene{static_cast<NodeId>(2), NodeGeneType::Output, 0.0f, 1.0f, 1.0f},
    };
    std::vector<ConnectionGene> connections{
        ConnectionGene{static_cast<NodeId>(1), static_cast<NodeId>(2), 0.1f, true, neuro::kInvalidInnovationId},
    };
    return std::make_unique<NeatGenome>(GenomeId{1}, 1, 1, std::move(nodes), std::move(connections), 1.0f);
}

}  // namespace

TEST(NurseryLogistics, RetrievedCreditedObjectIsNotRedepositedOrCreditedAgain) {
    auto genome = makeTinyGenome();
    auto brain = std::make_unique<NeatBrain>(*genome);

    World2D world(WorldId{1}, Vec2{60.0f, 60.0f});
    world.addLayer(std::make_unique<BaseLayer>(Vec2{30.0f, 30.0f}, 15.0f, 5.0f, 4.0f, 8.0f, -8.0f));
    world.addLayer(std::make_unique<ObjectLayer>(Vec2{60.0f, 60.0f}, 0));
    world.addLayer(std::make_unique<AgentLayer>(0.0f, 0.0f, 1));
    auto logistics_owned = std::make_unique<NurseryLogisticsLayer>(1.0f, 1.0f, 2.0f, 7u);
    auto* logistics = logistics_owned.get();
    world.addLayer(std::move(logistics_owned));

    auto* base = world.getLayer<BaseLayer>();
    auto* objects = world.getLayer<ObjectLayer>();
    auto* agents = world.getLayer<AgentLayer>();
    const ObjectId object_id = objects->nextId();
    objects->objects().push_back(neuro::MovableObject{
        object_id, Vec2{5.0f, 5.0f}, Vec2{0.0f, 0.0f}, 1.0f, ObjectType::Stick, false, false, 1});

    auto agent_owned = std::make_unique<Agent>(
        AgentId{1}, genome->id(), std::move(brain), base->stockpileCenter(), 100.0f, 20, 1.0f);
    auto* agent = agent_owned.get();
    agents->addAgent(std::move(agent_owned), world);

    auto* object = objects->findById(object_id);
    object->carried = true;
    agent->setCarriedObject(object_id);
    logistics->tick(world, 0.1f);

    EXPECT_FALSE(agent->isCarrying());
    EXPECT_FALSE(object->carried);
    EXPECT_EQ(logistics->totalDeposits(), 1u);
    EXPECT_EQ(logistics->stockpiledCount(ObjectType::Stick), 1u);

    ASSERT_TRUE(logistics->consumeStockpiledObject(ObjectType::Stick));
    agent->setCarriedObject(object_id);
    agent->setPosition(base->stockpileCenter());
    logistics->tick(world, 0.1f);

    EXPECT_TRUE(agent->isCarrying());
    EXPECT_TRUE(object->carried);
    EXPECT_EQ(logistics->stockpiledCount(ObjectType::Stick), 0u);
    EXPECT_EQ(logistics->totalDeposits(), 1u);

    object->carried = false;
    object->pos = base->stockpileCenter();
    agent->setCarriedObject(0);
    logistics->tick(world, 0.1f);

    EXPECT_EQ(logistics->stockpiledCount(ObjectType::Stick), 1u);
    EXPECT_EQ(logistics->totalDeposits(), 1u);
}
