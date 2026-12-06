#include "core/agent/Agent.h"
#include "core/brain/fixed/FixedTopologyBrain.h"
#include "core/brain/fixed/FixedTopologyGenome.h"
#include "core/events/EventBus.h"
#include "core/events/EventPayloads.h"
#include "core/world/World2D.h"
#include "core/world/layers/AgentLayer.h"
#include "core/world/layers/object/ObjectLayer.h"
#include "capability/NurseryPickUpCapability.h"
#include "world/WorksiteLayer.h"

#include <gtest/gtest.h>

#include <memory>
#include <vector>

namespace {

using neuro::AgentId;
using neuro::FixedTopologyBrain;
using neuro::FixedTopologyGenome;
using neuro::GenomeId;
using neuro::Vec2;
using neuro::events::Event;
using neuro::events::EventType;
using neuro::events::WorksiteMaterialDeposited;
using neuro::routes::protagonist::BuildingType;
using neuro::routes::protagonist::WorksiteLayer;

std::unique_ptr<neuro::Agent> makeStubAgent(AgentId id, Vec2 pos) {
    FixedTopologyGenome g{GenomeId{static_cast<std::uint64_t>(id.value)}, 4, 4, 4};
    auto brain = std::make_unique<FixedTopologyBrain>(g);
    return std::make_unique<neuro::Agent>(
        id,
        GenomeId{static_cast<std::uint64_t>(id.value)},
        std::move(brain),
        pos,
        /*energy=*/1000.0f);
}

}  // namespace

TEST(WorksiteStorageDepot, DepositsRemainPhysicallyRetrievableAndCreditedOnce) {
    using namespace neuro;

    World2D world(WorldId{1}, Vec2{50.0f, 50.0f});
    world.addLayer(std::make_unique<ObjectLayer>(Vec2{50.0f, 50.0f}, 0));
    world.addLayer(std::make_unique<AgentLayer>(-1.0e9f, 0.0f));

    auto worksite_owned = std::make_unique<WorksiteLayer>(
        /*site_count=*/0,
        /*spawn_radius=*/6.0f,
        /*interaction_radius=*/5.0f,
        /*required_sticks=*/0,
        /*required_stones=*/0,
        /*assembly_rate=*/0.10f,
        /*shelter_energy_bonus=*/0.0f,
        /*seed=*/1u);
    auto* worksites = worksite_owned.get();
    world.addLayer(std::move(worksite_owned));
    worksites->spawnCompletedAt(Vec2{25.0f, 25.0f}, BuildingType::Storage);

    auto* objects = world.getLayer<ObjectLayer>();
    auto* agents = world.getLayer<AgentLayer>();
    const ObjectId object_id = objects->nextId();
    objects->objects().push_back(MovableObject{
        object_id, Vec2{5.0f, 5.0f}, Vec2{0.0f, 0.0f}, 1.0f, ObjectType::Stick, false, false, 1});

    auto agent_owned = makeStubAgent(AgentId{1}, Vec2{25.0f, 25.0f});
    auto* agent = agent_owned.get();
    agents->addAgent(std::move(agent_owned), world);

    std::vector<WorksiteMaterialDeposited> deposits;
    world.eventBus().subscribe(EventType::WorksiteMaterialDeposited, [&](const Event& evt) {
        deposits.push_back(evt.payloadAs<WorksiteMaterialDeposited>());
    });

    auto* object = objects->findById(object_id);
    object->carried = true;
    agent->setCarriedObject(object_id);
    worksites->tick(world, 0.1f);
    world.eventBus().flush();

    ASSERT_EQ(deposits.size(), 1u);
    EXPECT_TRUE(deposits[0].net_new_storage_deposit);
    EXPECT_FALSE(agent->isCarrying());
    EXPECT_FALSE(object->carried);
    EXPECT_LE(Vec2::distanceSquared(object->pos, Vec2{25.0f, 25.0f}), 25.0f);
    EXPECT_EQ(worksites->totalStorageSticks(), 1u);

    object->carried = true;
    agent->setCarriedObject(object_id);
    agent->setPosition(Vec2{25.0f, 25.0f});
    worksites->tick(world, 0.1f);
    world.eventBus().flush();

    EXPECT_EQ(deposits.size(), 1u);
    EXPECT_TRUE(agent->isCarrying());
    EXPECT_TRUE(object->carried);
    EXPECT_EQ(worksites->totalStorageSticks(), 0u);

    agent->setPosition(Vec2{40.0f, 40.0f});
    worksites->tick(world, 0.1f);
    world.eventBus().flush();

    EXPECT_EQ(deposits.size(), 1u);
    EXPECT_TRUE(agent->isCarrying());
    EXPECT_TRUE(object->carried);
    EXPECT_EQ(worksites->totalStorageSticks(), 0u);

    agent->setPosition(Vec2{25.0f, 25.0f});
    worksites->tick(world, 0.1f);
    world.eventBus().flush();

    ASSERT_EQ(deposits.size(), 2u);
    EXPECT_FALSE(deposits[1].net_new_storage_deposit);
    EXPECT_FALSE(object->carried);
    EXPECT_EQ(worksites->totalStorageSticks(), 1u);
}


TEST(WorksiteStorageDepot, HeavyStoneContributesConfiguredUnits) {
    using namespace neuro;

    World2D world(WorldId{4}, Vec2{50.0f, 50.0f});
    world.addLayer(std::make_unique<ObjectLayer>(Vec2{50.0f, 50.0f}, 0));
    world.addLayer(std::make_unique<AgentLayer>(-1.0e9f, 0.0f));

    auto worksite_owned = std::make_unique<WorksiteLayer>(1, 0.0f, 5.0f, 0, 3, 0.10f, 0.0f, 1u);
    auto* worksites = worksite_owned.get();
    worksites->setHeavyStoneUnits(3);
    world.addLayer(std::move(worksite_owned));
    ASSERT_TRUE(worksites->activateNextDormant());
    const Vec2 site_pos = worksites->sites().front().position;

    auto* objects = world.getLayer<ObjectLayer>();
    auto* agents = world.getLayer<AgentLayer>();
    const ObjectId object_id = objects->nextId();
    objects->objects().push_back(MovableObject{
        object_id, site_pos, Vec2{0.0f, 0.0f}, 5.0f, ObjectType::Stone, true, true, 2});

    auto agent_owned = makeStubAgent(AgentId{3}, site_pos);
    auto* agent = agent_owned.get();
    agents->addAgent(std::move(agent_owned), world);
    agent->setCarriedObject(object_id);

    worksites->tick(world, 0.1f);
    world.eventBus().flush();

    EXPECT_EQ(worksites->sites().front().stored_stones, 3u);
    EXPECT_FALSE(agent->isCarrying());
}


TEST(WorksiteStorageDepot, HeavyFoundationRequiresHeavyStone) {
    using namespace neuro;

    World2D world(WorldId{5}, Vec2{50.0f, 50.0f});
    world.addLayer(std::make_unique<ObjectLayer>(Vec2{50.0f, 50.0f}, 0));
    world.addLayer(std::make_unique<AgentLayer>(-1.0e9f, 0.0f));

    auto worksite_owned = std::make_unique<WorksiteLayer>(1, 0.0f, 5.0f, 0, 0, 0.10f, 0.0f, 1u);
    auto* worksites = worksite_owned.get();
    worksites->setRequiredHeavyStones(1);
    world.addLayer(std::move(worksite_owned));
    ASSERT_TRUE(worksites->activateNextDormant());
    const Vec2 site_pos = worksites->sites().front().position;

    auto* objects = world.getLayer<ObjectLayer>();
    auto* agents = world.getLayer<AgentLayer>();
    const ObjectId light_id = objects->nextId();
    objects->objects().push_back(MovableObject{
        light_id, site_pos, Vec2{0.0f, 0.0f}, 1.6f, ObjectType::Stone, true, false, 1});
    auto light_agent_owned = makeStubAgent(AgentId{4}, site_pos);
    auto* light_agent = light_agent_owned.get();
    agents->addAgent(std::move(light_agent_owned), world);
    light_agent->setCarriedObject(light_id);
    worksites->tick(world, 0.1f);
    world.eventBus().flush();
    EXPECT_EQ(worksites->sites().front().stored_heavy_stones, 0u);
    EXPECT_FALSE(worksites->sites().front().completed);

    const ObjectId heavy_id = objects->nextId();
    objects->objects().push_back(MovableObject{
        heavy_id, site_pos, Vec2{0.0f, 0.0f}, 5.0f, ObjectType::Stone, true, true, 2});
    auto heavy_agent_owned = makeStubAgent(AgentId{5}, site_pos);
    auto* heavy_agent = heavy_agent_owned.get();
    agents->addAgent(std::move(heavy_agent_owned), world);
    heavy_agent->setCarriedObject(heavy_id);
    worksites->tick(world, 0.1f);
    world.eventBus().flush();
    EXPECT_EQ(worksites->sites().front().stored_heavy_stones, 1u);
}

TEST(WorksiteStorageDepot, RetrievalProtectionIsSourceStorageSpecific) {
    using namespace neuro;

    World2D world(WorldId{3}, Vec2{50.0f, 50.0f});
    world.addLayer(std::make_unique<ObjectLayer>(Vec2{50.0f, 50.0f}, 0));
    world.addLayer(std::make_unique<AgentLayer>(-1.0e9f, 0.0f));

    auto worksite_owned = std::make_unique<WorksiteLayer>(0, 6.0f, 5.0f, 0, 0, 0.10f, 0.0f, 1u);
    auto* worksites = worksite_owned.get();
    world.addLayer(std::move(worksite_owned));
    worksites->spawnCompletedAt(Vec2{25.0f, 25.0f}, BuildingType::Storage);
    worksites->spawnCompletedAt(Vec2{27.0f, 25.0f}, BuildingType::Storage);

    auto* objects = world.getLayer<ObjectLayer>();
    auto* agents = world.getLayer<AgentLayer>();
    const ObjectId object_id = objects->nextId();
    objects->objects().push_back(MovableObject{
        object_id, Vec2{5.0f, 5.0f}, Vec2{0.0f, 0.0f}, 1.0f, ObjectType::Stick, false, false, 1});

    auto agent_owned = makeStubAgent(AgentId{2}, Vec2{25.0f, 25.0f});
    auto* agent = agent_owned.get();
    agents->addAgent(std::move(agent_owned), world);

    std::vector<WorksiteMaterialDeposited> deposits;
    world.eventBus().subscribe(EventType::WorksiteMaterialDeposited, [&](const Event& evt) {
        deposits.push_back(evt.payloadAs<WorksiteMaterialDeposited>());
    });

    auto* object = objects->findById(object_id);
    object->carried = true;
    agent->setCarriedObject(object_id);
    worksites->tick(world, 0.1f);
    world.eventBus().flush();
    ASSERT_EQ(deposits.size(), 1u);
    ASSERT_EQ(deposits[0].worksite_id, 1u);

    object->pos = Vec2{21.5f, 25.0f};
    worksites->tick(world, 0.1f);
    world.eventBus().flush();

    object->carried = true;
    agent->setCarriedObject(object_id);
    agent->setPosition(Vec2{25.0f, 25.0f});
    worksites->tick(world, 0.1f);
    world.eventBus().flush();
    ASSERT_TRUE(agent->isCarrying());

    agent->setPosition(Vec2{31.0f, 25.0f});
    worksites->tick(world, 0.1f);
    world.eventBus().flush();

    ASSERT_EQ(deposits.size(), 2u);
    EXPECT_EQ(deposits[1].worksite_id, 2u);
    EXPECT_FALSE(agent->isCarrying());
    EXPECT_FALSE(object->carried);
}

TEST(WorksiteStorageDepot, OverlapPickupUsesOwningDepot) {
    using namespace neuro;

    World2D world(WorldId{4}, Vec2{50.0f, 50.0f});
    world.addLayer(std::make_unique<ObjectLayer>(Vec2{50.0f, 50.0f}, 0));
    world.addLayer(std::make_unique<AgentLayer>(-1.0e9f, 0.0f));

    auto worksite_owned = std::make_unique<WorksiteLayer>(0, 6.0f, 5.0f, 0, 0, 0.10f, 0.0f, 1u);
    auto* worksites = worksite_owned.get();
    world.addLayer(std::move(worksite_owned));
    worksites->spawnCompletedAt(Vec2{25.0f, 25.0f}, BuildingType::Storage);
    worksites->spawnCompletedAt(Vec2{27.0f, 25.0f}, BuildingType::Storage);

    auto* objects = world.getLayer<ObjectLayer>();
    auto* agents = world.getLayer<AgentLayer>();
    const ObjectId object_id = objects->nextId();
    objects->objects().push_back(MovableObject{
        object_id, Vec2{26.4f, 25.0f}, Vec2{0.0f, 0.0f}, 1.0f, ObjectType::Stick, false, false, 1});

    auto agent_owned = makeStubAgent(AgentId{3}, Vec2{26.4f, 25.0f});
    auto* agent = agent_owned.get();
    agents->addAgent(std::move(agent_owned), world);

    std::vector<WorksiteMaterialDeposited> deposits;
    world.eventBus().subscribe(EventType::WorksiteMaterialDeposited, [&](const Event& evt) {
        deposits.push_back(evt.payloadAs<WorksiteMaterialDeposited>());
    });

    worksites->tick(world, 0.1f);
    auto* object = objects->findById(object_id);
    object->carried = true;
    agent->setCarriedObject(object_id);

    worksites->tick(world, 0.1f);
    world.eventBus().flush();
    EXPECT_TRUE(agent->isCarrying());
    EXPECT_TRUE(deposits.empty());

    agent->setPosition(Vec2{21.0f, 25.0f});
    worksites->tick(world, 0.1f);
    world.eventBus().flush();
    ASSERT_EQ(deposits.size(), 1u);
    EXPECT_EQ(deposits[0].worksite_id, 1u);
    EXPECT_FALSE(agent->isCarrying());
}

TEST(NurseryPickupGatherCredit, SameObjectIsCreditedOnlyOncePerAgent) {
    using namespace neuro;

    World2D world(WorldId{2}, Vec2{30.0f, 30.0f});
    world.addLayer(std::make_unique<ObjectLayer>(Vec2{30.0f, 30.0f}, 0));
    auto* objects = world.getLayer<ObjectLayer>();
    const ObjectId object_id = objects->nextId();
    objects->objects().push_back(MovableObject{
        object_id, Vec2{10.0f, 10.0f}, Vec2{0.0f, 0.0f}, 1.0f, ObjectType::Stick, false, false, 1});

    auto agent = makeStubAgent(AgentId{7}, Vec2{10.0f, 10.0f});
    routes::protagonist::NurseryPickUpCapability pickup(3.0f, 0.0f, 0.0f);
    const float outputs[] = {1.0f};

    pickup.apply(*agent, world, outputs, 0.1f);
    EXPECT_EQ(agent->goalCompletionTotal(3), 1);

    auto* object = objects->findById(object_id);
    object->carried = false;
    object->pos = Vec2{10.0f, 10.0f};
    agent->setCarriedObject(0);
    pickup.apply(*agent, world, outputs, 0.1f);
    EXPECT_EQ(agent->goalCompletionTotal(3), 1);
}
