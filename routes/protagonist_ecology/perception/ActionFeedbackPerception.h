#pragma once

#include "core/interfaces/IPerception.h"

namespace neuro::routes::protagonist {

// Placeholder channels for CfC efference-copy input. The world-facing sensory
// vector keeps these slots zero; ProtagonistBrain overwrites them with the
// previous continuous action vector before the recurrent forward pass.
class ActionFeedbackPerception final : public IPerception {
public:
    explicit ActionFeedbackPerception(std::size_t action_dim) : action_dim_(action_dim) {}

    std::size_t dim() const override { return action_dim_; }
    void sense(const IAgent&, const IWorld&, std::span<float> out) const override;
    const char* name() const override { return "action_feedback"; }

private:
    std::size_t action_dim_;
};

}  // namespace neuro::routes::protagonist
