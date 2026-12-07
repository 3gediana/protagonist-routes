#include "runtime/BootstrapPopulation.h"

#include "brain/DNCMemory.h"
#include "brain/ProtagonistBrain.h"
#include "brain/ProtagonistGenome.h"
#include "capability/CaveHideCapability.h"
#include "capability/SocialActionCapability.h"
#include "capability/ChopTreeCapability.h"
#include "capability/CraftSpearCapability.h"
#include "capability/DrinkWaterCapability.h"
#include "capability/BackgroundMemoryWriteCapability.h"
#include "capability/ChooseBuildingTypeCapability.h"
#include "capability/IgniteFireCapability.h"
#include "capability/JuvenileForageSeekCapability.h"
#include "capability/MateSeekCapability.h"
#include "capability/GoalActionAssistCapability.h"
#include "capability/GoalAwareDropCapability.h"
#include "capability/HungerForageSeekCapability.h"
#include "capability/NurseryPickUpCapability.h"
#include "capability/PreySeekCapability.h"
#include "capability/ProtagonistHuntCapability.h"
#include "capability/StealthCapability.h"
#include "capability/ThermalTickCapability.h"
#include "capability/ThrowCarriedObjectCapability.h"
#include "core/agent/Agent.h"
#include "core/brain/fixed/FixedTopologyBrain.h"
#include "core/brain/fixed/FixedTopologyGenome.h"
#include "core/capability/AttackCapability.h"
#include "core/capability/DriveTickCapability.h"
#include "core/capability/EatCapability.h"
#include "core/capability/EmitSignalCapability.h"
#include "core/capability/FleeCapability.h"
#include "core/capability/MoveCapability.h"
#include "core/capability/PredatorHuntCapability.h"
#include "core/brain/neat/NeatBrain.h"
#include "core/brain/neat/NeatGenome.h"
#include "core/perception/InfectionPerception.h"
#include "core/perception/NearestFoodPerception.h"
#include "core/perception/FoodKindPerception.h"
#include "core/perception/SeasonPerception.h"
#include "core/perception/SelfPerception.h"
#include "core/perception/SignalPerception.h"
#include "core/perception/TerrainPerception.h"
#include "core/perception/TimeOfDayPerception.h"
#include "core/perception/WeatherPerception.h"
#include "perception/AgentSocialPerception.h"
#include "perception/BackgroundMemoryReadPerception.h"
#include "perception/BasePerception.h"
#include "perception/CarriedObjectPerception.h"
#include "perception/CavePerception.h"
#include "perception/DangerPerception.h"
#include "perception/FovGate.h"
#include "perception/GoalContextPerception.h"
#include "perception/KinPerception.h"
#include "perception/MemoryCognitionPerception.h"
#include "perception/MemoryTrialPerception.h"
#include "perception/ObjectLogisticsPerception.h"
#include "perception/BorderPerception.h"
#include "perception/ProtagonistRhythmPerception.h"
#include "perception/ProtagonistWarmthDrivePerception.h"
#include "perception/SelfHeadingPerception.h"
#include "perception/StockpilePerception.h"
#include "perception/SurvivalStatePerception.h"
#include "perception/TaskContextPerception.h"
#include "perception/TerritorySocialPerception.h"
#include "perception/TreePerception.h"
#include "perception/WaterPerception.h"
#include "perception/WeaponPerception.h"
#include "perception/WorldHistoryPerception.h"
#include "perception/WorksitePerception.h"
#include "core/interfaces/IGenome.h"
#include "core/world/World2D.h"
#include "core/world/layers/AgentLayer.h"
#include "world/BaseLayer.h"
#include "world/PopulationLayer.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <random>
#include <stdexcept>

namespace neuro::routes::protagonist {

namespace {

Vec2 randomPosition(const Vec2& size, std::mt19937& rng) {
    std::uniform_real_distribution<float> x_dist(0.0f, size.x);
    std::uniform_real_distribution<float> y_dist(0.0f, size.y);
    return Vec2{x_dist(rng), y_dist(rng)};
}

Vec2 nurseryPosition(const Vec2& size,
                     const BaseLayer* base_layer,
                     std::mt19937& rng,
                     float radius_multiplier = 0.85f) {
    if (base_layer == nullptr) {
        return randomPosition(size, rng);
    }

    std::uniform_real_distribution<float> angle_dist(0.0f, 6.28318530718f);
    std::uniform_real_distribution<float> radius_dist(0.0f, base_layer->nestRadius() * radius_multiplier);
    const float angle = angle_dist(rng);
    const float radius = radius_dist(rng);
    Vec2 position = base_layer->nestCenter() + Vec2{std::cos(angle) * radius, std::sin(angle) * radius};
    position.x = std::clamp(position.x, 0.0f, size.x);
    position.y = std::clamp(position.y, 0.0f, size.y);
    return position;
}

void initializePopulationLayerIds(World2D& world, std::uint64_t min_next_genome_id = 1) {
    auto* population_layer = world.getLayer<PopulationLayer>();
    auto* agent_layer = world.getLayer<AgentLayer>();
    if (population_layer == nullptr || agent_layer == nullptr) return;

    std::uint64_t max_agent_id = 0;
    std::uint64_t max_genome_id = 0;
    std::uint64_t max_lineage_id = 0;
    for (const Agent* agent : agent_layer->agents()) {
        if (agent == nullptr) continue;
        max_agent_id = std::max(max_agent_id, agent->id().value);
        max_genome_id = std::max(max_genome_id, agent->genomeId().value);
        max_lineage_id = std::max(max_lineage_id, agent->lineageId());
    }
    population_layer->setNextIds(max_agent_id + 1,
                                    std::max(max_genome_id + 1, min_next_genome_id),
                                    max_lineage_id + 1);
}

bool hasBackgroundAgents(const ProtagonistEcologyConfig& config) {
    if (config.background.forager_count > 0 || config.background.predator_count > 0) {
        return true;
    }
    for (const auto& slot : config.background.slots) {
        if (slot.count > 0) return true;
    }
    return false;
}

}  // namespace

std::size_t protagonistSensoryDim(const ProtagonistEcologyConfig& config) {
    const bool has_tree_curriculum = config.tree.enabled && config.objects.enabled && config.base.enabled;
    const bool has_tool_curriculum = config.objects.enabled && config.base.enabled;

    std::size_t sensory_dim = 0;
    sensory_dim += 2;
    sensory_dim += 3;
    sensory_dim += BasePerception::kDim;
    if (config.water.enabled) {
        sensory_dim += WaterPerception::kDim;
    }
    if (config.survival.enabled) {
        sensory_dim += SurvivalStatePerception::kDim;
    }
    if (hasBackgroundAgents(config)) {
        sensory_dim += AgentSocialPerception::kDim;
    }
    if (has_tree_curriculum) {
        sensory_dim += TreePerception::kDim;
    }
    if (has_tool_curriculum) {
        sensory_dim += CarriedObjectPerception::kDim;
        sensory_dim += StockpilePerception::kDim;
        sensory_dim += WeaponPerception::kDim;
    }
    if (config.objects.enabled) {
        sensory_dim += ObjectLogisticsPerception::kDim;
    }
    if (config.campfire.enabled) {
        sensory_dim += DangerPerception::kDim;
    }
    if (config.worksite.enabled) {
        sensory_dim += WorksitePerception::kDim;
    }
    if (config.terrain_enabled) {
        sensory_dim += TerrainPerception::kDim;
    }
    if (config.signal.enabled) {
        sensory_dim += SignalPerception::featureDim(config.signal.channels);
    }
    if (config.memory_trial.enabled && !config.memory_trial.leak_free_cue_channels) {
        sensory_dim += MemoryTrialPerception::kDim;
    }
    // Memory V2 cognition input
    if (config.protagonist.memory_cognition_enabled) {
        sensory_dim += MemoryCognitionPerception::kDim;
    }

    // L2.6 v12 (PEARL/RL² context-conditioned policy): always reserve
    // 8 onehot inputs for the active task_template index. When
    // task_templates is empty (task_template_idx = -1) all 8 slots are
    // 0, so the brain ignores them. When non-empty, the network can
    // learn template-specific behaviour without needing to delete
    // templates from the pool.
    if (config.task_context_perception_enabled) {
        sensory_dim += TaskContextPerception::kDim;
    }

    // L2.7 v13 (HRL goal-context input): 13-onehot of the protagonist's
    // currently-active GoalType, so the worker policy can specialise
    // to the manager's high-level directive (Build / Hunt / Flee /...).
    if (config.goal_context_perception_enabled) {
        sensory_dim += GoalContextPerception::kDim;
    }

    // Realism (2026-05-30): protagonist environmental perception. Mirrors
    // attachBackgroundCommonSensors / computeBackgroundSensoryDim so the
    // protagonist now senses the same ambient environment the background
    // species already do. Gated per-layer; the addPerception calls in
    // createProtagonist must add exactly these same dims.
    if (config.protagonist_environment_perception_enabled) {
        if (config.day_night.enabled) sensory_dim += TimeOfDayPerception::kDim;
        if (config.season.enabled) sensory_dim += SeasonPerception::kDim;
        if (config.weather.enabled) sensory_dim += WeatherPerception::kDim;
    }

    // Candidate-1 (decision_round_9): sharpen perceptual encoding with cyclic
    // day/year phase + body-temperature trend. Separate flag -> separate fresh
    // lineage. The addPerception call in createProtagonist must add exactly
    // ProtagonistRhythmPerception::kDim dims, in this same trailing position.
    if (config.protagonist_rhythm_perception_enabled) {
        sensory_dim += ProtagonistRhythmPerception::kDim;
    }

    // Candidate-2 (decision_round_10): homeostatic warmth-drive. Independent
    // flag -> separate fresh lineage; NOT stacked with candidate-1. The
    // addPerception call in createProtagonist must add exactly
    // ProtagonistWarmthDrivePerception::kDim dims in this same trailing position.
    if (config.protagonist_warmth_drive_enabled) {
        sensory_dim += ProtagonistWarmthDrivePerception::kDim;
    }

    // Border proprioception (2026-06-10 Devin): normalized position + wall
    // closeness ramps. The addPerception call in createProtagonist must add
    // exactly BorderPerception::kDim dims in this same trailing position.
    if (config.protagonist_border_perception_enabled) {
        sensory_dim += BorderPerception::kDim;
    }

    // One-pot unified bloodline (2026-06-01): when enabled, UNCONDITIONALLY
    // reserve all forward-compatible A–F perception dims so input_dim is locked
    // ONCE and phases C→F can be switched on later without a lineage reset. The
    // addPerception calls in createProtagonist MUST add exactly these dims in
    // this same trailing order.
    if (config.protagonist_unified_encoding_enabled) {
        sensory_dim += SelfHeadingPerception::kDim;      // Phase C  (+2)
        sensory_dim += KinPerception::kDim;              // Phase D  (+3, zero stub)
        sensory_dim += TerritorySocialPerception::kDim;  // Phase E  (+4, zero stub)
        sensory_dim += WorldHistoryPerception::kDim;     // Phase F  (+2, zero stub)
    }

    // Realism (2026-06): cave perception (in-cave + nearest-cave dir + dist).
    // Changes input_dim -> fresh lineage. The addPerception call in
    // createProtagonist must add exactly CavePerception::kDim dims in this
    // same trailing position.
    if (config.protagonist_cave_perception_enabled) {
        sensory_dim += CavePerception::kDim;
    }

    // Keep memory-trial cue channels trailing. BodyStateMemory only integrates
    // the first 16 raw observation channels; placing the cue earlier would let
    // that hardcoded leak solve the microtask without recurrent memory.
    if (config.memory_trial.enabled && config.memory_trial.leak_free_cue_channels) {
        sensory_dim += MemoryTrialPerception::kDim;
    }

    return sensory_dim;
}

namespace {

// One-pot Phase C annealer: difficulty = f(generation). Computes the view-cone
// half-angle for the current generation by linearly interpolating from
// fov_start_half_angle_deg down to fov_end_half_angle_deg over
// [fov_anneal_start_gen, fov_anneal_end_gen], then holding. Returns the FovParams
// (cos of the half-angle + occlusion flag) consumed by the gated perceptions.
// Set start_gen == end_gen (or start_deg == end_deg) for a fixed cone.
FovParams computeFovParams(const ProtagonistEcologyConfig& config) {
    FovParams p;
    p.enabled = config.protagonist_fov_enabled;
    p.occlusion = config.fov_occlusion_enabled;
    double half_deg = config.fov_end_half_angle_deg;
    const double span = config.fov_anneal_end_gen - config.fov_anneal_start_gen;
    if (span <= 0.0) {
        // Degenerate schedule: fixed cone at the end angle.
        half_deg = config.fov_end_half_angle_deg;
    } else {
        const double g = static_cast<double>(config.current_generation);
        double t = (g - config.fov_anneal_start_gen) / span;
        t = std::clamp(t, 0.0, 1.0);
        half_deg = config.fov_start_half_angle_deg
                   + t * (config.fov_end_half_angle_deg - config.fov_start_half_angle_deg);
    }
    half_deg = std::clamp(half_deg, 0.0, 180.0);
    constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
    p.cos_half_angle = static_cast<float>(std::cos(half_deg * kDegToRad));
    return p;
}

std::unique_ptr<IBrain> makeProtagonistBrain(const IGenome& genome,
                                             const ProtagonistEcologyConfig& config,
                                             AgentId id) {
    if (const auto* protagonist_genome = dynamic_cast<const ProtagonistGenome*>(&genome); protagonist_genome != nullptr) {
        auto brain = std::make_unique<ProtagonistBrain>(*protagonist_genome, config.compute.protagonist_dense_gpu_enabled);
        brain->setCfcResetEachTick(config.compute.protagonist_recurrent_cfc_reset_each_tick);
        brain->setNrmMultiscaleModulatorEnabled(config.compute.protagonist_nrm_multiscale_modulator_enabled);
        brain->setNrmMultiscaleMaxTauSeconds(config.compute.protagonist_nrm_multiscale_max_tau_seconds);
        return brain;
    }

    if (config.compute.protagonist_neuromodulated_recurrent_enabled) {
        std::mt19937 rng(config.random_seed + static_cast<std::uint32_t>(id.value * 31));
        auto generated = ProtagonistGenome::random(
            GenomeId{id.value},
            protagonistSensoryDim(config),
            config.compute.protagonist_neuromodulated_recurrent_hidden_dim,
            config.protagonist.memory_cells,
            config.protagonist.memory_slots,
            config.protagonist.read_heads,
            config.protagonist.action_dim,
            rng,
            ProtagonistBrainArchitecture::NeuromodulatedRecurrent,
            0,
            config.compute.protagonist_neuromodulated_recurrent_modulator_dim);
        auto brain = std::make_unique<ProtagonistBrain>(*generated, false);
        brain->setNrmMultiscaleModulatorEnabled(config.compute.protagonist_nrm_multiscale_modulator_enabled);
        brain->setNrmMultiscaleMaxTauSeconds(config.compute.protagonist_nrm_multiscale_max_tau_seconds);
        return brain;
    }

    if (config.compute.protagonist_recurrent_cfc_enabled) {
        std::mt19937 rng(config.random_seed + static_cast<std::uint32_t>(id.value * 31));
        auto generated = ProtagonistGenome::random(
            GenomeId{id.value},
            protagonistSensoryDim(config),
            config.compute.protagonist_recurrent_cfc_hidden_dim,
            config.protagonist.memory_cells,
            config.protagonist.memory_slots,
            config.protagonist.read_heads,
            config.protagonist.action_dim,
            rng,
            ProtagonistBrainArchitecture::BottleneckCfc,
            config.compute.protagonist_recurrent_cfc_backbone_dim);
        auto brain = std::make_unique<ProtagonistBrain>(*generated, false);
        brain->setCfcResetEachTick(config.compute.protagonist_recurrent_cfc_reset_each_tick);
        brain->setNrmMultiscaleModulatorEnabled(config.compute.protagonist_nrm_multiscale_modulator_enabled);
        brain->setNrmMultiscaleMaxTauSeconds(config.compute.protagonist_nrm_multiscale_max_tau_seconds);
        return brain;
    }

    return std::make_unique<ProtagonistBrain>(
        protagonistSensoryDim(config),
        config.protagonist.hidden_dim,
        config.protagonist.memory_cells,
        config.protagonist.memory_slots,
        config.protagonist.read_heads,
        config.protagonist.action_dim,
        config.random_seed + static_cast<std::uint32_t>(id.value * 31),
        config.compute.protagonist_dense_gpu_enabled);
}

std::unique_ptr<Agent> makeProtagonistAgent(AgentId id,
                                       GenomeId genome_id,
                                       const ProtagonistGenome* genome,
                                       const ProtagonistEcologyConfig& config,
                                       const BaseLayer* base_layer,
                                       std::mt19937& rng) {
    constexpr SimTimeSeconds kMaxAge = 4000.0;
    constexpr float kInitialEnergy = 120.0f;
    constexpr float kMoveCost = 0.01f;
    constexpr float kMovementFactor = 0.002f;
    constexpr float kEatRadius = 6.0f;
    constexpr float kSignalRadius = 16.0f;
    constexpr float kSocialSenseRadius = 24.0f;
    constexpr float kTreeSenseRadius = 30.0f;
    constexpr float kThrowSpeed = 7.5f;
    constexpr float kThrowRadius = 14.0f;
    constexpr float kWeaponSenseRadius = 20.0f;
    constexpr float kObjectSenseRadius = 18.0f;
    constexpr float kPickRadius = 5.0f;
    constexpr float kDangerSenseRadius = 28.0f;
    constexpr float kWorksiteSenseRadius = 28.0f;
    constexpr float kWaterSenseRadius = 36.0f;
    constexpr float kEatRate = 48.0f;

    const bool has_tree_curriculum = config.tree.enabled && config.objects.enabled && config.base.enabled;
    const bool has_tool_curriculum = config.objects.enabled && config.base.enabled;

    const std::size_t sensory_dim = protagonistSensoryDim(config);

    // One-pot (PHASE D/E reserved action outputs): when unified encoding
    // locks the I/O layout, reserve a fixed block of action outputs for
    // not-yet-active phase capabilities (D feed-offspring x1, E mark-territory
    // x1 + evict-intruder x1) so action_dim is fixed once and future phases
    // reuse the checkpoint instead of retraining. The matching genome weights
    // are 0 (see ProtagonistGenome::extendActionDim), so the reserved outputs
    // stay identically 0 until a real capability replaces ReservedActionCapability.
    constexpr std::size_t kUnifiedReservedActionOutputs = 3;
    const std::size_t reserved_action_dim =
        config.protagonist_unified_encoding_enabled ? kUnifiedReservedActionOutputs : 0;
    const std::size_t required_action_dim = 2
        + (config.signal.enabled ? config.signal.channels : 0)
        + (config.water.enabled && config.survival.enabled ? 1 : 0)
        + (hasBackgroundAgents(config) ? 2 : 0)
        + (has_tree_curriculum ? 1 : 0)
        + (has_tool_curriculum ? 3 : 0)
        + (config.objects.enabled ? 2 : 0)
        + (config.protagonist.building_type_choice_enabled ? 4 : 0)  // L5 #6
        + (config.campfire.enabled ? 1 : 0)  // ignite-fire skill (1 output)
        + reserved_action_dim;
    if (config.protagonist.action_dim != required_action_dim) {
        throw std::runtime_error("protagonist action_dim does not match configured move/signal capability outputs"
                                 " (configured=" + std::to_string(config.protagonist.action_dim)
                                 + " required=" + std::to_string(required_action_dim)
                                 + " reserved=" + std::to_string(reserved_action_dim) + ")");
    }

    std::unique_ptr<IBrain> brain;
    std::unique_ptr<ProtagonistGenome> generated_genome;
    if (genome != nullptr) {
        brain = makeProtagonistBrain(*genome, config, id);
    } else if (config.compute.protagonist_recurrent_cfc_enabled
               && config.compute.protagonist_neuromodulated_recurrent_enabled) {
        throw std::runtime_error("compute protagonist recurrent architecture flags are mutually exclusive");
    } else if (config.compute.protagonist_neuromodulated_recurrent_enabled) {
        std::mt19937 brain_rng(config.random_seed + static_cast<std::uint32_t>(id.value * 31));
        generated_genome = ProtagonistGenome::random(
            genome_id,
            sensory_dim,
            config.compute.protagonist_neuromodulated_recurrent_hidden_dim,
            config.protagonist.memory_cells,
            config.protagonist.memory_slots,
            config.protagonist.read_heads,
            config.protagonist.action_dim,
            brain_rng,
            ProtagonistBrainArchitecture::NeuromodulatedRecurrent,
            0,
            config.compute.protagonist_neuromodulated_recurrent_modulator_dim);
        auto nrm_brain = std::make_unique<ProtagonistBrain>(*generated_genome, false);
        nrm_brain->setNrmMultiscaleModulatorEnabled(config.compute.protagonist_nrm_multiscale_modulator_enabled);
        nrm_brain->setNrmMultiscaleMaxTauSeconds(config.compute.protagonist_nrm_multiscale_max_tau_seconds);
        brain = std::move(nrm_brain);
    } else if (config.compute.protagonist_recurrent_cfc_enabled) {
        std::mt19937 brain_rng(config.random_seed + static_cast<std::uint32_t>(id.value * 31));
        generated_genome = ProtagonistGenome::random(
            genome_id,
            sensory_dim,
            config.compute.protagonist_recurrent_cfc_hidden_dim,
            config.protagonist.memory_cells,
            config.protagonist.memory_slots,
            config.protagonist.read_heads,
            config.protagonist.action_dim,
            brain_rng,
            ProtagonistBrainArchitecture::BottleneckCfc,
            config.compute.protagonist_recurrent_cfc_backbone_dim);
        auto cfc_brain = std::make_unique<ProtagonistBrain>(*generated_genome, false);
        cfc_brain->setCfcResetEachTick(config.compute.protagonist_recurrent_cfc_reset_each_tick);
        brain = std::move(cfc_brain);
    } else if (config.population.protagonist_inworld_reproduction_enabled) {
        std::mt19937 brain_rng(config.random_seed + static_cast<std::uint32_t>(id.value * 31));
        generated_genome = ProtagonistGenome::random(
            genome_id,
            sensory_dim,
            config.protagonist.hidden_dim,
            config.protagonist.memory_cells,
            config.protagonist.memory_slots,
            config.protagonist.read_heads,
            config.protagonist.action_dim,
            brain_rng,
            ProtagonistBrainArchitecture::DenseDnc);
        brain = std::make_unique<ProtagonistBrain>(*generated_genome,
                                                   config.compute.protagonist_dense_gpu_enabled);
    } else {
        brain = std::make_unique<ProtagonistBrain>(
            sensory_dim,
            config.protagonist.hidden_dim,
            config.protagonist.memory_cells,
            config.protagonist.memory_slots,
            config.protagonist.read_heads,
            config.protagonist.action_dim,
            config.random_seed + static_cast<std::uint32_t>(id.value * 31),
            config.compute.protagonist_dense_gpu_enabled);
    }

    auto agent = std::make_unique<Agent>(
        id,
        genome_id,
        std::move(brain),
        nurseryPosition(config.world_size, base_layer, rng),
        kInitialEnergy,
        20,
        1.0f);

    agent->addPerception(std::make_unique<SelfPerception>(kInitialEnergy, kMaxAge));
    agent->addPerception(std::make_unique<NearestFoodPerception>());
    agent->addPerception(std::make_unique<BasePerception>());
    if (config.water.enabled) {
        agent->addPerception(std::make_unique<WaterPerception>(
            kWaterSenseRadius,
            config.water.direction_requires_visibility));
    }
    if (config.survival.enabled) {
        agent->addPerception(std::make_unique<SurvivalStatePerception>());
    }
    if (hasBackgroundAgents(config)) {
        agent->addPerception(std::make_unique<AgentSocialPerception>(kSocialSenseRadius, config.protagonist.peer_count_perception_enabled));
    }
    if (has_tree_curriculum) {
        agent->addPerception(std::make_unique<TreePerception>(kTreeSenseRadius, config.protagonist.chop_radius));
    }
    if (has_tool_curriculum) {
        agent->addPerception(std::make_unique<CarriedObjectPerception>());
        agent->addPerception(std::make_unique<StockpilePerception>());
        agent->addPerception(std::make_unique<WeaponPerception>(kWeaponSenseRadius));
    }
    if (config.objects.enabled) {
        agent->addPerception(std::make_unique<ObjectLogisticsPerception>(kObjectSenseRadius));
    }
    if (config.campfire.enabled) {
        // Phase C: gate fire perception by the annealed view-cone/occlusion
        // (no-op when protagonist_fov_enabled is false).
        agent->addPerception(std::make_unique<DangerPerception>(kDangerSenseRadius, computeFovParams(config)));
    }
    if (config.worksite.enabled) {
        agent->addPerception(std::make_unique<WorksitePerception>(
            kWorksiteSenseRadius,
            config.worksite.direction_requires_visibility,
            config.worksite.direction_cue_duration_seconds));
    }
    if (config.terrain_enabled) {
        agent->addPerception(std::make_unique<TerrainPerception>(config.terrain.height_scale));
    }
    if (config.signal.enabled) {
        agent->addPerception(std::make_unique<SignalPerception>(config.signal.channels, kSignalRadius));
    }
    if (config.memory_trial.enabled && !config.memory_trial.leak_free_cue_channels) {
        agent->addPerception(std::make_unique<MemoryTrialPerception>());
    }
    // Memory V2 Cognition Perception
    if (config.protagonist.memory_cognition_enabled) {
        agent->addPerception(std::make_unique<MemoryCognitionPerception>());
    }

    // L2.6 v12 task context perception (PEARL/RL² context-conditioned).
    // Always last so the order matches protagonistSensoryDim().
    if (config.task_context_perception_enabled) {
        agent->addPerception(std::make_unique<TaskContextPerception>());
    }

    // L2.7 v13 goal context perception (HRL worker conditioning).
    if (config.goal_context_perception_enabled) {
        agent->addPerception(std::make_unique<GoalContextPerception>());
    }

    // Realism (2026-05-30): environmental perception, matching the dim
    // summation in protagonistSensoryDim. Lets protagonists sense the
    // ambient world (time-of-day / season / weather) the background
    // species already perceive.
    if (config.protagonist_environment_perception_enabled) {
        if (config.day_night.enabled) agent->addPerception(std::make_unique<TimeOfDayPerception>());
        if (config.season.enabled) agent->addPerception(std::make_unique<SeasonPerception>());
        if (config.weather.enabled) agent->addPerception(std::make_unique<WeatherPerception>());
    }

    // Candidate-1 (decision_round_9): rhythm perception (cyclic day/year phase
    // + body-temp trend). Must match the dim summation in protagonistSensoryDim
    // (added last, after environmental perception).
    if (config.protagonist_rhythm_perception_enabled) {
        agent->addPerception(std::make_unique<ProtagonistRhythmPerception>());
    }

    // Candidate-2 (decision_round_10): homeostatic warmth-drive (proactive
    // warmth need + body-temp trend). Must match the dim summation in
    // protagonistSensoryDim (added last, after candidate-1).
    if (config.protagonist_warmth_drive_enabled) {
        agent->addPerception(std::make_unique<ProtagonistWarmthDrivePerception>());
    }

    // Border proprioception (2026-06-10 Devin). Must match the dim summation
    // in protagonistSensoryDim (added last, after warmth-drive).
    if (config.protagonist_border_perception_enabled) {
        agent->addPerception(std::make_unique<BorderPerception>());
    }

    // One-pot unified bloodline (2026-06-01): reserve all A–F perception
    // channels. SelfHeading carries real signal (Phase C proprioception);
    // kin/territory/world-history now carry REAL signals (genetic relatedness,
    // dominance/territory/rival, structure-development/world-age). The one-pot
    // zeroed weights keep activation-day behavior unchanged.
    // Order MUST match the dim summation in protagonistSensoryDim.
    if (config.protagonist_unified_encoding_enabled) {
        agent->addPerception(std::make_unique<SelfHeadingPerception>());
        agent->addPerception(std::make_unique<KinPerception>(kSocialSenseRadius, config.protagonist.kin_perception_enabled));
        agent->addPerception(std::make_unique<TerritorySocialPerception>(kSocialSenseRadius, config.protagonist.social_memory_perception_enabled));
        agent->addPerception(std::make_unique<WorldHistoryPerception>(kSocialSenseRadius));
    }

    // Realism (2026-06): cave perception. Added last so it matches the
    // trailing CavePerception::kDim term in protagonistSensoryDim.
    if (config.protagonist_cave_perception_enabled) {
        agent->addPerception(std::make_unique<CavePerception>());
    }

    // Must remain the final perception and match protagonistSensoryDim().
    if (config.memory_trial.enabled && config.memory_trial.leak_free_cue_channels) {
        agent->addPerception(std::make_unique<MemoryTrialPerception>());
    }

    agent->addCapability(std::make_unique<MoveCapability>(2.2f, kMoveCost, kMovementFactor, 20, false, config.movement_velocity_inertia));
    // Realism (2026-06): a protagonist that enters a cave becomes invisible to
    // out-of-cave observers (same hide_in_terrain mechanic SmallForager uses),
    // so caves are a real predator-safe refuge. Passive (consumedOutputs()==0),
    // so this does NOT change the action dimension.
    agent->addCapability(std::make_unique<CaveHideCapability>());
    if (config.protagonist.goal_action_assist_enabled) {
        agent->addCapability(std::make_unique<GoalActionAssistCapability>(5.0f, kPickRadius));
    }
    if (config.protagonist.hunger_forage_seek_enabled) {
        agent->addCapability(std::make_unique<HungerForageSeekCapability>(
            config.protagonist.hunger_forage_sense_radius,
            std::min(config.protagonist.hunger_forage_stop_distance, kEatRadius - 0.5f),
            config.protagonist.hunger_forage_seek_speed,
            config.protagonist.hunger_forage_cost,
            config.protagonist.hunger_forage_energy_threshold));
    }
    if (config.protagonist.mate_seek_enabled) {
        agent->addCapability(std::make_unique<MateSeekCapability>(
            config.protagonist.mate_seek_sense_radius,
            config.protagonist.mate_seek_local_radius,
            config.protagonist.mate_seek_speed,
            config.protagonist.mate_seek_cost,
            config.protagonist.mate_seek_threat_abort_radius,
            std::max(config.protagonist.mate_seek_min_energy,
                     config.population.reproduction_min_energy)));
    }
    agent->addCapability(std::make_unique<EatCapability>(kEatRadius, kEatRate));
    if (config.signal.enabled) {
        agent->addCapability(std::make_unique<EmitSignalCapability>(
            config.signal.channels,
            config.signal.protagonist_emit_cost,
            config.signal.protagonist_emit_enabled,
            config.signal.protagonist_emit_threshold));
    }
    if (config.water.enabled && config.survival.enabled) {
        agent->addCapability(std::make_unique<DrinkWaterCapability>());
    }
    if (hasBackgroundAgents(config)) {
        agent->addCapability(std::make_unique<ProtagonistHuntCapability>(
            config.protagonist.hunt_radius,
            config.protagonist.hunt_damage,
            config.protagonist.hunt_energy_gain,
            config.protagonist.hunt_cost,
            config.protagonist.hunt_enabled,
            config.protagonist.hunt_toughness_energy_gain_coefficient,
            config.protagonist.hunt_share_threshold_energy,
            config.protagonist.hunt_threshold_wound_payoff));
        agent->addCapability(std::make_unique<FleeCapability>(16.0f, 3.0f, 0.03f));
    }
    if (has_tree_curriculum) {
        agent->addCapability(std::make_unique<ChopTreeCapability>(config.protagonist.chop_radius,
                                                                  config.protagonist.chop_damage,
                                                                  config.protagonist.chop_energy_cost,
                                                                  /*activation_threshold=*/0.5f,
                                                                  config.protagonist.chop_progress_reward));
    }
    if (has_tool_curriculum) {
        agent->addCapability(std::make_unique<CraftSpearCapability>(
            config.craft.energy_cost,
            config.craft.activation_threshold,
            config.craft.require_in_base,
            config.craft.require_stone,
            config.craft.respect_worksite_reservation));
        agent->addCapability(std::make_unique<ThrowCarriedObjectCapability>(
            kThrowSpeed, kThrowRadius, 10.0f, 18.0f, 0.02f, 4.0f,
            config.protagonist.throw_skip_protagonist_targets,
            config.protagonist.throw_skip_large_herbivore_targets));
    }
    if (config.objects.enabled) {
        agent->addCapability(std::make_unique<NurseryPickUpCapability>(kPickRadius, config.objects.pickup_energy_cost, config.objects.action_cooldown_seconds));
        agent->addCapability(std::make_unique<GoalAwareDropCapability>(config.objects.drop_energy_cost, config.objects.action_cooldown_seconds));
    }
    // L5 #6: protagonist's BuildingType vote (4 outputs). Order matches
    // the required_action_dim summation above (last, after objects).
    if (config.protagonist.building_type_choice_enabled) {
        agent->addCapability(std::make_unique<ChooseBuildingTypeCapability>());
    }
    // Realism (2026-06): agent-driven fire making. Claims the LAST action
    // output (1), so it appends after the building-type vote -- order MUST
    // match the final term in required_action_dim above. Lets a protagonist
    // spend firewood to light/refuel a nearby campfire on demand instead of
    // the world handing out lightning-lit fires.
    if (config.campfire.enabled) {
        agent->addCapability(std::make_unique<IgniteFireCapability>());
    }

    // One-pot reserved action outputs (PHASE D/E). Registered last among
    // output-consuming capabilities so the reserved slots are the final
    // kUnifiedReservedActionOutputs indices of the action vector, matching the
    // zero-filled columns produced by ProtagonistGenome::extendActionDim.
    // These now carry REAL effects (feed-kin / mark[honest no-op] / evict-
    // intruder), computed from data already in the sim. The genome weights
    // feeding them are zeroed by the one-pot surgery, so every output stays 0
    // until a PE run grows them -- activation-day behavior is unchanged.
    if (reserved_action_dim > 0) {
        agent->addCapability(
            std::make_unique<SocialActionCapability>(reserved_action_dim, kSocialSenseRadius, 0.5f, 8.0f, 40.0f, 4.0f, 5.0f, 2.0f, config.protagonist.social_action_enabled,
            config.protagonist.social_feed_enabled,
            config.protagonist.social_mark_enabled,
            config.protagonist.social_evict_enabled));
    }

    // L2.2 v2: drive tick (last so it sees foodEatenThisTick from
    // EatCapability). consumedOutputs = 0; safe to add unconditionally.
    agent->addCapability(std::make_unique<DriveTickCapability>(kSocialSenseRadius));

    // L1 (Final Blueprint): thermal regulation per R-001. All living
    // entities have core_temperature_; ThermalTickCapability integrates
    // season + day-night + fire warming + metabolic heat each tick.
    agent->addCapability(std::make_unique<ThermalTickCapability>());

    // L2.2 v2: protagonist setpoint = 0 across all 5 drives ("all
    // discomforts are bad"). The species comparison table in spec § 2.1
    // is for background species; protagonist starts uniform-0.
    Agent::DriveSetpoints sp{};
    agent->setDriveSetpoints(sp);

    if (config.population.protagonist_inworld_reproduction_enabled) {
        if (genome != nullptr) {
            agent->setGenomeArchive(genome->clone());
        } else if (generated_genome != nullptr) {
            agent->setGenomeArchive(generated_genome->clone());
        }
    }

    return agent;
}

std::size_t computeBackgroundSensoryDim(const ProtagonistEcologyConfig& config) {
    std::size_t dim = 0;
    dim += SelfPerception(100.0f, 3000.0).dim();
    dim += NearestFoodPerception().dim();
    if (config.background.kind_aware_food_perception_enabled) {
        dim += FoodKindPerception::kDim;
    }
    dim += AgentSocialPerception::kDim;
    if (config.background.border_perception_enabled) {
        dim += BorderPerception::kDim;
    }
    if (config.background.cave_perception_enabled) {
        dim += CavePerception::kDim;
    }
    if (config.day_night.enabled) {
        dim += TimeOfDayPerception::kDim;
    }
    if (config.season.enabled) {
        dim += SeasonPerception::kDim;
    }
    // Layer 2 (FINAL_BLUEPRINT.md §2.3): weather perception (6-dim one-hot).
    // MUST match the addPerception ordering in addBackgroundCommonPerceptions
    // below — otherwise brain sensory_dim mismatches actual perception
    // output and we get OOB reads at first forward.
    if (config.weather.enabled) {
        dim += WeatherPerception::kDim;
    }
    if (config.disease.enabled) {
        dim += InfectionPerception::kDim;
    }
    // Background species used to be deaf - they had no SignalPerception, so
    // protagonist warning shouts and inter-prey signaling were invisible to
    // them. Adding it here lets prey react to alarm calls and predators
    // pick up communication-driven prey-aggregation cues, which is exactly
    // the kind of "the world can be understood" that the project aims for.
    if (config.signal.enabled) {
        dim += SignalPerception::featureDim(config.signal.channels);
    }
    // L5 #9: DNC read_vectors (added LAST so capability/perception ordering
    // in attachBackgroundCommonSensors matches the dim summation here).
    if (config.background.dnc_memory.enabled) {
        dim += config.background.dnc_memory.word_size * config.background.dnc_memory.read_heads;
    }
    return dim;
}

void attachBackgroundCommonSensors(Agent& agent,
                                   const ProtagonistEcologyConfig& config,
                                   float initial_energy,
                                   float social_sense_radius = 18.0f) {
    agent.addPerception(std::make_unique<SelfPerception>(initial_energy, 3000.0));
    agent.addPerception(std::make_unique<NearestFoodPerception>());
    if (config.background.kind_aware_food_perception_enabled) {
        agent.addPerception(std::make_unique<FoodKindPerception>());
    }
    agent.addPerception(std::make_unique<AgentSocialPerception>(social_sense_radius));
    if (config.background.border_perception_enabled) {
        agent.addPerception(std::make_unique<BorderPerception>());
    }
    if (config.background.cave_perception_enabled) {
        agent.addPerception(std::make_unique<CavePerception>());
    }
    if (config.day_night.enabled) {
        agent.addPerception(std::make_unique<TimeOfDayPerception>());
    }
    if (config.season.enabled) {
        agent.addPerception(std::make_unique<SeasonPerception>());
    }
    // Layer 2 (FINAL_BLUEPRINT.md §2.3): weather perception (6-dim one-hot).
    if (config.weather.enabled) {
        agent.addPerception(std::make_unique<WeatherPerception>());
    }
    if (config.disease.enabled) {
        agent.addPerception(std::make_unique<InfectionPerception>(8.0f));
    }
    if (config.signal.enabled) {
        // Same SignalPerception protagonist uses, sized to match the world's
        // configured channel count. Radius 16 keeps the signal field cheap
        // for background species while still letting an alarm call reach
        // immediate neighbours.
        agent.addPerception(std::make_unique<SignalPerception>(config.signal.channels, /*perception_radius=*/16.0f));
    }
    // L5 #9: DNC read_vectors perception (last to match the dim-summation
    // order in computeBackgroundSensoryDim).
    if (config.background.dnc_memory.enabled) {
        const std::size_t rv_dim = config.background.dnc_memory.word_size
                                 * config.background.dnc_memory.read_heads;
        agent.addPerception(std::make_unique<BackgroundMemoryReadPerception>(rv_dim));
    }
}

// L5 #9: extra output slots claimed by BackgroundMemoryWriteCapability.
// Returns 0 when the feature is disabled so existing checkpoints keep
// loading. Added unconditionally to backgroundOutputDim() inputs.
std::size_t backgroundMemoryInterfaceDim(const ProtagonistEcologyConfig& config) {
    if (!config.background.dnc_memory.enabled) return 0;
    return DNCMemory::interfaceDim(config.background.dnc_memory.word_size,
                                   config.background.dnc_memory.read_heads);
}

// ---------------------------------------------------------------------------
// Species factories
// Each species has a tuned MoveCapability, optional Eat/Attack/Flee/PredatorHunt,
// and species-specific stats (HP / damage / speed) shaped via capability ctor args.
// Output dim per species is computed by summing capability consumedOutputs().
// ---------------------------------------------------------------------------

std::unique_ptr<Agent> makeNeatSpeciesAgent(AgentId id,
                                            SpeciesArchetype archetype,
                                            const NeatGenome& genome,
                                            const ProtagonistEcologyConfig& config,
                                            std::mt19937& rng) {
    float initial_energy = 95.0f;
    bool predator_flag = false;
    switch (archetype) {
        case SpeciesArchetype::LargeHerbivore: initial_energy = 110.0f; break;
        case SpeciesArchetype::SmallForager:   initial_energy = 70.0f;  break;
        case SpeciesArchetype::ApexPredator:   initial_energy = 170.0f; predator_flag = true; break;
        case SpeciesArchetype::PackHunter:     initial_energy = 110.0f; predator_flag = true; break;
        case SpeciesArchetype::AmbushPredator: initial_energy = 90.0f;  predator_flag = true; break;
        case SpeciesArchetype::Scavenger:      initial_energy = 65.0f;  break;
        case SpeciesArchetype::Omnivore:       initial_energy = 100.0f; break;
        case SpeciesArchetype::Rabbit:         initial_energy = 50.0f;  break;  // Layer 3
        default: break;
    }

    auto brain = std::make_unique<NeatBrain>(genome);
    // Diagnostic: emit when brain output_dim disagrees with the expected
    // backgroundOutputDim(archetype). A mismatch points at a genome that
    // was cloned from a different-archetype parent (or a population list
    // mixup at seed time), which historically caused Layer 4 in-world
    // reproduction to crash mid-episode via Agent::applyCapabilities throw.
    if (const auto expected_out = backgroundOutputDim(archetype, &config);
        archetype != SpeciesArchetype::Protagonist
        && brain->outputDim() != expected_out) {
        spdlog::warn(
            "makeNeatSpeciesAgent: archetype={} agent_id={} genome_id={} "
            "brain.output_dim={} != expected={} (genome was likely cloned from "
            "a different-archetype parent; the agent will skip capability "
            "apply this episode)",
            static_cast<unsigned>(archetype), id.value, genome.id().value,
            brain->outputDim(), expected_out);
    }
    auto agent = std::make_unique<Agent>(
        id,
        genome.id(),
        std::move(brain),
        randomPosition(config.world_size, rng),
        initial_energy,
        20,
        1.0f);
    if (predator_flag) {
        agent->setPredator(true);
    }

    float social_sense_radius = 18.0f;
    bool meat_seeking = false;
    switch (archetype) {
        case SpeciesArchetype::ApexPredator:    social_sense_radius = 45.0f; meat_seeking = true; break;
        case SpeciesArchetype::PackHunter:      social_sense_radius = 38.0f; meat_seeking = true; break;
        case SpeciesArchetype::AmbushPredator:  social_sense_radius = 42.0f; meat_seeking = true; break;
        case SpeciesArchetype::Scavenger:       social_sense_radius = 52.0f; meat_seeking = true; break;
        case SpeciesArchetype::Omnivore:        social_sense_radius = 26.0f; break;
        default: break;
    }
    if (meat_seeking) {
        social_sense_radius *= config.background.predator_sense_radius_scale;
    }
    attachBackgroundCommonSensors(*agent, config, initial_energy, social_sense_radius);

    // Passive cave occupancy must update before action capabilities consume
    // outputs in the same tick. It consumes no outputs, so adding it first does
    // not change the brain action layout. Scavengers are aerial and never count
    // as cave-hidden merely by flying over cave terrain.
    if (archetype != SpeciesArchetype::Scavenger) {
        agent->addCapability(std::make_unique<CaveHideCapability>());
    }

    // G1 two-stage flee params for background prey archetypes. When
    // config.prey.two_stage_flee is false (default) every ctor below
    // behaves exactly like the legacy 3-arg construction.
    FleeCapability::TwoStageFleeParams prey_flee_params{};
    prey_flee_params.enabled = config.prey.two_stage_flee;
    prey_flee_params.burst_seconds = config.prey.flee_burst_seconds;
    prey_flee_params.rest_seconds = config.prey.flee_rest_seconds;
    prey_flee_params.damage_memory_seconds = config.prey.flee_damage_memory_seconds;
    const float refuge_seek_strength = config.background.cave_refuge_seek_enabled ? 0.9f : 0.0f;
    const float refuge_search_radius = config.background.cave_refuge_seek_enabled ? 120.0f : 0.0f;
    // G2 cooperative prey: 0 = built-in default (9.0).
    const float large_herbivore_threshold =
        config.prey.large_herbivore_damage_threshold > 0.0f
            ? config.prey.large_herbivore_damage_threshold
            : 9.0f;
    const float gd_radius = config.population.group_defense_radius;
    const float gd_per_ally = config.population.group_defense_per_ally;
    const float gd_max_reduction = config.population.group_defense_max_reduction;
    const float ph_radius = config.population.pack_hunt_radius;
    const float ph_base = config.population.pack_hunt_base_mult;
    const float ph_per = config.population.pack_hunt_per_predator;
    const float ph_max = config.population.pack_hunt_max_mult;

    auto add_juvenile_forage_seek = [&]() {
        if (!config.background.juvenile_forage_seek_enabled) return;
        switch (archetype) {
            case SpeciesArchetype::LargeHerbivore:
                agent->addCapability(std::make_unique<JuvenileForageSeekCapability>(100.0f, 3.5f, 0.9f, 0.0005f));
                break;
            case SpeciesArchetype::SmallForager:
                agent->addCapability(std::make_unique<JuvenileForageSeekCapability>(80.0f, 2.8f, 1.2f, 0.0005f));
                break;
            case SpeciesArchetype::Omnivore:
                agent->addCapability(std::make_unique<JuvenileForageSeekCapability>(90.0f, 3.2f, 1.0f, 0.0005f));
                break;
            case SpeciesArchetype::Rabbit:
                agent->addCapability(std::make_unique<JuvenileForageSeekCapability>(90.0f, 2.5f, 1.4f, 0.0004f));
                break;
            default:
                break;
        }
    };

    switch (archetype) {
        case SpeciesArchetype::LargeHerbivore:
            // Large grazers: slow, defensive flee, plant diet.
            // L2.1 v2: damage_threshold gates solo kills.
            // Protagonist hunt_damage=10 (default): threshold=9 allows
            // solo protagonist kills while PackHunter (4 dmg) still needs
            // 3+ wolves. With Spear (×1.6=16) the kill is even faster.
            agent->setDietPreference(0.05f);  // pure herbivore
            agent->setDamageThreshold(large_herbivore_threshold);
            agent->addCapability(std::make_unique<MoveCapability>(1.8f, 0.0035f, 0.0009f, 20, false, config.movement_velocity_inertia));
            add_juvenile_forage_seek();
            agent->addCapability(std::make_unique<EatCapability>(4.5f, 40.0f));
            agent->addCapability(std::make_unique<FleeCapability>(
                10.0f, 0.7f, 0.012f, prey_flee_params, 0.0f, 100.0f, config.prey.multi_threat_flee));
            // outputs: Move 2 + Eat 0 + Flee 1 = 3
            break;

        case SpeciesArchetype::SmallForager:
            // Small fast rodents: high speed, quick flee, plant diet.
            // L2.1 v2: damage_threshold=0 (fragile, single-bite kill).
            // CaveHideCapability makes them invisible to outside-cave
            // observers when they actually enter a cave terrain cell.
            agent->setDietPreference(0.10f);
            agent->setDamageThreshold(0.0f);
            agent->addCapability(std::make_unique<MoveCapability>(2.3f, 0.005f, 0.0011f, 20, false, config.movement_velocity_inertia));
            add_juvenile_forage_seek();
            agent->addCapability(std::make_unique<EatCapability>(3.5f, 44.0f));
            agent->addCapability(std::make_unique<FleeCapability>(
                6.0f, 1.0f, 0.012f, prey_flee_params, refuge_seek_strength, refuge_search_radius,
                config.prey.multi_threat_flee));
            // outputs: Move 2 + Eat 0 + Flee 1 + CaveHide 0 = 3
            break;

        case SpeciesArchetype::ApexPredator:
            // Tiger/bear: slow but deadly, high single hit.
            // L2.1 v2: damage 18 still breaks LargeHerbivore threshold
            // (12) solo. After landing such a kill, PredatorHuntCapability
            // arms digest_satiety_until = now + 60s and damage scales
            // to 0.2x during that window (apex sleeps it off).
            agent->setDietPreference(0.95f);
            agent->addCapability(std::make_unique<MoveCapability>(1.6f, 0.008f, 0.0014f, 20, false, config.movement_velocity_inertia));
            agent->addCapability(std::make_unique<PredatorHuntCapability>(6.0f, 18.0f, 14.0f, 0.025f, gd_radius, gd_per_ally, gd_max_reduction, ph_radius, ph_base, ph_per, ph_max));
            agent->addCapability(std::make_unique<AttackCapability>(5.0f, 0.85f, 0.0f, 0.03f, 0.5f, gd_radius, gd_per_ally, gd_max_reduction, ph_radius, ph_base, ph_per, ph_max));
            // outputs: Move 2 + Hunt 1 + Attack 3 = 6
            break;

        case SpeciesArchetype::PackHunter:
            // Wolves: medium speed, LOW damage (4) so a single wolf
            // can't break LargeHerbivore threshold 12 alone. Pack of
            // 3+ accumulates >= 12 in window and lands a kill burst,
            // forcing emergent group attack.
            agent->setDietPreference(0.90f);
            agent->addCapability(std::make_unique<MoveCapability>(2.0f, 0.006f, 0.0012f, 20, false, config.movement_velocity_inertia));
            agent->addCapability(std::make_unique<PredatorHuntCapability>(5.0f, 4.0f, 5.0f, 0.02f, gd_radius, gd_per_ally, gd_max_reduction, ph_radius, ph_base, ph_per, ph_max));
            agent->addCapability(std::make_unique<AttackCapability>(4.0f, 0.50f, 0.0f, 0.022f, 0.5f, gd_radius, gd_per_ally, gd_max_reduction, ph_radius, ph_base, ph_per, ph_max));
            // outputs: Move 2 + Hunt 1 + Attack 3 = 6
            break;

        case SpeciesArchetype::AmbushPredator:
            // Leopard/cat: burst speed, high single damage, low HP.
            // L2.1 v2: StealthCapability flips stealth_state=true after
            // 3s stationary. While stealth, AgentSocialPerception filters
            // self out of distant observers' perception (line-of-sight).
            // First strike out of stealth deals 2x damage, then stealth
            // dissolves (handled in PredatorHuntCapability).
            agent->setDietPreference(0.92f);
            agent->addCapability(std::make_unique<MoveCapability>(2.6f, 0.009f, 0.0015f, 20, false, config.movement_velocity_inertia));
            agent->addCapability(std::make_unique<PredatorHuntCapability>(4.5f, 14.0f, 10.0f, 0.022f, gd_radius, gd_per_ally, gd_max_reduction, ph_radius, ph_base, ph_per, ph_max));
            agent->addCapability(std::make_unique<AttackCapability>(3.5f, 0.75f, 0.0f, 0.028f, 0.5f, gd_radius, gd_per_ally, gd_max_reduction, ph_radius, ph_base, ph_per, ph_max));
            agent->addCapability(std::make_unique<StealthCapability>(3.0f, 0.05f));
            // outputs: Move 2 + Hunt 1 + Attack 3 + Stealth 0 = 6
            break;

        case SpeciesArchetype::Scavenger:
            // Vulture/crow: aerial — flies over terrain (no slope penalty).
            // Higher base speed in air, wider eat radius (spotting carrion from above).
            // L2.1 v2: scavenge_efficiency=3.0 means energy gain x3 on
            // low-vitality prey (energy < threshold * 0.25) but only
            // 1/3 on healthy prey - forces "wait for someone else to
            // wound it, then feast" niche even before L2.3 corpse
            // resource channel lands.
            agent->setDietPreference(0.85f);
            agent->setScavengeEfficiency(3.0f);
            agent->setAerial(true);
            agent->addCapability(std::make_unique<MoveCapability>(2.2f, 0.004f, 0.001f, 20, /*aerial=*/true, config.movement_velocity_inertia));
            agent->addCapability(std::make_unique<EatCapability>(5.0f, 54.0f));
            agent->addCapability(std::make_unique<PredatorHuntCapability>(4.0f, 7.0f, 5.0f, 0.018f, gd_radius, gd_per_ally, gd_max_reduction, ph_radius, ph_base, ph_per, ph_max));
            agent->addCapability(std::make_unique<AttackCapability>(3.0f, 0.10f, 0.0f, 0.018f, 0.5f, gd_radius, gd_per_ally, gd_max_reduction, ph_radius, ph_base, ph_per, ph_max));
            agent->addCapability(std::make_unique<FleeCapability>(
                8.0f, 0.8f, 0.012f, prey_flee_params, 0.0f, 100.0f, config.prey.multi_threat_flee));
            // outputs: Move 2 + Eat 0 + Hunt 1 + Attack 3 + Flee 1 = 7
            // NOTE: backgroundOutputDim must reflect this.
            break;

        case SpeciesArchetype::Omnivore:
            // Boar/bear-cub: flexible diet, medium combat.
            // L2.1 v2: damage_threshold=6 marks omnivore as a middle-
            // toughness prey when itself attacked (between fragile
            // forager and tough herbivore). Single wolf 4dmg < 6 -
            // still needs help to kill an omnivore.
            agent->setDietPreference(0.50f);  // balanced omnivore
            agent->setDamageThreshold(6.0f);
            agent->addCapability(std::make_unique<MoveCapability>(1.7f, 0.005f, 0.0011f, 20, false, config.movement_velocity_inertia));
            add_juvenile_forage_seek();
            agent->addCapability(std::make_unique<EatCapability>(4.0f, 42.0f));
            agent->addCapability(std::make_unique<PredatorHuntCapability>(4.0f, 7.0f, 5.0f, 0.02f, gd_radius, gd_per_ally, gd_max_reduction, ph_radius, ph_base, ph_per, ph_max));
            agent->addCapability(std::make_unique<AttackCapability>(3.8f, 0.35f, 0.0f, 0.022f, 0.5f, gd_radius, gd_per_ally, gd_max_reduction, ph_radius, ph_base, ph_per, ph_max));
            agent->addCapability(std::make_unique<FleeCapability>(
                7.0f, 0.7f, 0.012f, prey_flee_params, 0.0f, 100.0f, config.prey.multi_threat_flee));
            // outputs: Move 2 + Eat 0 + Hunt 1 + Attack 3 + Flee 1 = 7
            break;

        case SpeciesArchetype::Rabbit:
            // Layer 3 (FINAL_BLUEPRINT.md D3): stable food-chain bottom.
            // Tiny, fast, fragile (one-bite kill via damage_threshold=0).
            // Pure grass diet; lives in colonies (loneliness setpoint 0
            // applied below). High flee speed (3.0) but no combat.
            agent->setDietPreference(0.05f);  // strict herbivore
            agent->setDamageThreshold(0.0f);  // single-bite kill
            agent->addCapability(std::make_unique<MoveCapability>(2.8f, 0.003f, 0.0008f, 20, false, config.movement_velocity_inertia));  // very fast
            add_juvenile_forage_seek();
            agent->addCapability(std::make_unique<EatCapability>(3.0f, 38.0f));
            agent->addCapability(std::make_unique<FleeCapability>(
                8.0f, 1.2f, 0.010f, prey_flee_params, refuge_seek_strength, refuge_search_radius,
                config.prey.multi_threat_flee));
            // outputs: Move 2 + Eat 0 + Flee 1 + CaveHide 0 = 3
            break;

        default:
            throw std::runtime_error("makeNeatSpeciesAgent: unsupported archetype");
    }

    // Optional reproductive connectivity instinct. It consumes no brain
    // outputs, so it does not alter the species' evolved action layout.
    if (config.background.mate_seek_enabled) {
        switch (archetype) {
            case SpeciesArchetype::LargeHerbivore:
                agent->addCapability(std::make_unique<MateSeekCapability>(120.0f, 8.0f, 0.8f, 0.0008f, 10.0f, 40.0f));
                break;
            case SpeciesArchetype::SmallForager:
                agent->addCapability(std::make_unique<MateSeekCapability>(100.0f, 7.0f, 1.1f, 0.0008f, 8.0f, 40.0f));
                break;
            case SpeciesArchetype::Omnivore:
                agent->addCapability(std::make_unique<MateSeekCapability>(90.0f, 8.0f, 0.9f, 0.0008f, 9.0f, 40.0f));
                break;
            case SpeciesArchetype::Rabbit:
                agent->addCapability(std::make_unique<MateSeekCapability>(100.0f, 7.0f, 1.3f, 0.0007f, 9.0f, 40.0f));
                break;
            default:
                break;
        }
    }

    if (config.background.prey_seek_enabled && archetype == SpeciesArchetype::PackHunter) {
        agent->addCapability(std::make_unique<PreySeekCapability>(config.background.prey_seek_sense_radius, 4.0f, 0.9f, 0.0009f));
    }

    // L5 #9: DNC memory write (last to match the dim summation order in
    // backgroundOutputDim()). consumedOutputs() = interfaceDim.
    if (config.background.dnc_memory.enabled) {
        agent->addCapability(std::make_unique<BackgroundMemoryWriteCapability>(
            config.background.dnc_memory.word_size,
            config.background.dnc_memory.read_heads));
    }

    // L2.2 v2: drive tick + species-specific setpoints. Setpoints
    // table from SPECIES_DIFFERENTIATION_SPEC.md § 2.1. The 5 drives
    // are hunger / thirst / fatigue / fear / loneliness. Default 0
    // means "any deviation is uncomfortable"; a non-zero value means
    // the species "is comfortable being slightly hungry / lonely /
    // afraid". The biggest discriminator is loneliness: pure-pack
    // species (LargeHerbivore, PackHunter) have setpoint 0
    // (must be near peers); apex (ApexPredator, AmbushPredator) have
    // 0.6 (territorial, comfortable alone).
    agent->addCapability(std::make_unique<DriveTickCapability>(/*sense_radius=*/18.0f));
    // L1 (Final Blueprint): thermal regulation R-001 also for background.
    agent->addCapability(std::make_unique<ThermalTickCapability>());
    Agent::DriveSetpoints sp{};
    Agent::EatEfficiencyByKind ee{};
    switch (archetype) {
        case SpeciesArchetype::LargeHerbivore:
            sp.loneliness = 0.0f;
            // Grass specialist: grass perfect, browse mediocre, fruit poor, meat nil.
            ee.grass = 1.0f; ee.browse = 0.5f; ee.fruit = 0.3f; ee.meat = 0.0f;
            break;
        case SpeciesArchetype::SmallForager:
            sp.loneliness = 0.2f;
            // Browse specialist (e.g. nyala): browse perfect, fruit good, grass mediocre.
            ee.grass = 0.5f; ee.browse = 1.0f; ee.fruit = 0.8f; ee.meat = 0.0f;
            break;
        case SpeciesArchetype::ApexPredator:
            sp.loneliness = 0.6f;
            ee.grass = 0.0f; ee.browse = 0.0f; ee.fruit = 0.0f; ee.meat = 1.0f;
            break;
        case SpeciesArchetype::PackHunter:
            sp.loneliness = 0.0f;
            ee.grass = 0.0f; ee.browse = 0.0f; ee.fruit = 0.0f; ee.meat = 1.0f;
            break;
        case SpeciesArchetype::AmbushPredator:
            sp.loneliness = 0.6f;
            ee.grass = 0.0f; ee.browse = 0.0f; ee.fruit = 0.0f; ee.meat = 1.0f;
            break;
        case SpeciesArchetype::Scavenger:
            sp.loneliness = 0.3f;
            // Carrion specialist + a bit of fruit (vultures eat fruit too).
            ee.grass = 0.0f; ee.browse = 0.0f; ee.fruit = 0.5f; ee.meat = 1.0f;
            break;
        case SpeciesArchetype::Omnivore:
            sp.loneliness = 0.0f;
            // Fruit specialist + mid plant + some meat. Matches the
            // boar / bear-cub design (spec: fruit_seasonal Omnivore 1.0).
            ee.grass = 0.6f; ee.browse = 0.6f; ee.fruit = 1.0f; ee.meat = 0.4f;
            break;
        case SpeciesArchetype::Rabbit:
            // Layer 3: colony-living strict herbivore.
            sp.loneliness = 0.0f;   // strongly social
            ee.grass = 1.0f; ee.browse = 0.4f; ee.fruit = 0.3f; ee.meat = 0.0f;
            break;
        default: break;
    }

    if (config.background.strict_diet_niches_enabled) {
        switch (archetype) {
            case SpeciesArchetype::LargeHerbivore:
                ee.browse = 0.2f;
                ee.fruit = 0.1f;
                break;
            case SpeciesArchetype::SmallForager:
                ee.grass = 0.3f;
                break;
            case SpeciesArchetype::Omnivore:
                ee.grass = 0.3f;
                ee.browse = 0.3f;
                break;
            case SpeciesArchetype::Rabbit:
                ee.browse = 0.1f;
                ee.fruit = 0.1f;
                break;
            default:
                break;
        }
    }

    agent->setDriveSetpoints(sp);
    agent->setEatEfficiency(ee);

    return agent;
}

std::unique_ptr<Agent> makeBackgroundForager(AgentId id,
                                             GenomeId genome_id,
                                             const ProtagonistEcologyConfig& config,
                                             std::mt19937& rng) {
    constexpr float kInitialEnergy = 95.0f;
    std::size_t sensory_dim = 5;
    if (config.background.kind_aware_food_perception_enabled) {
        sensory_dim += FoodKindPerception::kDim;
    }
    if (config.background.border_perception_enabled) {
        sensory_dim += BorderPerception::kDim;
    }
    if (config.background.cave_perception_enabled) {
        sensory_dim += CavePerception::kDim;
    }
    auto genome = FixedTopologyGenome::random(
        genome_id,
        sensory_dim,
        config.background.hidden_dim,
        2,
        rng);

    auto brain = std::make_unique<FixedTopologyBrain>(*genome);
    auto agent = std::make_unique<Agent>(
        id,
        genome_id,
        std::move(brain),
        randomPosition(config.world_size, rng),
        kInitialEnergy,
        20,
        1.0f);

    agent->addPerception(std::make_unique<SelfPerception>(kInitialEnergy, 3000.0));
    agent->addPerception(std::make_unique<NearestFoodPerception>());
    if (config.background.kind_aware_food_perception_enabled) {
        agent->addPerception(std::make_unique<FoodKindPerception>());
    }
    if (config.background.border_perception_enabled) {
        agent->addPerception(std::make_unique<BorderPerception>());
    }
    if (config.background.cave_perception_enabled) {
        agent->addPerception(std::make_unique<CavePerception>());
    }
    agent->addCapability(std::make_unique<MoveCapability>(1.7f, 0.004f, 0.001f, 20, false, config.movement_velocity_inertia));
    agent->addCapability(std::make_unique<EatCapability>(4.0f, 42.0f));
    agent->addCapability(std::make_unique<DriveTickCapability>(/*sense_radius=*/18.0f));
    // L1 (Final Blueprint): thermal regulation R-001 for forager.
    agent->addCapability(std::make_unique<ThermalTickCapability>());
    agent->addCapability(std::make_unique<CaveHideCapability>());
    if (config.background.strict_diet_niches_enabled) {
        Agent::EatEfficiencyByKind ee{};
        ee.grass = 0.3f;
        ee.browse = 1.0f;
        ee.fruit = 0.8f;
        ee.meat = 0.0f;
        agent->setEatEfficiency(ee);
    }
    return agent;
}

std::unique_ptr<Agent> makeBackgroundPredator(AgentId id,
                                              GenomeId genome_id,
                                              const ProtagonistEcologyConfig& config,
                                              std::mt19937& rng) {
    constexpr float kInitialEnergy = 110.0f;
    std::size_t sensory_dim = 5;
    if (config.background.kind_aware_food_perception_enabled) {
        sensory_dim += FoodKindPerception::kDim;
    }
    if (config.background.border_perception_enabled) {
        sensory_dim += BorderPerception::kDim;
    }
    if (config.background.cave_perception_enabled) {
        sensory_dim += CavePerception::kDim;
    }
    auto genome = FixedTopologyGenome::random(
        genome_id,
        sensory_dim,
        config.background.hidden_dim,
        3,
        rng);

    auto brain = std::make_unique<FixedTopologyBrain>(*genome);
    auto agent = std::make_unique<Agent>(
        id,
        genome_id,
        std::move(brain),
        randomPosition(config.world_size, rng),
        kInitialEnergy,
        20,
        1.0f);

    agent->setPredator(true);
    agent->addPerception(std::make_unique<SelfPerception>(kInitialEnergy, 3000.0));
    agent->addPerception(std::make_unique<NearestFoodPerception>());
    if (config.background.kind_aware_food_perception_enabled) {
        agent->addPerception(std::make_unique<FoodKindPerception>());
    }
    if (config.background.border_perception_enabled) {
        agent->addPerception(std::make_unique<BorderPerception>());
    }
    if (config.background.cave_perception_enabled) {
        agent->addPerception(std::make_unique<CavePerception>());
    }
    agent->addCapability(std::make_unique<CaveHideCapability>());
    agent->addCapability(std::make_unique<MoveCapability>(2.0f, 0.006f, 0.0012f, 20, false, config.movement_velocity_inertia));
    agent->addCapability(std::make_unique<PredatorHuntCapability>(5.0f, 12.0f, 8.0f, 0.02f, config.population.group_defense_radius, config.population.group_defense_per_ally, config.population.group_defense_max_reduction, config.population.pack_hunt_radius, config.population.pack_hunt_base_mult, config.population.pack_hunt_per_predator, config.population.pack_hunt_max_mult));
    if (config.background.prey_seek_enabled) {
        agent->addCapability(std::make_unique<PreySeekCapability>(110.0f, 4.0f, 0.9f, 0.0009f));
    }
    agent->addCapability(std::make_unique<DriveTickCapability>(/*sense_radius=*/18.0f));
    // L1 (Final Blueprint): thermal regulation R-001 for predator.
    agent->addCapability(std::make_unique<ThermalTickCapability>());
    return agent;
}

}  // namespace

std::unique_ptr<Agent> makeProtagonistAgent(AgentId id,
                                            const IGenome& genome,
                                            const ProtagonistEcologyConfig& config,
                                            std::mt19937& rng,
                                            const BaseLayer* base_layer) {
    return makeProtagonistAgent(id,
                                genome.id(),
                                dynamic_cast<const ProtagonistGenome*>(&genome),
                                config,
                                base_layer,
                                rng);
}

std::size_t backgroundSensoryDim(const ProtagonistEcologyConfig& config) {
    return computeBackgroundSensoryDim(config);
}

std::size_t backgroundOutputDim(SpeciesArchetype archetype, const ProtagonistEcologyConfig* config) {
    std::size_t base = 6;
    switch (archetype) {
        case SpeciesArchetype::LargeHerbivore: base = 3; break;  // Move 2 + Flee 1
        case SpeciesArchetype::SmallForager:   base = 3; break;  // Move 2 + Flee 1
        case SpeciesArchetype::ApexPredator:   base = 6; break;  // Move 2 + Hunt 1 + Attack 3
        case SpeciesArchetype::PackHunter:     base = 6; break;
        case SpeciesArchetype::AmbushPredator: base = 6; break;  // Stealth consumed=0
        // L2.1 v2: Scavenger PredatorHunt+Attack+Flee = 7.
        case SpeciesArchetype::Scavenger:      base = 7; break;
        case SpeciesArchetype::Omnivore:       base = 7; break;  // Move 2 + Hunt 1 + Attack 3 + Flee 1
        // Layer 3: Rabbit minimal stack - Move 2 + Flee 1.
        case SpeciesArchetype::Rabbit:         base = 3; break;
        default: base = 6; break;
    }
    if (config != nullptr) base += backgroundMemoryInterfaceDim(*config);
    return base;
}

std::string_view speciesArchetypeName(SpeciesArchetype archetype) {
    switch (archetype) {
        case SpeciesArchetype::Protagonist:    return "protagonist";
        case SpeciesArchetype::LargeHerbivore: return "large_herbivore";
        case SpeciesArchetype::SmallForager:   return "small_forager";
        case SpeciesArchetype::ApexPredator:   return "apex_predator";
        case SpeciesArchetype::PackHunter:     return "pack_hunter";
        case SpeciesArchetype::AmbushPredator: return "ambush_predator";
        case SpeciesArchetype::Scavenger:      return "scavenger";
        case SpeciesArchetype::Omnivore:       return "omnivore";
        case SpeciesArchetype::Rabbit:         return "rabbit";
    }
    return "unknown";
}

SpeciesArchetype parseSpeciesArchetype(std::string_view name) {
    if (name == "protagonist")     return SpeciesArchetype::Protagonist;
    if (name == "large_herbivore") return SpeciesArchetype::LargeHerbivore;
    if (name == "small_forager")   return SpeciesArchetype::SmallForager;
    if (name == "apex_predator")   return SpeciesArchetype::ApexPredator;
    if (name == "pack_hunter")     return SpeciesArchetype::PackHunter;
    if (name == "ambush_predator") return SpeciesArchetype::AmbushPredator;
    if (name == "scavenger")       return SpeciesArchetype::Scavenger;
    if (name == "omnivore")        return SpeciesArchetype::Omnivore;
    if (name == "rabbit")          return SpeciesArchetype::Rabbit;
    throw std::runtime_error("parseSpeciesArchetype: unknown archetype name '" + std::string(name) + "'");
}

bool isPredatorArchetype(SpeciesArchetype archetype) {
    return archetype == SpeciesArchetype::ApexPredator
        || archetype == SpeciesArchetype::PackHunter
        || archetype == SpeciesArchetype::AmbushPredator;
}

bool isHerbivoreArchetype(SpeciesArchetype archetype) {
    return archetype == SpeciesArchetype::LargeHerbivore
        || archetype == SpeciesArchetype::SmallForager
        || archetype == SpeciesArchetype::Rabbit;  // Layer 3
}

std::unique_ptr<Agent> makeBackgroundAgent(AgentId id,
                                           SpeciesArchetype archetype,
                                           const IGenome& genome,
                                           const ProtagonistEcologyConfig& config,
                                           std::mt19937& rng) {
    const auto* neat = dynamic_cast<const NeatGenome*>(&genome);
    if (neat == nullptr) {
        throw std::runtime_error("makeBackgroundAgent expects a NeatGenome");
    }
    return makeNeatSpeciesAgent(id, archetype, *neat, config, rng);
}

void stampLifecycleAndLineage(Agent& agent,
                              SpeciesArchetype archetype,
                              const ProtagonistEcologyConfig& config,
                              std::uint64_t lineage_id,
                              std::mt19937& jitter_rng) {
    agent.setArchetypeTag(static_cast<std::uint8_t>(archetype));
    agent.setLineageId(lineage_id);
    agent.setParentLineages(0, 0);  // founder
    agent.setBirthGeneration(0);

    // Per-archetype max_age with +-15% jitter for population age spread.
    SimTimeSeconds base_max_age = 0.0;
    switch (archetype) {
        case SpeciesArchetype::Protagonist:    base_max_age = config.population.max_age_protagonist;     break;
        case SpeciesArchetype::LargeHerbivore: base_max_age = config.population.max_age_large_herbivore; break;
        case SpeciesArchetype::SmallForager:   base_max_age = config.population.max_age_small_forager;   break;
        case SpeciesArchetype::ApexPredator:   base_max_age = config.population.max_age_apex_predator;   break;
        case SpeciesArchetype::PackHunter:     base_max_age = config.population.max_age_pack_hunter;     break;
        case SpeciesArchetype::AmbushPredator: base_max_age = config.population.max_age_ambush_predator; break;
        case SpeciesArchetype::Scavenger:      base_max_age = config.population.max_age_scavenger;       break;
        case SpeciesArchetype::Omnivore:       base_max_age = config.population.max_age_omnivore;        break;
        case SpeciesArchetype::Rabbit:         base_max_age = config.population.max_age_rabbit;          break;
    }
    if (base_max_age > 0.0) {
        std::uniform_real_distribution<double> u(0.85, 1.15);
        const SimTimeSeconds my_max_age = base_max_age * u(jitter_rng);
        agent.setMaxAgeSeconds(my_max_age);
        // Spread founders across lifecycle stages. Without this, every
        // founder starts at age=0 = Juvenile, and PopulationLayer's
        // reproduction (which requires Adult, age in [0.25, 0.90] of
        // max_age) never triggers within short training episodes.
        // Distribution: U(0, 0.85*max) puts ~30% as Juvenile, ~65%
        // as Adult (the reproduction-eligible band), ~5% as Elder.
        // Protagonist is exempt: cross-episode evolution drives its
        // breeding, and pre-aging it would shorten its effective
        // reward-collection window unnecessarily.
        // In-world children are also exempt — they enter as juvenile
        // age=0 by design (PopulationLayer also sets juvenile cooldown).
        // We detect "founder vs child" via lineage_id: PopulationLayer
        // passes 0 here for children and overwrites it later, founders
        // get a positive lineage from seedBootstrapPopulation.
        const bool protagonist_inworld_reproduction =
            archetype == SpeciesArchetype::Protagonist
            && config.population.protagonist_inworld_reproduction_enabled;
        if ((archetype != SpeciesArchetype::Protagonist || protagonist_inworld_reproduction) && lineage_id != 0) {
            std::uniform_real_distribution<double> age_frac(0.0, 0.85);
            agent.setAgeSeconds(static_cast<SimTimeSeconds>(my_max_age * age_frac(jitter_rng)));
        }
    } else {
        agent.setMaxAgeSeconds(0.0);
    }
}

void seedBootstrapPopulation(World2D& world,
                             const ProtagonistEcologyConfig& config,
                             std::uint64_t& next_agent_id,
                             const std::vector<std::unique_ptr<IGenome>>* protagonist_population) {
    auto* agent_layer = world.getLayer<AgentLayer>();
    if (agent_layer == nullptr) {
        throw std::runtime_error("AgentLayer missing from bootstrap world");
    }

    std::mt19937 rng(config.random_seed == 0 ? std::random_device{}() : config.random_seed + 7000);
    std::uint64_t next_genome_id = 1;
    std::uint64_t next_lineage = 1;
    const auto* base_layer = world.getLayer<BaseLayer>();

    if (protagonist_population != nullptr) {
        for (const auto& genome : *protagonist_population) {
            if (genome == nullptr) continue;
            auto agent = makeProtagonistAgent(AgentId{next_agent_id++}, *genome, config, rng, base_layer);
            stampLifecycleAndLineage(*agent, SpeciesArchetype::Protagonist, config, next_lineage++, rng);
            agent_layer->addAgent(std::move(agent), world);
            next_genome_id = std::max(next_genome_id, genome->id().value + 1);
        }
    } else {
        for (std::size_t i = 0; i < config.protagonist.count; ++i) {
            auto agent = makeProtagonistAgent(AgentId{next_agent_id++}, GenomeId{next_genome_id++}, nullptr, config, base_layer, rng);
            stampLifecycleAndLineage(*agent, SpeciesArchetype::Protagonist, config, next_lineage++, rng);
            agent_layer->addAgent(std::move(agent), world);
        }
    }

    for (std::size_t i = 0; i < config.background.forager_count; ++i) {
        auto agent = makeBackgroundForager(AgentId{next_agent_id++}, GenomeId{next_genome_id++}, config, rng);
        stampLifecycleAndLineage(*agent, SpeciesArchetype::SmallForager, config, next_lineage++, rng);
        agent_layer->addAgent(std::move(agent), world);
    }

    for (std::size_t i = 0; i < config.background.predator_count; ++i) {
        auto agent = makeBackgroundPredator(AgentId{next_agent_id++}, GenomeId{next_genome_id++}, config, rng);
        stampLifecycleAndLineage(*agent, SpeciesArchetype::PackHunter, config, next_lineage++, rng);
        agent_layer->addAgent(std::move(agent), world);
    }
    initializePopulationLayerIds(world, next_genome_id);
}

void seedTrainingPopulation(World2D& world,
                            const ProtagonistEcologyConfig& config,
                            const std::vector<std::unique_ptr<IGenome>>& protagonist_population,
                            const std::vector<BackgroundSpecies>& background_species,
                            std::uint64_t& next_agent_id) {
    auto* agent_layer = world.getLayer<AgentLayer>();
    if (agent_layer == nullptr) {
        throw std::runtime_error("AgentLayer missing from training world");
    }

    std::mt19937 rng(config.random_seed == 0 ? std::random_device{}() : config.random_seed + 7000);
    std::uint64_t next_lineage = 1;
    std::uint64_t min_next_genome_id = 1;
    const auto* base_layer = world.getLayer<BaseLayer>();

    for (const auto& genome : protagonist_population) {
        if (genome != nullptr) {
            min_next_genome_id = std::max(min_next_genome_id, genome->id().value + 1);
        }
    }
    for (const auto& species : background_species) {
        if (species.population == nullptr) continue;
        for (const auto& genome : *species.population) {
            if (genome != nullptr) {
                min_next_genome_id = std::max(min_next_genome_id, genome->id().value + 1);
            }
        }
    }

    for (const auto& genome : protagonist_population) {
        if (genome == nullptr) {
            continue;
        }
        auto agent = makeProtagonistAgent(AgentId{next_agent_id++}, *genome, config, rng, base_layer);
        stampLifecycleAndLineage(*agent, SpeciesArchetype::Protagonist, config, next_lineage++, rng);
        agent_layer->addAgent(std::move(agent), world);
    }

    for (const auto& species : background_species) {
        if (species.population == nullptr) continue;
        std::size_t max_living = 0;
        for (const auto& slot : config.background.slots) {
            if (parseSpeciesArchetype(slot.archetype) == species.archetype) {
                max_living = slot.max_living;
                break;
            }
        }
        std::size_t spawned = 0;
        for (const auto& genome : *species.population) {
            if (genome == nullptr) continue;
            if (max_living > 0 && spawned >= max_living) break;
            ++spawned;
            auto agent = makeBackgroundAgent(AgentId{next_agent_id++}, species.archetype, *genome, config, rng);
            stampLifecycleAndLineage(*agent, species.archetype, config, next_lineage++, rng);
            // L4: archive genome clone for in-world reproduction.
            agent->setGenomeArchive(genome->clone());
            agent_layer->addAgent(std::move(agent), world);
        }
    }
    initializePopulationLayerIds(world, min_next_genome_id);
}

std::unique_ptr<Agent> makeChildFromParents(const Agent& parent_a,
                                            const Agent& parent_b,
                                            AgentId new_agent_id,
                                            GenomeId new_genome_id,
                                            const ProtagonistEcologyConfig& config,
                                            std::mt19937& rng) {
    const auto archetype = static_cast<SpeciesArchetype>(parent_a.archetypeTag());

    auto perturb = [&rng](std::vector<float>& values, float sigma) {
        std::normal_distribution<float> noise(0.0f, sigma);
        for (float& value : values) {
            value = std::clamp(value + noise(rng), -5.0f, 5.0f);
        }
    };

    if (archetype == SpeciesArchetype::Protagonist) {
        if (!config.population.protagonist_inworld_reproduction_enabled) return nullptr;

        std::unique_ptr<IGenome> child_genome_base;
        if (config.population.protagonist_inworld_inheritance_mode == "uniform_recombination") {
            const IGenome* genome_a = parent_a.genomeArchive();
            const IGenome* genome_b = parent_b.genomeArchive();
            if (genome_a == nullptr || genome_b == nullptr) return nullptr;
            child_genome_base = genome_a->clone();
            auto* child_recombined = dynamic_cast<ProtagonistGenome*>(child_genome_base.get());
            const auto* proto_b = dynamic_cast<const ProtagonistGenome*>(genome_b);
            if (child_recombined == nullptr || proto_b == nullptr) return nullptr;
            const bool same_dense_topology = child_recombined->inputDim() == proto_b->inputDim()
                && child_recombined->hiddenDim() == proto_b->hiddenDim()
                && child_recombined->memoryCells() == proto_b->memoryCells()
                && child_recombined->memorySlots() == proto_b->memorySlots()
                && child_recombined->readHeads() == proto_b->readHeads()
                && child_recombined->actionDim() == proto_b->actionDim();
            const bool same_recurrent_topology = child_recombined->inputDim() == proto_b->inputDim()
                && child_recombined->hiddenDim() == proto_b->hiddenDim()
                && child_recombined->actionDim() == proto_b->actionDim();
            const bool compatible_topology = child_recombined->architecture() == proto_b->architecture()
                && ((child_recombined->architecture() == ProtagonistBrainArchitecture::DenseDnc && same_dense_topology)
                    || (child_recombined->architecture() == ProtagonistBrainArchitecture::BottleneckCfc
                        && same_recurrent_topology
                        && child_recombined->cfcBackboneDim() == proto_b->cfcBackboneDim())
                    || (child_recombined->architecture() == ProtagonistBrainArchitecture::NeuromodulatedRecurrent
                        && same_recurrent_topology
                        && child_recombined->neuromodDim() == proto_b->neuromodDim()));
            if (!compatible_topology) {
                return nullptr;
            }
            std::bernoulli_distribution pick_b(0.5);
            auto recombine = [&](std::vector<float>& child_values, const std::vector<float>& other_values) {
                if (child_values.size() != other_values.size()) return;
                for (std::size_t i = 0; i < child_values.size(); ++i) {
                    if (pick_b(rng)) child_values[i] = other_values[i];
                }
            };
            recombine(child_recombined->inputHiddenWeights(), proto_b->inputHiddenWeights());
            recombine(child_recombined->hiddenBias(), proto_b->hiddenBias());
            recombine(child_recombined->hiddenActionWeights(), proto_b->hiddenActionWeights());
            recombine(child_recombined->actionBias(), proto_b->actionBias());
            recombine(child_recombined->hiddenInterfaceWeights(), proto_b->hiddenInterfaceWeights());
            recombine(child_recombined->interfaceBias(), proto_b->interfaceBias());
            recombine(child_recombined->cfcBackboneWeights(), proto_b->cfcBackboneWeights());
            recombine(child_recombined->cfcBackboneBias(), proto_b->cfcBackboneBias());
            recombine(child_recombined->cfcGateWeights(), proto_b->cfcGateWeights());
            recombine(child_recombined->cfcGateBias(), proto_b->cfcGateBias());
            recombine(child_recombined->cfcActionWeights(), proto_b->cfcActionWeights());
            recombine(child_recombined->cfcActionBias(), proto_b->cfcActionBias());
            recombine(child_recombined->nrmRecurrentWeights(), proto_b->nrmRecurrentWeights());
            recombine(child_recombined->nrmRecurrentBias(), proto_b->nrmRecurrentBias());
            recombine(child_recombined->nrmModulatorWeights(), proto_b->nrmModulatorWeights());
            recombine(child_recombined->nrmModulatorBias(), proto_b->nrmModulatorBias());
            recombine(child_recombined->nrmGainWeights(), proto_b->nrmGainWeights());
            recombine(child_recombined->nrmTauWeights(), proto_b->nrmTauWeights());
            recombine(child_recombined->nrmTauBias(), proto_b->nrmTauBias());
            recombine(child_recombined->nrmActionWeights(), proto_b->nrmActionWeights());
            recombine(child_recombined->nrmActionBias(), proto_b->nrmActionBias());
            child_recombined->setMutationSigma(0.5f * (child_recombined->mutationSigma() + proto_b->mutationSigma()));
        } else {
            const Agent* src = &(parent_a.fitness() >= parent_b.fitness() ? parent_a : parent_b);
            if (config.population.protagonist_inworld_inheritance_mode == "random_parent_clone") {
                std::uniform_int_distribution<int> parent_pick(0, 1);
                src = parent_pick(rng) == 0 ? &parent_a : &parent_b;
            }
            const IGenome* src_genome = src->genomeArchive();
            if (src_genome == nullptr) return nullptr;
            child_genome_base = src_genome->clone();
        }
        auto* child_proto = dynamic_cast<ProtagonistGenome*>(child_genome_base.get());
        if (child_proto == nullptr) return nullptr;
        child_proto->setId(new_genome_id);

        const float sigma = std::clamp(child_proto->mutationSigma() * 0.3f, 0.01f, 0.06f);
        perturb(child_proto->inputHiddenWeights(), sigma);
        perturb(child_proto->hiddenBias(), sigma);
        perturb(child_proto->hiddenActionWeights(), sigma);
        perturb(child_proto->actionBias(), sigma);
        perturb(child_proto->hiddenInterfaceWeights(), sigma);
        perturb(child_proto->interfaceBias(), sigma);
        perturb(child_proto->cfcBackboneWeights(), sigma);
        perturb(child_proto->cfcBackboneBias(), sigma);
        perturb(child_proto->cfcGateWeights(), sigma);
        perturb(child_proto->cfcGateBias(), sigma);
        perturb(child_proto->cfcActionWeights(), sigma);
        perturb(child_proto->cfcActionBias(), sigma);
        perturb(child_proto->nrmRecurrentWeights(), sigma);
        perturb(child_proto->nrmRecurrentBias(), sigma);
        perturb(child_proto->nrmModulatorWeights(), sigma);
        perturb(child_proto->nrmModulatorBias(), sigma);
        perturb(child_proto->nrmGainWeights(), sigma);
        perturb(child_proto->nrmTauWeights(), sigma);
        perturb(child_proto->nrmTauBias(), sigma);
        perturb(child_proto->nrmActionWeights(), sigma);
        perturb(child_proto->nrmActionBias(), sigma);

        auto child = makeProtagonistAgent(new_agent_id, *child_proto, config, rng);
        const Vec2 pa = parent_a.position();
        const Vec2 pb = parent_b.position();
        std::uniform_real_distribution<float> jitter(-1.5f, 1.5f);
        child->setPosition(Vec2{(pa.x + pb.x) * 0.5f + jitter(rng),
                                (pa.y + pb.y) * 0.5f + jitter(rng)});
        stampLifecycleAndLineage(*child, archetype, config, /*lineage=*/0, rng);
        child->setGenomeArchive(std::move(child_genome_base));
        return child;
    }

    // Pick the more fit parent's genome as the source for cloning.
    const Agent& src = (parent_a.fitness() >= parent_b.fitness()) ? parent_a : parent_b;
    const IGenome* src_genome = src.genomeArchive();
    if (src_genome == nullptr) return nullptr;

    auto child_genome_base = src_genome->clone();
    auto* child_neat = dynamic_cast<NeatGenome*>(child_genome_base.get());
    if (child_neat == nullptr) return nullptr;
    child_neat->setId(new_genome_id);

    // Layer 8 Lamarckian inheritance: overlay the parent's *current* brain
    // weights (which include any Hebbian online updates accumulated during
    // life) onto the child's freshly-cloned genome. Gated by route config
    // so a misbehaving writeback can be A/B-isolated from a stable bridge.
    if (config.lamarckian.enabled) {
        if (const auto* parent_neat_brain = dynamic_cast<const NeatBrain*>(&src.brain())) {
            parent_neat_brain->writeWeightsBackTo(*child_neat);
        }
    }

    // Apply small Gaussian noise to weights (in-world micro-mutation).
    // Cross-episode evolution still does proper NEAT crossover/mutate.
    std::normal_distribution<float> noise(0.0f, 0.08f);
    auto& conns = child_neat->connections();
    for (auto& c : conns) {
        c.weight += noise(rng);
        if (c.weight > 5.0f) c.weight = 5.0f;
        if (c.weight < -5.0f) c.weight = -5.0f;
    }

    // Build the child Agent using the proper archetype wiring.
    auto child = makeNeatSpeciesAgent(new_agent_id, archetype, *child_neat, config, rng);
    if (child == nullptr) return nullptr;

    // Place the child near the midpoint of its parents. Small prey use a
    // configurable dispersal kernel: without it, offspring born inside a
    // predator corner trap inherit the trap spatially before evolution can
    // act on their behavior.
    const Vec2 pa = parent_a.position();
    const Vec2 pb = parent_b.position();
    const float mid_x = (pa.x + pb.x) * 0.5f;
    const float mid_y = (pa.y + pb.y) * 0.5f;
    const bool small_prey = archetype == SpeciesArchetype::SmallForager
                         || archetype == SpeciesArchetype::Rabbit;
    const float dispersal_radius = small_prey
        ? config.population.small_prey_juvenile_dispersal_radius
        : 1.5f;
    if (small_prey) {
        Vec2 pos{mid_x, mid_y};
        if (dispersal_radius > 0.0f) {
            std::uniform_real_distribution<float> angle_dist(0.0f, 6.28318530718f);
            std::uniform_real_distribution<float> radius_dist(0.0f, dispersal_radius);
            for (int attempt = 0; attempt < 12; ++attempt) {
                const float angle = angle_dist(rng);
                const float radius = radius_dist(rng);
                pos = Vec2{mid_x + std::cos(angle) * radius,
                           mid_y + std::sin(angle) * radius};
                if (pos.x >= 0.0f && pos.x <= config.world_size.x
                    && pos.y >= 0.0f && pos.y <= config.world_size.y) {
                    break;
                }
            }
        }
        pos.x = std::clamp(pos.x, 0.0f, config.world_size.x);
        pos.y = std::clamp(pos.y, 0.0f, config.world_size.y);
        child->setPosition(pos);
    } else {
        std::uniform_real_distribution<float> jitter(-1.5f, 1.5f);
        child->setPosition(Vec2{mid_x + jitter(rng), mid_y + jitter(rng)});
    }

    // Copy archetype tag and assign max_age (with jitter for spread).
    stampLifecycleAndLineage(*child, archetype, config, /*lineage=*/0, rng);
    // PopulationLayer will overwrite lineage_id / parents / generation.

    // Archive the (mutated) genome for the child's own future breeding.
    child->setGenomeArchive(std::move(child_genome_base));
    return child;
}

}  // namespace neuro::routes::protagonist
