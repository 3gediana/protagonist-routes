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
    constexpr std::size_t cfc_hidden_dim = 128;
    constexpr std::size_t dense_hidden_dim = 512;
    constexpr std::size_t memory_cells = 8;
    constexpr std::size_t memory_slots = 16;
    constexpr std::size_t read_heads = 2;
    constexpr std::size_t action_dim = 16;
    constexpr std::size_t backbone_dim = 64;

    std::mt19937 rng(7);
    auto cfc = ProtagonistGenome::random(GenomeId{1}, input_dim, cfc_hidden_dim, memory_cells, memory_slots,
                                         read_heads, action_dim, rng,
                                         ProtagonistBrainArchitecture::BottleneckCfc, backbone_dim);
    require(cfc->architecture() == ProtagonistBrainArchitecture::BottleneckCfc, "cfc architecture missing");
    require(cfc->parameterCount() == (input_dim + cfc_hidden_dim) * backbone_dim + backbone_dim
            + backbone_dim * 4 * cfc_hidden_dim + 4 * cfc_hidden_dim
            + cfc_hidden_dim * action_dim + action_dim,
            "cfc parameter count mismatch");

    const auto temp_path = std::filesystem::temp_directory_path() / "protagonist_cfc_genome_test.bin";
    require(cfc->saveToFile(temp_path), "cfc genome save failed");
    auto loaded = ProtagonistGenome::loadFromFile(temp_path);
    require(loaded != nullptr, "cfc genome load failed");
    require(loaded->architecture() == ProtagonistBrainArchitecture::BottleneckCfc, "cfc architecture roundtrip failed");
    require(loaded->cfcBackboneDim() == backbone_dim, "cfc backbone roundtrip failed");
    require(loaded->cfcGateWeights() == cfc->cfcGateWeights(), "cfc weights roundtrip failed");
    std::filesystem::remove(temp_path);

    std::vector<float> input(input_dim, 0.0f);
    for (std::size_t i = 0; i < input.size(); ++i) {
        input[i] = std::sin(static_cast<float>(i) * 0.173f);
    }

    ProtagonistBrain brain(*cfc, false);
    require(brain.inputDim() == input_dim, "cfc brain input dim mismatch");
    require(brain.outputDim() == action_dim, "cfc brain output dim mismatch");
    const auto first = brain.forward(input, 0.1f);
    require(first.size() == action_dim && finiteSpan(first), "cfc first forward invalid");
    std::vector<float> first_values(first.begin(), first.end());
    const auto second = brain.forward(input, 0.1f);
    require(second.size() == action_dim && finiteSpan(second), "cfc second forward invalid");
    brain.reset();
    const auto reset_first = brain.forward(input, 0.1f);
    require(reset_first.size() == action_dim, "cfc reset forward invalid");
    float max_reset_diff = 0.0f;
    for (std::size_t i = 0; i < action_dim; ++i) {
        max_reset_diff = std::max(max_reset_diff, std::abs(reset_first[i] - first_values[i]));
    }
    require(max_reset_diff < 1.0e-6f, "cfc reset is not deterministic");

    auto parent_b = ProtagonistGenome::random(GenomeId{2}, input_dim, cfc_hidden_dim, memory_cells, memory_slots,
                                              read_heads, action_dim, rng,
                                              ProtagonistBrainArchitecture::BottleneckCfc, backbone_dim);
    std::vector<std::unique_ptr<IGenome>> owned;
    owned.push_back(std::move(cfc));
    owned.push_back(std::move(parent_b));
    std::vector<IGenome*> current{owned[0].get(), owned[1].get()};
    std::vector<EvaluatedIndividual> evaluated{
        EvaluatedIndividual{GenomeId{1}, 2.0, kInvalidSpeciesId, owned[0]->complexity(), 0, 0.0f, {}},
        EvaluatedIndividual{GenomeId{2}, 1.0, kInvalidSpeciesId, owned[1]->complexity(), 0, 0.0f, {}},
    };
    ProtagonistEvolution evolution(0.5, 2, 0.10, 0.01, 0.05, 123);
    auto children = evolution.reproduce(evaluated, current);
    require(children.size() == 2, "cfc evolution child count mismatch");
    for (const auto& child : children) {
        const auto* typed = dynamic_cast<const ProtagonistGenome*>(child.get());
        require(typed != nullptr, "cfc evolution child type mismatch");
        require(typed->architecture() == ProtagonistBrainArchitecture::BottleneckCfc, "cfc evolution architecture lost");
        require(typed->cfcGateWeights().size() == backbone_dim * 4 * cfc_hidden_dim, "cfc evolution shape lost");
    }

    auto dense = ProtagonistGenome::random(GenomeId{3}, input_dim, dense_hidden_dim, memory_cells, memory_slots,
                                           read_heads, action_dim, rng);
    auto recurrent = ProtagonistGenome::random(GenomeId{4}, input_dim, cfc_hidden_dim, memory_cells, memory_slots,
                                               read_heads, action_dim, rng,
                                               ProtagonistBrainArchitecture::BottleneckCfc, backbone_dim);
    constexpr std::size_t agents = 32;
    constexpr std::size_t ticks = 100;
    std::vector<std::unique_ptr<ProtagonistBrain>> dense_brains;
    std::vector<std::unique_ptr<ProtagonistBrain>> cfc_brains;
    dense_brains.reserve(agents);
    cfc_brains.reserve(agents);
    for (std::size_t agent = 0; agent < agents; ++agent) {
        auto dense_copy = std::make_unique<ProtagonistGenome>(*dense);
        auto cfc_copy = std::make_unique<ProtagonistGenome>(*recurrent);
        dense_copy->setId(GenomeId{100 + agent});
        cfc_copy->setId(GenomeId{200 + agent});
        if (!dense_copy->inputHiddenWeights().empty()) dense_copy->inputHiddenWeights()[0] += static_cast<float>(agent) * 1.0e-4f;
        if (!cfc_copy->cfcBackboneWeights().empty()) cfc_copy->cfcBackboneWeights()[0] += static_cast<float>(agent) * 1.0e-4f;
        dense_brains.push_back(std::make_unique<ProtagonistBrain>(*dense_copy, false));
        cfc_brains.push_back(std::make_unique<ProtagonistBrain>(*cfc_copy, false));
    }
    double dense_seconds = 0.0;
    double cfc_seconds = 0.0;
    for (std::size_t agent = 0; agent < agents; ++agent) {
        dense_seconds += benchBrain(*dense_brains[agent], input, ticks);
        cfc_seconds += benchBrain(*cfc_brains[agent], input, ticks);
    }
    require(dense_seconds > 0.0 && cfc_seconds > 0.0, "benchmark failed");
    const double total_agent_ticks = static_cast<double>(agents) * ticks;
    std::cout << "validation=ok\n";
    std::cout << "dense_params=" << dense->parameterCount() << '\n';
    std::cout << "cfc_params=" << recurrent->parameterCount() << '\n';
    std::cout << "dense_agent_ticks_per_sec=" << total_agent_ticks / dense_seconds << '\n';
    std::cout << "cfc_agent_ticks_per_sec=" << total_agent_ticks / cfc_seconds << '\n';
    std::cout << "cfc_speedup_vs_dense=" << dense_seconds / cfc_seconds << '\n';
    return 0;
}
