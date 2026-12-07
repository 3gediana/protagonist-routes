#include "perception/ActionFeedbackPerception.h"

#include <algorithm>

namespace neuro::routes::protagonist {

void ActionFeedbackPerception::sense(const IAgent&, const IWorld&, std::span<float> out) const {
    std::fill(out.begin(), out.end(), 0.0f);
}

}  // namespace neuro::routes::protagonist
