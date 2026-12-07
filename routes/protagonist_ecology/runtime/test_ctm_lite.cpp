#include "brain/ProtagonistBrain.h"
#include "brain/ProtagonistGenome.h"
#include "runtime/ProtagonistEvolution.h"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <memory>
#include <random>
#include <vector>

using namespace neuro;
using namespace neuro::routes::protagonist;

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

bool finiteSpan(std::span<const float> values) {
    for (const float value : values) {
        if (!std::isfinite(value)) return false;
    }
    return true;
}

double benchBrain(ProtagonistBrain& brain, const std::vector<float>& input, std::size_t ticks) {
    brain.forward(input, 0.1f);
    const auto start = std::chrono::steady_clock::now();
    for (std::size_t tick = 0; tick < ticks; ++tick) {
        const auto output = brain.forward(input, 0.1f);
        if (!finiteSpan(output)) return -1.0;
    }
    const auto end = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(end - start).count();
}

}  // namespace

int main() {
    constexpr std::size_t input_dim = 128;
    constexpr std::size_t hidden_dim = 96;
    constexpr std::size_t memory_cells = 8;
    constexpr std::size_t memory_slots = 16;
    constexpr std::size_t read_heads = 2;
    constexpr std::size_t action_dim = 16;
    constexpr std::size_t internal_ticks = 3;
    constexpr std::size_t trace_length = 4;
    constexpr std::size_t sync_dim = hidden_dim / 2;

    std::mt19937 rng(11);
    auto ctm = ProtagonistGenome::random(GenomeId{1}, input_dim, hidden_dim, memory_cells, memory_slots,
                                         read_heads, action_dim, rng,
                                         ProtagonistBrainArchitecture::CtmLite, 0,
                                         internal_ticks, trace_length);
    require(ctm->architecture() == ProtagonistBrainArchitecture::CtmLite, "ctm architecture missing");
    require(ctm->ctmInternalTicks() == internal_ticks, "ctm internal ticks missing");
    require(ctm->ctmTraceLength() == trace_length, "ctm trace length missing");
    require(ctm->parameterCount() == input_dim * hidden_dim + hidden_dim
            + hidden_dim * hidden_dim + hidden_dim
            + (hidden_dim + sync_dim) * action_dim + action_dim,
            "ctm parameter count mismatch");

    const auto temp_path = std::filesystem::temp_directory_path() / "protagonist_ctm_genome_test.bin";
    require(ctm->saveToFile(temp_path), "ctm genome save failed");
    auto loaded = ProtagonistGenome::loadFromFile(temp_path);
    require(loaded != nullptr, "ctm genome load failed");
    require(loaded->architecture() == ProtagonistBrainArchitecture::CtmLite, "ctm architecture roundtrip failed");
    require(loaded->ctmInternalTicks() == internal_ticks, "ctm tick roundtrip failed");
    require(loaded->ctmTraceLength() == trace_length, "ctm trace roundtrip failed");
    require(loaded->ctmRecurrentWeights() == ctm->ctmRecurrentWeights(), "ctm weights roundtrip failed");
    std::filesystem::remove(temp_path);

    std::vector<float> input(input_dim, 0.0f);
    for (std::size_t i = 0; i < input.size(); ++i) {
        input[i] = std::sin(static_cast<float>(i) * 0.173f);
    }

    ProtagonistBrain brain(*ctm, false);
    require(brain.inputDim() == input_dim, "ctm brain input dim mismatch");
    require(brain.outputDim() == action_dim, "ctm brain output dim mismatch");
    const auto first = brain.forward(input, 0.1f);
    require(first.size() == action_dim && finiteSpan(first), "ctm first forward invalid");
    std::vector<float> first_values(first.begin(), first.end());
    const auto second = brain.forward(input, 0.1f);
    require(second.size() == action_dim && finiteSpan(second), "ctm second forward invalid");
    float max_step_diff = 0.0f;
    for (std::size_t i = 0; i < action_dim; ++i) {
        max_step_diff = std::max(max_step_diff, std::abs(second[i] - first_values[i]));
    }
    require(max_step_diff > 0.0f, "ctm state does not affect output");
    brain.reset();
    const auto reset_first = brain.forward(input, 0.1f);
    float max_reset_diff = 0.0f;
    for (std::size_t i = 0; i < action_dim; ++i) {
        max_reset_diff = std::max(max_reset_diff, std::abs(reset_first[i] - first_values[i]));
    }
    require(max_reset_diff < 1.0e-6f, "ctm reset is not deterministic");

    auto parent_b = ProtagonistGenome::random(GenomeId{2}, input_dim, hidden_dim, memory_cells, memory_slots,
                                              read_heads, action_dim, rng,
                                              ProtagonistBrainArchitecture::CtmLite, 0,
                                              internal_ticks, trace_length);
    std::vector<std::unique_ptr<IGenome>> owned;
    owned.push_back(std::move(ctm));
    owned.push_back(std::move(parent_b));
    std::vector<IGenome*> current{owned[0].get(), owned[1].get()};
    std::vector<EvaluatedIndividual> evaluated{
        EvaluatedIndividual{GenomeId{1}, 2.0, kInvalidSpeciesId, owned[0]->complexity(), 0, 0.0f, {}},
        EvaluatedIndividual{GenomeId{2}, 1.0, kInvalidSpeciesId, owned[1]->complexity(), 0, 0.0f, {}},
    };
    ProtagonistEvolution evolution(0.5, 2, 0.10, 0.01, 0.05, 123);
    auto children = evolution.reproduce(evaluated, current);
    require(children.size() == 2, "ctm evolution child count mismatch");
    for (const auto& child : children) {
        const auto* typed = dynamic_cast<const ProtagonistGenome*>(child.get());
        require(typed != nullptr, "ctm evolution child type mismatch");
        require(typed->architecture() == ProtagonistBrainArchitecture::CtmLite, "ctm evolution architecture lost");
        require(typed->ctmRecurrentWeights().size() == hidden_dim * hidden_dim, "ctm evolution shape lost");
        require(typed->ctmInternalTicks() == internal_ticks, "ctm evolution ticks lost");
    }

    constexpr std::size_t agents = 32;
    constexpr std::size_t ticks = 100;
    std::vector<std::unique_ptr<ProtagonistBrain>> ctm_brains;
    ctm_brains.reserve(agents);
    auto base = ProtagonistGenome::random(GenomeId{3}, input_dim, hidden_dim, memory_cells, memory_slots,
                                          read_heads, action_dim, rng,
                                          ProtagonistBrainArchitecture::CtmLite, 0,
                                          internal_ticks, trace_length);
    for (std::size_t agent = 0; agent < agents; ++agent) {
        auto copy = std::make_unique<ProtagonistGenome>(*base);
        copy->setId(GenomeId{100 + agent});
        copy->ctmInputWeights()[0] += static_cast<float>(agent) * 1.0e-4f;
        ctm_brains.push_back(std::make_unique<ProtagonistBrain>(*copy, false));
    }
    double ctm_seconds = 0.0;
    for (auto& item : ctm_brains) {
        ctm_seconds += benchBrain(*item, input, ticks);
    }
    require(ctm_seconds > 0.0, "ctm benchmark failed");
    const double total_agent_ticks = static_cast<double>(agents) * ticks;
    std::cout << "validation=ok\n";
    std::cout << "ctm_params=" << base->parameterCount() << '\n';
    std::cout << "ctm_agent_ticks_per_sec=" << total_agent_ticks / ctm_seconds << '\n';
    std::cout << "ctm_persistent_state_floats=" << hidden_dim + hidden_dim * trace_length << '\n';
    return 0;
}
