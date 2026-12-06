#include "capability/DistressScreamCapability.h"

#include "core/agent/Agent.h"
#include "core/events/EventBus.h"
#include "core/events/EventPayloads.h"
#include "core/interfaces/IAgent.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/signal/SignalLayer.h"

#include <vector>

namespace neuro::routes::protagonist {

DistressScreamCapability::DistressScreamCapability(std::size_t channel, float intensity,
                                                   double damage_window, double cooldown)
    : channel_(channel), intensity_(intensity),
      damage_window_(damage_window), cooldown_(cooldown) {}

void DistressScreamCapability::apply(IAgent& agent, IWorld& world, std::span<const float> outputs, float dt) {
    auto* concrete = dynamic_cast<Agent*>(&agent);
    if (concrete == nullptr || !concrete->alive()) return;
    auto* signal_layer = world.getLayer<SignalLayer>();
    if (signal_layer == nullptr) return;

    const SimTimeSeconds now = world.currentTimeSeconds();
    const SimTimeSeconds last_damage = concrete->lastDamageTimeSeconds();
    if (last_damage < 0.0) return;
    if (now - last_damage > damage_window_) return;
    if (now - last_scream_time_ < cooldown_) return;
    if (channel_ >= signal_layer->channels()) return;

    last_scream_time_ = now;
    std::vector<float> signal(signal_layer->channels(), 0.0f);
    signal[channel_] = intensity_;
    signal_layer->emitWithHistory(agent.id(), agent.position(), signal, world.currentTick(), now);
    world.eventBus().publish(events::Event{
        events::EventType::AgentEmittedSignal,
        events::AgentEmittedSignal{agent.id(), agent.position(), static_cast<std::uint8_t>(channel_), intensity_},
        world.currentTick(), now});
}

}  // namespace neuro::routes::protagonist
