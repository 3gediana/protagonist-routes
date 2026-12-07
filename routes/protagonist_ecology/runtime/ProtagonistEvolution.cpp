#include "runtime/ProtagonistEvolution.h"

#include "brain/ProtagonistGenome.h"
#include "core/evolution/GenomeIdAllocator.h"
#include "core/evolution/selection/EliteSelection.h"
#include "core/evolution/selection/TournamentSelection.h"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <stdexcept>

namespace neuro::routes::protagonist {

namespace {
double sanitiseArchiveCloneFraction(double fraction) {
    if (!std::isfinite(fraction)) return 1.0;
    return std::clamp(fraction, 0.0, 1.0);
}

std::size_t archiveCloneBudget(std::size_t population_size, double fraction) {
    return static_cast<std::size_t>(std::floor(
        population_size * sanitiseArchiveCloneFraction(fraction) + 1e-9));
}
}  // namespace

ProtagonistEvolution::ProtagonistEvolution(double elite_ratio,
                                           std::size_t tournament_size,
                                           double weight_perturb_rate,
                                           double weight_reset_rate,
                                           double weight_perturb_sigma,
                                           std::uint32_t seed,
                                           SelfAdaptiveSigma self_adaptive)
    : elite_ratio_(elite_ratio),
      tournament_size_(tournament_size),
      weight_perturb_rate_(weight_perturb_rate),
      weight_reset_rate_(weight_reset_rate),
      weight_perturb_sigma_(weight_perturb_sigma),
      self_adaptive_(self_adaptive),
      rng_(seed == 0 ? std::random_device{}() : seed) {}

float ProtagonistEvolution::adaptSigma(float sigma) {
    std::normal_distribution<float> standard_normal(0.0f, 1.0f);
    const float mutated = sigma * std::exp(static_cast<float>(self_adaptive_.learning_rate) * standard_normal(rng_));
    return std::clamp(mutated,
                      static_cast<float>(self_adaptive_.sigma_min),
                      static_cast<float>(self_adaptive_.sigma_max));
}

std::vector<std::unique_ptr<IGenome>> ProtagonistEvolution::reproduce(
    const std::vector<EvaluatedIndividual>& evaluated,
    const std::vector<IGenome*>& current_genomes,
    const std::vector<std::pair<GenomeId, GenomeId>>* mating_pairs) {
    return reproduceWithPopulationSize(evaluated, current_genomes, evaluated.size(), mating_pairs);
}

std::vector<std::unique_ptr<IGenome>> ProtagonistEvolution::reproduceWithPopulationSize(
    const std::vector<EvaluatedIndividual>& evaluated,
    const std::vector<IGenome*>& current_genomes,
    std::size_t population_size,
    const std::vector<std::pair<GenomeId, GenomeId>>* mating_pairs) {
    (void)mating_pairs;
    if (evaluated.empty() || current_genomes.empty() || population_size == 0) {
        return {};
    }

    GenomeId max_id = kInvalidGenomeId;
    for (const IGenome* genome : current_genomes) {
        if (genome != nullptr && genome->id().value > max_id.value) {
            max_id = genome->id();
        }
    }
    if (max_id != kInvalidGenomeId) {
        ensureRuntimeGenomeIdAtLeast(GenomeId{max_id.value + 1});
    }

    EliteSelection elite_selector(elite_ratio_);
    TournamentSelection tournament_selector(tournament_size_, static_cast<std::uint32_t>(rng_()));

    std::vector<std::unique_ptr<IGenome>> next_generation;
    next_generation.reserve(population_size);

    const auto elites = elite_selector.select(evaluated);
    for (const auto& elite : elites) {
        if (next_generation.size() >= population_size) {
            break;
        }
        const auto* elite_genome = findGenome(current_genomes, elite.genome_id);
        if (elite_genome == nullptr) {
            throw std::runtime_error("Elite protagonist genome not found");
        }

        auto child = std::make_unique<ProtagonistGenome>(*elite_genome);
        child->setId(allocateRuntimeGenomeId());
        next_generation.push_back(std::move(child));
    }

    while (next_generation.size() < population_size) {
        const auto parent_a_eval = tournament_selector.selectOne(evaluated);
        // Spatially-structured selection: restrict parent_b's tournament pool
        // to individuals whose terminal position lies within radius of
        // parent_a. This implements trait-group assortment (cooperators
        // preferentially mate with spatially associated partners), raising
        // relatedness within breeding groups without changing world rules.
        auto parent_b_eval = tournament_selector.selectOne(evaluated);
        if (spatial_breeding_enabled_ && parent_a_eval.has_pos) {
            std::vector<EvaluatedIndividual> neighbors;
            const float r2 = spatial_breeding_radius_ * spatial_breeding_radius_;
            for (const auto& ind : evaluated) {
                if (!ind.has_pos) continue;
                if (ind.genome_id == parent_a_eval.genome_id) continue;
                const float dx = ind.pos_x - parent_a_eval.pos_x;
                const float dy = ind.pos_y - parent_a_eval.pos_y;
                if (dx * dx + dy * dy <= r2) {
                    neighbors.push_back(ind);
                }
            }
            if (neighbors.size() >= 2) {
                parent_b_eval = tournament_selector.selectOne(neighbors);
            }
        }
        const auto* parent_a = findGenome(current_genomes, parent_a_eval.genome_id);
        const auto* parent_b = findGenome(current_genomes, parent_b_eval.genome_id);
        if (parent_a == nullptr || parent_b == nullptr) {
            throw std::runtime_error("Tournament protagonist parent genome not found");
        }

        auto child = std::make_unique<ProtagonistGenome>(crossover(*parent_a, *parent_b, allocateRuntimeGenomeId()));
        mutate(*child);
        next_generation.push_back(std::move(child));
    }

    return next_generation;
}

const char* ProtagonistEvolution::name() const {
    return "protagonist_ga";
}

ProtagonistEvolutionState ProtagonistEvolution::exportState() const {
    std::ostringstream rng_state;
    rng_state << rng_;
    return ProtagonistEvolutionState{rng_state.str()};
}

void ProtagonistEvolution::importState(const ProtagonistEvolutionState& state) {
    if (state.rng_state.empty()) {
        return;
    }
    std::istringstream rng_stream(state.rng_state);
    rng_stream >> rng_;
    if (!rng_stream) {
        throw std::runtime_error("ProtagonistEvolution: failed to restore RNG state");
    }
}

ProtagonistGenome ProtagonistEvolution::crossover(const ProtagonistGenome& a,
                                                  const ProtagonistGenome& b,
                                                  GenomeId child_id) {
    if (a.inputDim() != b.inputDim()
        || a.hiddenDim() != b.hiddenDim()
        || a.memoryCells() != b.memoryCells()
        || a.memorySlots() != b.memorySlots()
        || a.readHeads() != b.readHeads()
        || a.actionDim() != b.actionDim()
        || a.architecture() != b.architecture()
        || a.cfcBackboneDim() != b.cfcBackboneDim()) {
        throw std::invalid_argument("ProtagonistEvolution crossover requires identical topology");
    }

    ProtagonistGenome child(child_id, a.inputDim(), a.hiddenDim(), a.memoryCells(), a.memorySlots(), a.readHeads(), a.actionDim(), a.architecture(), a.cfcBackboneDim());
    std::bernoulli_distribution pick_a(0.5);

    auto blend = [&](const std::vector<float>& lhs, const std::vector<float>& rhs, std::vector<float>& out) {
        for (std::size_t i = 0; i < out.size(); ++i) {
            out[i] = pick_a(rng_) ? lhs[i] : rhs[i];
        }
    };

    blend(a.inputHiddenWeights(), b.inputHiddenWeights(), child.inputHiddenWeights());
    blend(a.hiddenBias(), b.hiddenBias(), child.hiddenBias());
    blend(a.hiddenActionWeights(), b.hiddenActionWeights(), child.hiddenActionWeights());
    blend(a.actionBias(), b.actionBias(), child.actionBias());
    blend(a.hiddenInterfaceWeights(), b.hiddenInterfaceWeights(), child.hiddenInterfaceWeights());
    blend(a.interfaceBias(), b.interfaceBias(), child.interfaceBias());
    blend(a.cfcBackboneWeights(), b.cfcBackboneWeights(), child.cfcBackboneWeights());
    blend(a.cfcBackboneBias(), b.cfcBackboneBias(), child.cfcBackboneBias());
    blend(a.cfcGateWeights(), b.cfcGateWeights(), child.cfcGateWeights());
    blend(a.cfcGateBias(), b.cfcGateBias(), child.cfcGateBias());
    blend(a.cfcActionWeights(), b.cfcActionWeights(), child.cfcActionWeights());
    blend(a.cfcActionBias(), b.cfcActionBias(), child.cfcActionBias());
    blend(a.gruInputWeights(), b.gruInputWeights(), child.gruInputWeights());
    blend(a.gruHiddenWeights(), b.gruHiddenWeights(), child.gruHiddenWeights());
    blend(a.gruBias(), b.gruBias(), child.gruBias());
    blend(a.gruActionWeights(), b.gruActionWeights(), child.gruActionWeights());
    blend(a.gruActionBias(), b.gruActionBias(), child.gruActionBias());
    // Offspring inherit the averaged self-adaptive sigma of their parents
    // (no-op for the legacy path, where sigma is never read).
    child.setMutationSigma(0.5f * (a.mutationSigma() + b.mutationSigma()));
    return child;
}

void ProtagonistEvolution::mutate(ProtagonistGenome& genome) {
    mutateBoosted(genome, 1.0);
}

// L2.9 v15: same as mutate() but with weight_perturb_sigma scaled by
// sigma_multiplier. Used on the archive-breeding path so v15 can apply
// extra exploration noise without affecting v8-v13 reproduce path.
void ProtagonistEvolution::mutateBoosted(ProtagonistGenome& genome, double sigma_multiplier) {
    if (self_adaptive_.enabled) {
        // P0 self-adaptive ES: evolve this genome's own step-size, then perturb
        // every weight with N(0, sigma). The fixed weight_perturb_rate /
        // weight_reset_rate and the mutation_boost multiplier are deliberately
        // bypassed -- step-size control is now fully endogenous, so those knobs
        // no longer exist for the agent to tune.
        (void)sigma_multiplier;
        const float sigma = adaptSigma(genome.mutationSigma());
        genome.setMutationSigma(sigma);
        std::normal_distribution<float> perturb_dist(0.0f, sigma);
        auto adapt_weights = [&](std::vector<float>& values) {
            for (float& value : values) {
                value += perturb_dist(rng_);
            }
        };
        adapt_weights(genome.inputHiddenWeights());
        adapt_weights(genome.hiddenBias());
        adapt_weights(genome.hiddenActionWeights());
        adapt_weights(genome.actionBias());
        adapt_weights(genome.hiddenInterfaceWeights());
        adapt_weights(genome.interfaceBias());
        adapt_weights(genome.cfcBackboneWeights());
        adapt_weights(genome.cfcBackboneBias());
        adapt_weights(genome.cfcGateWeights());
        adapt_weights(genome.cfcGateBias());
        adapt_weights(genome.cfcActionWeights());
        adapt_weights(genome.cfcActionBias());
        adapt_weights(genome.gruInputWeights());
        adapt_weights(genome.gruHiddenWeights());
        adapt_weights(genome.gruBias());
        adapt_weights(genome.gruActionWeights());
        adapt_weights(genome.gruActionBias());
        return;
    }

    std::bernoulli_distribution perturb(weight_perturb_rate_);
    std::bernoulli_distribution reset(weight_reset_rate_);
    const float boosted_sigma = static_cast<float>(weight_perturb_sigma_ * sigma_multiplier);
    std::normal_distribution<float> perturb_dist(0.0f, boosted_sigma);
    std::normal_distribution<float> reset_dist(0.0f, 1.0f);
    std::normal_distribution<float> cfc_reset_dist(0.0f, boosted_sigma);

    auto mutate_weights = [&](std::vector<float>& values, std::normal_distribution<float>& reset_distribution) {
        for (float& value : values) {
            if (reset(rng_)) {
                value = reset_distribution(rng_);
            } else if (perturb(rng_)) {
                value += perturb_dist(rng_);
            }
        }
    };

    mutate_weights(genome.inputHiddenWeights(), reset_dist);
    mutate_weights(genome.hiddenBias(), reset_dist);
    mutate_weights(genome.hiddenActionWeights(), reset_dist);
    mutate_weights(genome.actionBias(), reset_dist);
    mutate_weights(genome.hiddenInterfaceWeights(), reset_dist);
    mutate_weights(genome.interfaceBias(), reset_dist);
    mutate_weights(genome.cfcBackboneWeights(), cfc_reset_dist);
    mutate_weights(genome.cfcBackboneBias(), cfc_reset_dist);
    mutate_weights(genome.cfcGateWeights(), cfc_reset_dist);
    mutate_weights(genome.cfcGateBias(), cfc_reset_dist);
    mutate_weights(genome.cfcActionWeights(), cfc_reset_dist);
    mutate_weights(genome.cfcActionBias(), cfc_reset_dist);
    mutate_weights(genome.gruInputWeights(), reset_dist);
    mutate_weights(genome.gruHiddenWeights(), reset_dist);
    mutate_weights(genome.gruBias(), reset_dist);
    mutate_weights(genome.gruActionWeights(), reset_dist);
    mutate_weights(genome.gruActionBias(), reset_dist);
}

// L2.9 v15: iso+line crossover (Vassiliades 2018 "Discovering the Elite
// Hypervolume"). child[i] = a[i] + alpha*(b[i]-a[i]) with a single
// alpha sampled per genome (not per weight) so the child sits ON the
// line between two elite parents, extending the elite hypervolume.
// Empirically gives 3-4x coverage vs uniform crossover in MAP-Elites.
ProtagonistGenome ProtagonistEvolution::crossoverLine(const ProtagonistGenome& a,
                                                     const ProtagonistGenome& b,
                                                     GenomeId child_id,
                                                     double line_sigma) {
    if (a.inputDim() != b.inputDim()
        || a.hiddenDim() != b.hiddenDim()
        || a.memoryCells() != b.memoryCells()
        || a.memorySlots() != b.memorySlots()
        || a.readHeads() != b.readHeads()
        || a.actionDim() != b.actionDim()
        || a.architecture() != b.architecture()
        || a.cfcBackboneDim() != b.cfcBackboneDim()) {
        throw std::invalid_argument("ProtagonistEvolution crossoverLine requires identical topology");
    }

    ProtagonistGenome child(child_id, a.inputDim(), a.hiddenDim(), a.memoryCells(), a.memorySlots(), a.readHeads(), a.actionDim(), a.architecture(), a.cfcBackboneDim());
    // In self-adaptive mode the line-crossover spread is driven by the parents'
    // own evolved sigma rather than the external line_sigma knob.
    const double effective_line_sigma = self_adaptive_.enabled
        ? 0.5 * (static_cast<double>(a.mutationSigma()) + static_cast<double>(b.mutationSigma()))
        : line_sigma;
    std::normal_distribution<float> alpha_dist(0.0f, static_cast<float>(effective_line_sigma));
    const float alpha = alpha_dist(rng_);

    auto blend = [&](const std::vector<float>& lhs, const std::vector<float>& rhs, std::vector<float>& out) {
        for (std::size_t i = 0; i < out.size(); ++i) {
            out[i] = lhs[i] + alpha * (rhs[i] - lhs[i]);
        }
    };

    blend(a.inputHiddenWeights(), b.inputHiddenWeights(), child.inputHiddenWeights());
    blend(a.hiddenBias(), b.hiddenBias(), child.hiddenBias());
    blend(a.hiddenActionWeights(), b.hiddenActionWeights(), child.hiddenActionWeights());
    blend(a.actionBias(), b.actionBias(), child.actionBias());
    blend(a.hiddenInterfaceWeights(), b.hiddenInterfaceWeights(), child.hiddenInterfaceWeights());
    blend(a.interfaceBias(), b.interfaceBias(), child.interfaceBias());
    blend(a.cfcBackboneWeights(), b.cfcBackboneWeights(), child.cfcBackboneWeights());
    blend(a.cfcBackboneBias(), b.cfcBackboneBias(), child.cfcBackboneBias());
    blend(a.cfcGateWeights(), b.cfcGateWeights(), child.cfcGateWeights());
    blend(a.cfcGateBias(), b.cfcGateBias(), child.cfcGateBias());
    blend(a.cfcActionWeights(), b.cfcActionWeights(), child.cfcActionWeights());
    blend(a.cfcActionBias(), b.cfcActionBias(), child.cfcActionBias());
    blend(a.gruInputWeights(), b.gruInputWeights(), child.gruInputWeights());
    blend(a.gruHiddenWeights(), b.gruHiddenWeights(), child.gruHiddenWeights());
    blend(a.gruBias(), b.gruBias(), child.gruBias());
    blend(a.gruActionWeights(), b.gruActionWeights(), child.gruActionWeights());
    blend(a.gruActionBias(), b.gruActionBias(), child.gruActionBias());
    child.setMutationSigma(0.5f * (a.mutationSigma() + b.mutationSigma()));
    return child;
}

// L2.9 v15 "real" ME-NEAT reproduction. See header for behaviour.
std::vector<std::unique_ptr<IGenome>> ProtagonistEvolution::reproduceFromArchive(
    const std::vector<GenomeId>& archive_elite_ids,
    const std::vector<IGenome*>& current_genomes,
    std::size_t population_size,
    std::size_t current_generation,
    std::size_t init_generations,
    double line_sigma,
    double mutation_boost,
    double elite_clone_fraction) {
    if (current_genomes.empty() || population_size == 0) {
        return {};
    }

    GenomeId max_id = kInvalidGenomeId;
    for (const IGenome* genome : current_genomes) {
        if (genome != nullptr && genome->id().value > max_id.value) {
            max_id = genome->id();
        }
    }
    if (max_id != kInvalidGenomeId) {
        ensureRuntimeGenomeIdAtLeast(GenomeId{max_id.value + 1});
    }

    std::vector<std::unique_ptr<IGenome>> next_generation;
    next_generation.reserve(population_size);

    const bool in_init_phase = current_generation < init_generations;

    // Phase 1: preserve cell elites (except during init phase, when
    // every offspring is a fresh random crossover so the archive can
    // fill from scratch).
    if (!in_init_phase) {
        elite_clone_fraction = sanitiseArchiveCloneFraction(elite_clone_fraction);
        const std::size_t clone_budget = archiveCloneBudget(population_size, elite_clone_fraction);
        const std::size_t start = (elite_clone_fraction < 1.0 && !archive_elite_ids.empty())
            ? current_generation % archive_elite_ids.size()
            : 0;
        std::size_t clones_added = 0;
        for (std::size_t offset = 0; offset < archive_elite_ids.size(); ++offset) {
            if (clones_added >= clone_budget) break;
            const GenomeId id = archive_elite_ids[(start + offset) % archive_elite_ids.size()];
            const auto* elite = findGenome(current_genomes, id);
            if (elite == nullptr) continue;
            auto child = std::make_unique<ProtagonistGenome>(*elite);
            child->setId(allocateRuntimeGenomeId());
            next_generation.push_back(std::move(child));
            ++clones_added;
            if (next_generation.size() >= population_size) {
                return next_generation;
            }
        }
    }

    // Phase 2: fill remaining slots by sampling parents (archive-uniform
    // if archive has >=2 entries, else random from current_genomes).
    const bool use_archive = !in_init_phase && archive_elite_ids.size() >= 2;
    std::uniform_int_distribution<std::size_t> archive_dist(
        0, archive_elite_ids.empty() ? 0 : archive_elite_ids.size() - 1);
    std::uniform_int_distribution<std::size_t> pop_dist(0, current_genomes.size() - 1);

    auto pick_parent = [&]() -> const ProtagonistGenome* {
        if (use_archive) {
            GenomeId id = archive_elite_ids[archive_dist(rng_)];
            return findGenome(current_genomes, id);
        }
        IGenome* g = current_genomes[pop_dist(rng_)];
        return g != nullptr ? dynamic_cast<const ProtagonistGenome*>(g) : nullptr;
    };

    while (next_generation.size() < population_size) {
        const ProtagonistGenome* parent_a = pick_parent();
        const ProtagonistGenome* parent_b = pick_parent();
        if (parent_a == nullptr || parent_b == nullptr) {
            // Defensive: if pick_parent failed (population had nulls),
            // skip this slot rather than crash. Worst case the next
            // population is short, which will be regrown next gen.
            break;
        }
        // In self-adaptive mode always use line crossover -- its spread comes
        // from the parents' evolved sigma (see crossoverLine), so it no longer
        // depends on the external line_sigma knob being > 0.
        ProtagonistGenome child = (self_adaptive_.enabled || line_sigma > 0.0)
            ? crossoverLine(*parent_a, *parent_b, allocateRuntimeGenomeId(), line_sigma)
            : crossover(*parent_a, *parent_b, allocateRuntimeGenomeId());
        mutateBoosted(child, mutation_boost);
        next_generation.push_back(std::make_unique<ProtagonistGenome>(std::move(child)));
    }

    return next_generation;
}

std::vector<std::unique_ptr<IGenome>> ProtagonistEvolution::reproduceFromArchiveGenomes(
    const std::vector<const ProtagonistGenome*>& archive_elites,
    const std::vector<IGenome*>& current_genomes,
    std::size_t population_size,
    std::size_t current_generation,
    std::size_t init_generations,
    double line_sigma,
    double mutation_boost,
    double elite_clone_fraction) {
    if (current_genomes.empty() || population_size == 0) {
        return {};
    }

    GenomeId max_id = kInvalidGenomeId;
    for (const IGenome* genome : current_genomes) {
        if (genome != nullptr && genome->id().value > max_id.value) {
            max_id = genome->id();
        }
    }
    if (max_id != kInvalidGenomeId) {
        ensureRuntimeGenomeIdAtLeast(GenomeId{max_id.value + 1});
    }

    std::vector<const ProtagonistGenome*> valid_archive_elites;
    valid_archive_elites.reserve(archive_elites.size());
    for (const ProtagonistGenome* elite : archive_elites) {
        if (elite != nullptr) {
            valid_archive_elites.push_back(elite);
        }
    }

    std::vector<std::unique_ptr<IGenome>> next_generation;
    next_generation.reserve(population_size);

    const bool in_init_phase = current_generation < init_generations;
    if (!in_init_phase) {
        elite_clone_fraction = sanitiseArchiveCloneFraction(elite_clone_fraction);
        const std::size_t clone_budget = archiveCloneBudget(population_size, elite_clone_fraction);
        std::size_t clones_added = 0;
        const std::size_t start = (elite_clone_fraction < 1.0 && !valid_archive_elites.empty())
            ? current_generation % valid_archive_elites.size()
            : 0;
        for (std::size_t offset = 0; offset < valid_archive_elites.size(); ++offset) {
            if (clones_added >= clone_budget) break;
            const ProtagonistGenome* elite =
                valid_archive_elites[(start + offset) % valid_archive_elites.size()];
            auto child = std::make_unique<ProtagonistGenome>(*elite);
            child->setId(allocateRuntimeGenomeId());
            next_generation.push_back(std::move(child));
            ++clones_added;
            if (next_generation.size() >= population_size) {
                return next_generation;
            }
        }
    }

    const bool use_archive = !in_init_phase && valid_archive_elites.size() >= 2;
    std::uniform_int_distribution<std::size_t> archive_dist(
        0, valid_archive_elites.empty() ? 0 : valid_archive_elites.size() - 1);
    std::uniform_int_distribution<std::size_t> pop_dist(0, current_genomes.size() - 1);

    auto pick_parent = [&]() -> const ProtagonistGenome* {
        if (use_archive) {
            return valid_archive_elites[archive_dist(rng_)];
        }
        IGenome* g = current_genomes[pop_dist(rng_)];
        return g != nullptr ? dynamic_cast<const ProtagonistGenome*>(g) : nullptr;
    };

    while (next_generation.size() < population_size) {
        const ProtagonistGenome* parent_a = pick_parent();
        const ProtagonistGenome* parent_b = pick_parent();
        if (parent_a == nullptr || parent_b == nullptr) {
            break;
        }
        ProtagonistGenome child = (self_adaptive_.enabled || line_sigma > 0.0)
            ? crossoverLine(*parent_a, *parent_b, allocateRuntimeGenomeId(), line_sigma)
            : crossover(*parent_a, *parent_b, allocateRuntimeGenomeId());
        mutateBoosted(child, mutation_boost);
        next_generation.push_back(std::make_unique<ProtagonistGenome>(std::move(child)));
    }

    return next_generation;
}

const ProtagonistGenome* ProtagonistEvolution::findGenome(const std::vector<IGenome*>& current_genomes,
                                                          GenomeId id) const {
    for (const IGenome* genome : current_genomes) {
        if (genome != nullptr && genome->id() == id) {
            return dynamic_cast<const ProtagonistGenome*>(genome);
        }
    }
    return nullptr;
}

}  // namespace neuro::routes::protagonist
