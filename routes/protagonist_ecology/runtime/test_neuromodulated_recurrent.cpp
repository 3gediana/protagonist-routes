#include "brain/ProtagonistBrain.h"
#include "brain/ProtagonistGenome.h"
#include "runtime/ProtagonistEvolution.h"

#include <cmath>
#include <cstdlib>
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

}  // namespace

int main() {
    constexpr std::size_t input_dim = 128;
    constexpr std::size_t hidden_dim = 128;
    constexpr std::size_t memory_cells = 8;
    constexpr std::size_t memory_slots = 16;
    constexpr std::size_t read_heads = 2;
    constexpr std::size_t action_dim = 16;
    constexpr std::size_t neuromod_dim = 8;

    std::mt19937 rng(11);
    auto genome = ProtagonistGenome::random(GenomeId{1}, input_dim, hidden_dim, memory_cells, memory_slots,
                                            read_heads, action_dim, rng,
                                            ProtagonistBrainArchitecture::NeuromodulatedRecurrent,
                                            0, neuromod_dim);
    require(genome->architecture() == ProtagonistBrainArchitecture::NeuromodulatedRecurrent,
            "neuromodulated architecture missing");
    require(genome->neuromodDim() == neuromod_dim, "neuromod dim missing");
    require(genome->parameterCount() == (input_dim + hidden_dim) * hidden_dim + hidden_dim
            + (input_dim + hidden_dim) * neuromod_dim + neuromod_dim
            + hidden_dim * neuromod_dim * 2 + hidden_dim
            + hidden_dim * action_dim + action_dim,
            "neuromodulated parameter count mismatch");

    const auto temp_path = std::filesystem::temp_directory_path() / "protagonist_nrm_genome_test.bin";
    require(genome->saveToFile(temp_path), "genome save failed");
    auto loaded = ProtagonistGenome::loadFromFile(temp_path);
    require(loaded != nullptr, "genome load failed");
    require(loaded->architecture() == ProtagonistBrainArchitecture::NeuromodulatedRecurrent,
            "architecture roundtrip failed");
    require(loaded->neuromodDim() == neuromod_dim, "neuromod dim roundtrip failed");
    require(loaded->nrmRecurrentWeights() == genome->nrmRecurrentWeights(), "recurrent weights roundtrip failed");
    require(loaded->nrmTauWeights() == genome->nrmTauWeights(), "tau weights roundtrip failed");
    std::filesystem::remove(temp_path);

    std::vector<float> input(input_dim, 0.0f);
    for (std::size_t i = 0; i < input.size(); ++i) {
        input[i] = std::sin(static_cast<float>(i) * 0.173f);
    }

    ProtagonistBrain brain(*genome, false);
    const auto first = brain.forward(input, 0.1f);
    require(first.size() == action_dim && finiteSpan(first), "first forward invalid");
    std::vector<float> first_values(first.begin(), first.end());
    const auto second = brain.forward(input, 0.1f);
    require(second.size() == action_dim && finiteSpan(second), "second forward invalid");
    bool recurrent_state_changes_output = false;
    for (std::size_t i = 0; i < action_dim; ++i) {
        if (std::abs(second[i] - first_values[i]) > 1.0e-6f) {
            recurrent_state_changes_output = true;
            break;
        }
    }
    require(recurrent_state_changes_output, "recurrent state did not affect output");
    brain.reset();
    const auto reset_first = brain.forward(input, 0.1f);
    float max_reset_diff = 0.0f;
    for (std::size_t i = 0; i < action_dim; ++i) {
        max_reset_diff = std::max(max_reset_diff, std::abs(reset_first[i] - first_values[i]));
    }
    require(max_reset_diff < 1.0e-6f, "reset is not deterministic");

    auto parent_b = ProtagonistGenome::random(GenomeId{2}, input_dim, hidden_dim, memory_cells, memory_slots,
                                              read_heads, action_dim, rng,
                                              ProtagonistBrainArchitecture::NeuromodulatedRecurrent,
                                              0, neuromod_dim);
    std::vector<std::unique_ptr<IGenome>> owned;
    owned.push_back(std::move(genome));
    owned.push_back(std::move(parent_b));
    std::vector<IGenome*> current{owned[0].get(), owned[1].get()};
    std::vector<EvaluatedIndividual> evaluated{
        EvaluatedIndividual{GenomeId{1}, 2.0, kInvalidSpeciesId, owned[0]->complexity(), 0, 0.0f, {}},
        EvaluatedIndividual{GenomeId{2}, 1.0, kInvalidSpeciesId, owned[1]->complexity(), 0, 0.0f, {}},
    };
    ProtagonistEvolution evolution(0.5, 2, 0.10, 0.01, 0.05, 123);
    auto children = evolution.reproduce(evaluated, current);
    require(children.size() == 2, "evolution child count mismatch");
    for (const auto& child : children) {
        const auto* typed = dynamic_cast<const ProtagonistGenome*>(child.get());
        require(typed != nullptr, "evolution child type mismatch");
        require(typed->architecture() == ProtagonistBrainArchitecture::NeuromodulatedRecurrent,
                "evolution architecture lost");
        require(typed->neuromodDim() == neuromod_dim, "evolution neuromod dim lost");
        require(typed->nrmRecurrentWeights().size() == (input_dim + hidden_dim) * hidden_dim,
                "evolution recurrent shape lost");
    }

    std::cout << "validation=ok\n";
    std::cout << "nrm_params=" << owned[0]->complexity() << '\n';
    return 0;
}
