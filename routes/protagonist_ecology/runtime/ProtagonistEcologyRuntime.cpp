#include "runtime/ProtagonistEcologyRuntime.h"

#include "brain/ProtagonistGenome.h"
#include "core/agent/Agent.h"
#include "core/logging/Logger.h"
#include "core/events/EventBus.h"
#include "runtime/TrainingProfiler.h"
#include "core/events/EventPayloads.h"
#include "core/interfaces/IGenome.h"
#include "core/reward/CombatReward.h"
#include "core/reward/FoodReward.h"
#include "core/reward/IntrinsicReward.h"
#include "core/reward/SurvivalReward.h"
#include "brain/ProtagonistBrain.h"
#include "capability/ChopTreeCapability.h"
#include "capability/CraftSpearCapability.h"
#include "capability/ProtagonistHuntCapability.h"
#include "capability/ThrowCarriedObjectCapability.h"
#include "perception/AgentSocialPerception.h"
#include "perception/CarriedObjectPerception.h"
#include "perception/ObjectLogisticsPerception.h"
#include "perception/StockpilePerception.h"
#include "perception/SurvivalStatePerception.h"
#include "perception/TreePerception.h"
#include "perception/WaterPerception.h"
#include "perception/WeaponPerception.h"
#include "core/brain/neat/NeatBrain.h"
#include "core/brain/neat/NeatGenome.h"
#include "core/evolution/NeatEvolution.h"
#include "core/world/World2D.h"
#include "core/world/layers/AgentLayer.h"
#include "core/world/layers/object/ObjectLayer.h"
#include "core/world/layers/ResourceLayer.h"
#include "core/world/layers/signal/SignalLayer.h"
#include "runtime/headless/EvaluationPool.h"
#include "runtime/ProtagonistBatchedDenseRunner.h"
#include "runtime/ProtagonistEvolution.h"
#include "runtime/QualityDiversityArchive.h"
#include "runtime/BorderlandEvaluator.h"
#include "runtime/MainWorldHost.h"
#include "runtime/MainWorldPersistence.h"
#include "runtime/TripleWorldRuntime.h"
#include "brain/GoalMemory.h"
#include "runtime/BootstrapPopulation.h"
#include "runtime/CommunicationMetrics.h"
#include "runtime/CreditLedger.h"
#include "runtime/GoalManager.h"
#include "runtime/MemoryAblationEval.h"
#include "runtime/ProtagonistEcologyConfig.h"
#include "runtime/ProtagonistWorldFactory.h"
#include "runtime/TraceRecorder.h"
#include "world/BaseLayer.h"
#include "world/CampfireLayer.h"
#include "world/InterventionDirectorLayer.h"
#include "world/NurseryLogisticsLayer.h"
#include "world/NurseryProgressionLayer.h"
#include "world/PopulationLayer.h"
#include "world/SurvivalStatusLayer.h"
#include "world/TreeLayer.h"
#include "world/WaterLayer.h"
#include "world/WorksiteLayer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace neuro::routes::protagonist {

namespace {

// Install the batched dense decision hook on the world's AgentLayer if the
// route config opts in. Walks all currently-living agents and toggles their
// brain's batchable mode. Safe to call multiple times across world rebuilds.
void installBatchedDenseHook(World2D& world,
                             const ProtagonistEcologyConfig& route,
                             ProtagonistBatchedDenseRunner& runner) {
    if (!route.compute.protagonist_batched_dense_enabled) return;

    auto* agent_layer = world.getLayer<AgentLayer>();
    if (agent_layer == nullptr) return;

    for (auto* agent : agent_layer->agents()) {
        if (agent == nullptr) continue;
        if (auto* brain = dynamic_cast<ProtagonistBrain*>(&agent->brain())) {
            brain->setBatchableEnabled(true);
        }
    }
    agent_layer->setBatchedDecisionHook([&runner](IWorld& w, float dt, const std::vector<Agent*>& agents) {
        runner(w, dt, agents);
    });
}

struct TrainingParams {
    std::size_t generations{0};
    std::size_t episode_ticks{0};
    SimTimeSeconds episode_duration_seconds{0.0};
    SimTimeSeconds substep_dt{0.1};
    std::size_t max_substeps_per_advance{16};
    std::size_t episodes_per_generation{3};
    std::size_t num_threads{0};  // 0 = auto-detect
    double survival_weight{1.0};
    double food_weight{10.0};
    double intrinsic_weight{5.0};
    double combat_weight{1.0};
    double cooperation_weight{6.0};
    double communication_weight{4.0};
    float combat_attack_reward{2.0f};
    float combat_kill_bonus{10.0f};
    float combat_death_penalty{5.0f};
    float worksite_proximity_reward{0.05f};
    // D-136 audit (approach-tree PBRS): dense distance gradient toward the
    // nearest available tree. Each tick the agent gets
    // approach_tree_reward * max(0, prev_dist - cur_dist) so walking toward
    // a tree is immediately reinforced. PBRS-style (pays on potential
    // CHANGE, not on holding a state): standing still or circling pays 0,
    // so it cannot be camped. This bridges the "agent never reaches a
    // tree" gap that capped chop success at <0.3% even with chop_radius=25.
    float approach_tree_reward{0.01f};
    // D-136 audit round 2 (carry-to-worksite PBRS): same net-approach
    // gradient as approach_tree_reward, but paid only while isCarrying()
    // and measured toward the nearest active uncompleted worksite. This is
    // the missing middle of the pickup -> carry -> deliver -> build chain:
    // gather_stick pays on pickup and worksite dwell/deposit pays at the
    // destination, but nothing rewarded the long walk in between, so
    // deposits stayed at 0. Oscillation pays 0; bounded by distance walked.
    float approach_worksite_reward{0.01f};
    // D-136 audit round 3 (metric-mechanism binding): one-shot bonus the
    // FIRST time an agent completes each distinct goal type in an episode.
    // Fitness was dominated by eat/drink/survive volume, so selection barely
    // distinguished a one-trick survivor from a genome expressing many
    // mechanisms - the blueprint's target (multi-mechanism emergence) was
    // invisible to the selection metric. First-use-only => bounded by
    // 16 * bonus per episode, cannot be ground.
    float repertoire_bonus{3.0f};
    // D-136 audit round 3: radius (m) at which an agent records a worksite
    // into spatial memory and senses its material needs. Pays NO reward -
    // pure information. Configurable so 60 vs the legacy 28 can be A/B
    // tested (perception.worksite_sighting_radius).
    float worksite_sighting_radius{60.0f};
    // Anti-camping cap: maximum seconds of paid worksite-proximity dwell per
    // agent per episode. Dwell shaping is dense (paid every tick) while real
    // achievements (fell/build/kill) are one-shot, so uncapped dwell lets a
    // "stand next to the worksite all day" strategy out-earn actual work.
    // 0 = uncapped (legacy behaviour).
    float worksite_proximity_cap_seconds{120.0f};
    float worksite_completion_reward{60.0f};
    // One-shot reward for delivering a required stick/stone to an active
    // worksite. WorksiteLayer emits the event only while that material is
    // still needed, so the reward is bounded and cannot be farmed after completion.
    float worksite_material_deposit_reward{0.0f};
    float cooperative_team_reward{0.0f};
    float cooperative_transport_progress_reward{0.0f};
    float cooperative_transport_progress_bin{0.0f};
    float cooperative_alignment_reward{0.0f};
    // Signed collective-displacement shaping toward the current heavy-object
    // target. Unlike carrier-velocity alignment, this rewards the outcome the
    // team produces together and penalizes anti-target drift symmetrically.
    float cooperative_motion_reward{0.0f};
    float cooperative_ready_reward{0.0f};
    // L5 #11: hard "must build to survive" gate. When true, every
    // protagonist that finishes the episode without contributing to at
    // least one completed worksite receives a -must_build_penalty
    // fitness adjustment at episode end. Off by default — set per-task
    // via [[evolution.task_templates.must_build_to_survive]] = true.
    bool must_build_to_survive{false};
    float must_build_penalty{200.0f};
    // L5 #8 Storage deposit reward. When a protagonist deposits a stick
    // or stone into a *completed* Storage building (overflow stockpile),
    // award this bonus per deposit. Without it the protagonist never
    // learns to use Storage and the building is functionally inert.
    // Scaled by cooperation_weight so it lives in the same Layer 5
    // reward family as worksite_proximity_reward and joint_hunt_reward.
    float storage_deposit_reward{0.0f};
    // One-shot reward for delivering a manually storage-sourced object into
    // an active worksite. This closes the depot logistics loop instead of
    // rewarding warehousing as a terminal action.
    float storage_forward_reward{0.0f};
    // Penalty charged for every raw ObjectDropped event. Useful deposits
    // still net positive because their destination rewards are much larger,
    // while pick/drop oscillation becomes directly maladaptive instead of
    // merely unrewarded. Default zero preserves legacy reward semantics.
    float object_drop_penalty{0.0f};
    // Emergent shelter L1 (2026-05-22): rewards a protagonist for
    // standing inside a *completed* worksite (i.e. behind a built wall)
    // while there is at least one predator within
    // shelter_camp_predator_radius. Encodes "use the shelter" so v9 can
    // learn to pair the proactive build (worksite_proximity_reward)
    // with the late-game reuse (this) - the latter half of "fang wei du
    // jian" / proactive defence. Default 0 keeps existing scenarios
    // unchanged. Off in tasks where there is no predator pressure
    // (e.g. comm_scout_worker) - turning it on without predators is a
    // free-camp exploit (the predator gate is always false, the gate
    // never fires).
    float shelter_camp_reward{0.0f};
    float shelter_camp_predator_radius{12.0f};
    float social_proximity_reward{0.01f};
    float social_proximity_radius{6.0f};
    // Anti-camping cap for social-proximity dwell (seconds paid per agent
    // per episode). 0 = uncapped (legacy behaviour).
    float social_proximity_cap_seconds{120.0f};
    float signal_emit_reward{0.03f};
    float signal_emit_companion_radius{12.0f};
    float signal_co_attendance_reward{0.6f};
    float signal_co_attendance_radius{8.0f};
    SimTimeSeconds signal_co_attendance_window_seconds{40.0};
    // Listener-side reward: when an agent enters the response halo of any
    // recent emit (incl. the controlled emitter, which is what
    // signal_co_attendance_reward cannot hit), it gets this reward. Off by
    // default so existing training distributions are unaffected. The metric
    // counted by ablation eval (signal_response_events) uses the same
    // condition, so turning this on aligns the training reward with what
    // ablation eval actually measures.
    float signal_response_reward{0.0f};
    // Audit § 4.4 fix (chicken-and-egg break). Dense distance gradient for
    // a listener that is within signal_emit_companion_radius of a recent
    // peer emit but has not yet entered the response halo. Each tick the
    // listener accrues `signal_response_dense_reward * (1 - dist/radius)
    // * dt` so walking toward the emitter is immediately reinforced,
    // instead of only paying out the binary halo entry. Off by default
    // (zero) so existing training distributions are unaffected; the
    // ablation-tuned signal_response task and the camp+signal training
    // config opt in explicitly.
    float signal_response_dense_reward{0.0f};
    // A2.signal credit ledger (audit § 8 follow-up). When a controlled
    // emitter fires, listeners that enter the halo accumulate dwell time
    // until the response window closes. At settlement we publish
    // CreditAssigned{kind=2} for each listener with their dwell-share and
    // optionally pay out share * signal_response_share_reward as a
    // cooperative bonus. Default 0 so existing training distributions are
    // unaffected; turn on per-task to align dense halo dwell with explicit
    // contribution-share fitness. The CreditAssigned event is always
    // published regardless of share_reward magnitude (it carries lineage,
    // not just reward).
    float signal_response_share_reward{0.0f};
    // 2026-10-01 anti-farming gate for signal_response_share_reward. Raw
    // dwell-share settles on ANY emit (a saturated policy emits constantly)
    // x mere co-presence -> fitness farming with zero real response
    // (pe_smoke_c 2026-09-30: emits ~48/gen, response 0, avgFit x5). When
    // require_approach is on, a listener earns its share only if it CLOSED
    // distance to the emitter over the response window:
    // dist_now <= approach_ratio * dist_at_first_dwell. Default off = legacy.
    bool  signal_response_require_approach{false};
    float signal_response_approach_ratio{0.8f};
    float joint_hunt_reward{8.0f};
    float joint_hunt_radius{10.0f};
    std::size_t checkpoint_every{0};
    // 2026-05-25 disk-budget cleanup: best_genome_gen{N}.bin (1.4MB
    // each on protagonist) was written every generation in addition to
    // best_genome_latest.bin + best_genome_overall.bin, accounting for
    // ~85MB per 60-gen run. Default off; the latest/overall pair is
    // enough for resume + post-mortem inspection. Set
    // evolution.save_best_per_generation = true to opt back in (e.g.
    // for fitness-trajectory video reconstruction).
    bool save_best_per_generation{false};
    double elite_ratio{0.10};
    std::size_t tournament_size{5};
    double weight_perturb_rate{0.80};
    double weight_reset_rate{0.05};
    double weight_perturb_sigma{0.5};
    // Training-strategy knob: newly appended action-feedback input rows can
    // use a lower local mutation rate/step size than the legacy genome body.
    // This tests whether architectural modules need a quiet integration phase
    // instead of being destroyed by the high global exploration noise.
    double action_feedback_mutation_rate_scale{1.0};
    double action_feedback_mutation_sigma_scale{1.0};

    // P0 self-adaptive mutation (evolution.mutation.self_adaptive). When true,
    // each protagonist genome carries its own mutation sigma that co-evolves
    // with the weights, replacing the weight_perturb_sigma / line_sigma /
    // mutation_boost / weight_perturb_rate / weight_reset_rate knobs. Default
    // off, so the legacy fixed-sigma path is unchanged unless opted in.
    bool mutation_self_adaptive{false};
    double mutation_initial_sigma{0.10};
    double mutation_sigma_learning_rate{0.05};
    double mutation_sigma_min{0.001};
    double mutation_sigma_max{2.0};

    double prey_survival_weight{0.6};
    double prey_food_weight{4.0};
    double prey_social_weight{0.012f};
    double prey_retaliation_weight{2.5};
    double prey_death_penalty{1.5};
    double predator_survival_weight{0.4};
    double predator_kill_weight{6.0};
    double predator_attack_weight{1.0};
    double predator_social_weight{0.008f};
    double predator_death_penalty{1.5};
    float prey_social_radius{6.0f};
    float predator_social_radius{8.0f};

    double neat_add_node_rate{0.04};
    double neat_add_connection_rate{0.10};
    double neat_toggle_connection_rate{0.02};
    double neat_add_modulatory_rate{0.005};
    double neat_compatibility_threshold{3.0};

    // P1 self-adaptive species threshold (evolution.neat.target_species_count).
    // When > 0, the background-species NEAT auto-adjusts compatibility_threshold
    // each generation toward this many species (bounded by the min/max below),
    // demoting compatibility_threshold from a hand-tuned knob to a seed value.
    // Default 0 keeps the legacy hardcoded band (3..10, step 0.25, no upper clamp).
    std::size_t neat_target_species_count{0};
    double neat_compat_adjustment_rate{0.1};
    double neat_compat_threshold_min{0.5};
    double neat_compat_threshold_max{10.0};
    bool memory_cognition_enabled{true};
    bool spatial_memory_writes_enabled{true};
    bool episodic_memory_writes_enabled{true};
    bool social_memory_writes_enabled{true};
    bool goal_manager_enabled{true};

    // L2.2 v2 (SPECIES_DIFFERENTIATION_SPEC.md § 2.2). When > 0, the
    // per-tick protagonist reward includes a drive-delta penalty term
    // `drive_weight * agent.driveSetpointPenalty() * dt`. The penalty
    // is non-positive (0 when drives are at setpoint, more negative
    // otherwise), so adding it pulls fitness toward "stay homeostatic".
    // Default 0 keeps existing reward distributions untouched.
    double drive_weight{0.0};
    // L2.2 v2: thirst drive sync. When true, each tick we copy
    // (1 - hydration_ratio) from SurvivalStatusLayer into the
    // protagonist's `thirst` drive, so the drive penalty captures
    // "how dry am I". Background species don't have SurvivalStatusLayer
    // so they keep thirst = 0.
    bool drive_thirst_from_hydration{true};
    // L2.2 v2: outcome-bonus scaling. When drive_weight > 0 we typically
    // want to shrink the v9 reward components (food_weight, combat_*,
    // worksite_*, etc.) so the drive-delta term is the primary signal,
    // not yet another addition on top of the existing reward landscape.
    // Set per-task in toml; default 1.0 = keep existing components.
    double outcome_weight{1.0};
    // L2.7 v13 (HRL sub-rewards): per-goal-type completion reward
    // weight, mirrored from ProtagonistEcologyConfig.goal_completion_rewards.
    // Reward per tick = goal_completion_rewards[g] * agent.goalCompletionThisTick(g).
    // Decoupled from outcome_weight so dense HRL signals survive even
    // when outcome_weight is small.
    // L6 R3 training audit: matches ProtagonistEcologyConfig::goal_completion_rewards
    // (slot 13 = ThrowAttempt penalty, slots 14/15 reserved).
    std::array<float, 16> goal_completion_rewards{};
};

struct SpeciesSpatialAccumulator {
    double sum_x{0.0};
    double sum_y{0.0};
    double sum_x2{0.0};
    double sum_y2{0.0};
    std::size_t samples{0};
    std::array<std::size_t, 25> grid5x5{};
};

struct BehaviorAccumulator {
    std::size_t deposits_total{0};
    std::size_t deposits_stick{0};
    std::size_t deposits_stone{0};
    std::size_t worksite_material_deposits_total{0};
    std::size_t worksite_material_deposits_stick{0};
    std::size_t worksite_material_deposits_stone{0};
    std::size_t storage_material_deposits_total{0};
    std::size_t storage_material_deposits_stick{0};
    std::size_t storage_material_deposits_stone{0};
    std::size_t storage_retrievals_total{0};
    std::size_t storage_retrievals_stick{0};
    std::size_t storage_retrievals_stone{0};
    std::size_t storage_forwarded_deposits_total{0};
    std::size_t storage_forwarded_deposits_stick{0};
    std::size_t storage_forwarded_deposits_stone{0};
    std::size_t cooperative_teams_formed_total{0};
    std::size_t cooperative_worksite_deliveries_total{0};
    std::size_t cooperative_delivery_participations_total{0};
    double cooperative_team_seconds{0.0};
    double cooperative_closest_worksite_distance{std::numeric_limits<double>::infinity()};
    double cooperative_target_inside_seconds{0.0};
    double cooperative_blocked_inside_seconds{0.0};
    double cooperative_no_valid_target_seconds{0.0};
    double cooperative_transport_progress_distance{0.0};
    std::size_t cooperative_transport_progress_events{0};
    double cooperative_initial_worksite_distance_sum{0.0};
    std::size_t cooperative_initial_worksite_distance_count{0};
    double cooperative_net_progress_distance{0.0};
    std::size_t cooperative_net_progress_teams{0};
    double cooperative_alignment_sum{0.0};
    std::size_t cooperative_alignment_samples{0};
    std::size_t completed_worksites{0};
    std::size_t active_fires{0};
    std::size_t harvested_trees{0};
    std::size_t chop_attempts{0};
    std::size_t chop_successes{0};
    std::size_t craft_attempts{0};
    std::size_t craft_successes{0};
    std::size_t throw_attempts{0};
    std::size_t throw_hits{0};
    std::size_t hunt_attempts{0};
    std::size_t hunt_successes{0};
    std::size_t drank_water_events{0};
    std::size_t signal_emits{0};
    std::size_t signal_response_events{0};
    std::size_t signal_co_attendance{0};
    // A2.Step3 signal 3-role per-episode counts:
    //   producer  = unique protagonist agents that emitted a signal
    //               (controlled emitter does NOT count; only protagonist-
    //                originated emits)
    //   listener  = unique protagonist agents that were within
    //               signal_emit_companion_radius of any active emit
    //   responder = unique protagonist agents that entered the halo
    //               (signal_co_attendance_radius) of any active emit
    // Always producer<=listener<=responder? No: in eval the controlled
    // emitter produces 100% of the signal but doesn't count, so
    // producer=0 with listener/responder>0 is normal.
    std::size_t signal_producer_count{0};
    std::size_t signal_listener_count{0};
    std::size_t signal_responder_count{0};
    std::size_t worksite_completion_events{0};
    double cooperative_co_presence_seconds{0.0};
    double reward_survival_sum{0.0};
    double reward_food_sum{0.0};
    double reward_intrinsic_sum{0.0};
    double reward_approach_sum{0.0};
    double reward_goal_completion_sum{0.0};
    double reward_drive_sum{0.0};
    double reward_combat_sum{0.0};
    double reward_construction_sum{0.0};
    double reward_communication_sum{0.0};
    double reward_social_sum{0.0};
    double reward_hunt_credit_sum{0.0};
    std::size_t survived_protagonists{0};
    std::size_t total_protagonists{0};
    double dnc_usage_mean_sum{0.0};
    double dnc_write_peak_sum{0.0};
    double dnc_read_peak_sum{0.0};
    double dnc_precedence_peak_sum{0.0};
    std::size_t dnc_samples{0};
    std::array<SpeciesSpatialAccumulator, 16> species_spatial{};
};

struct GenerationStats {
    double min_fitness{0.0};
    double avg_fitness{0.0};
    double best_fitness{0.0};
};

struct MemoryAblationEpisodeProbe {
    std::size_t protagonist_attack_events{0};
    std::size_t protagonist_deaths{0};
    std::size_t signal_emit_events{0};
};

struct MemoryAblationAggregate {
    BehaviorAccumulator behavior{};
    std::unordered_map<GenomeId, double> fitness_sum{};
    double avg_health_ratio_sum{0.0};
    double avg_hydration_ratio_sum{0.0};
    std::size_t dehydrated_agents_sum{0};
    std::size_t injured_agents_sum{0};
    std::size_t protagonist_attack_events{0};
    std::size_t protagonist_deaths{0};
    std::size_t signal_emit_events{0};
    // A2.4 fairness exposure: per-episode CreditFairnessMetrics summed,
    // plus a count of episodes that actually had any payouts (so we can
    // average freeloader_ratio / share_gini / top_share_mean only over
    // non-empty episodes; empty-episode 0s would deflate the numbers
    // and create a false signal of perfect equality).
    double credit_freeloader_ratio_sum{0.0};
    double credit_share_gini_sum{0.0};
    double credit_top_share_mean_sum{0.0};
    double credit_total_reward_sum{0.0};
    std::size_t credit_episodes_with_payouts{0};
    std::size_t credit_payout_count_sum{0};
    std::size_t credit_source_count_sum{0};
};

struct MemoryAblationResultRow {
    MemoryAblationTaskKind task{MemoryAblationTaskKind::WaterReturn};
    std::string variant{};
    double avg_fitness{0.0};
    double best_fitness{0.0};
    double survived_avg{0.0};
    double avg_health_ratio{0.0};
    double avg_hydration_ratio{0.0};
    double drank_water_events_avg{0.0};
    double dehydrated_avg{0.0};
    double injured_avg{0.0};
    double protagonist_attack_avg{0.0};
    double protagonist_deaths_avg{0.0};
    double deposits_avg{0.0};
    double completed_worksites_avg{0.0};
    double worksite_completion_events_avg{0.0};
    double signal_emitters_avg{0.0};
    double signal_emit_events_avg{0.0};
    double signal_response_events_avg{0.0};
    // A2.Step3 signal 3-role per-episode averages.
    double signal_producer_count_avg{0.0};
    double signal_listener_count_avg{0.0};
    double signal_responder_count_avg{0.0};
    double signal_co_attendance_avg{0.0};
    double dnc_usage_mean_avg{0.0};
    double dnc_read_peak_avg{0.0};
    // A2.4 fairness exposure (averaged over episodes that had at least
    // one CreditPayout; 0.0 when no payouts at all in this variant).
    double credit_freeloader_ratio{0.0};
    double credit_share_gini{0.0};
    double credit_top_share_mean{0.0};
    double credit_total_reward{0.0};
    double credit_payout_count_avg{0.0};
    double credit_source_count_avg{0.0};
};

struct ResolvedBackgroundSlot {
    SpeciesArchetype archetype{SpeciesArchetype::LargeHerbivore};
    std::size_t count{0};
};

struct TrainingCheckpointBackgroundEntry {
    std::size_t slot_index{0};
    SpeciesArchetype archetype{SpeciesArchetype::LargeHerbivore};
    std::string directory{};
    std::size_t population_count{0};
};

struct TrainingCheckpointState {
    std::size_t evaluated_generation{0};
    std::size_t resume_generation{0};
    double best_fitness_seen{-std::numeric_limits<double>::infinity()};
    ProtagonistEvolutionState protagonist_evolution_state{};
    std::vector<TrainingCheckpointBackgroundEntry> background_species{};
};

struct LoadedTrainingCheckpoint {
    struct BackgroundSpeciesState {
        SpeciesArchetype archetype{SpeciesArchetype::LargeHerbivore};
        NeatEvolutionState evolution_state{};
        std::vector<std::unique_ptr<IGenome>> population{};
    };

    std::size_t start_generation{0};
    double best_fitness_seen{-std::numeric_limits<double>::infinity()};
    ProtagonistEvolutionState protagonist_evolution_state{};
    std::vector<std::unique_ptr<IGenome>> protagonist_population{};
    std::vector<BackgroundSpeciesState> background_species{};
};

std::string makeTimestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t now_time = std::chrono::system_clock::to_time_t(now);
    std::tm local_tm{};
#ifdef _WIN32
    localtime_s(&local_tm, &now_time);
#else
    localtime_r(&now_time, &local_tm);
#endif
    std::ostringstream oss;
    oss << std::put_time(&local_tm, "%Y%m%d-%H%M%S");
    return oss.str();
}

std::string describeProtagonistGenomeLoadFailure(const std::filesystem::path& genome_path,
                                                 const char* prefix) {
    constexpr std::uint32_t kProtagonistGenomeFileMagic = 0x50474E4D;  // 'PGNM'

    std::ifstream stream(genome_path, std::ios::in | std::ios::binary);
    if (!stream) {
        return std::string(prefix) + genome_path.string();
    }

    std::uint32_t magic = 0;
    std::uint32_t version = 0;
    stream.read(reinterpret_cast<char*>(&magic), sizeof(magic));
    stream.read(reinterpret_cast<char*>(&version), sizeof(version));
    if (!stream) {
        return std::string(prefix) + genome_path.string() + " (truncated protagonist genome header)";
    }
    if (magic != kProtagonistGenomeFileMagic) {
        return std::string(prefix) + genome_path.string() + " (invalid protagonist genome magic)";
    }
    if (version == 1) {
        std::uint64_t genome_id = 0;
        std::uint64_t input_dim = 0;
        std::uint64_t hidden_dim = 0;
        std::uint64_t memory_cells = 0;
        std::uint64_t action_dim = 0;
        stream.read(reinterpret_cast<char*>(&genome_id), sizeof(genome_id));
        stream.read(reinterpret_cast<char*>(&input_dim), sizeof(input_dim));
        stream.read(reinterpret_cast<char*>(&hidden_dim), sizeof(hidden_dim));
        stream.read(reinterpret_cast<char*>(&memory_cells), sizeof(memory_cells));
        stream.read(reinterpret_cast<char*>(&action_dim), sizeof(action_dim));

        std::ostringstream oss;
        oss << prefix << genome_path.string()
            << " (pre-DNC protagonist genome v1 is incompatible with the current DNC route";
        if (stream) {
            oss << "; stored input_dim=" << input_dim
                << ", hidden_dim=" << hidden_dim
                << ", memory_cells=" << memory_cells
                << ", action_dim=" << action_dim;
        }
        oss << ')';
        return oss.str();
    }

    return std::string(prefix) + genome_path.string()
        + " (unsupported or corrupted protagonist genome version=" + std::to_string(version) + ')';
}

bool trainingEnabled(const config::Config& config) {
    return config.getOr<std::size_t>("evolution.generations", 0) > 0;
}

std::size_t resolveAgentDecisionThreads(std::size_t requested_threads,
                                       std::size_t available_threads,
                                       std::size_t concurrent_worlds) {
    if (requested_threads > 0) {
        return requested_threads;
    }
    const std::size_t safe_worlds = std::max<std::size_t>(1, concurrent_worlds);
    return std::max<std::size_t>(1, available_threads / safe_worlds);
}

std::size_t resolveEpisodePoolSize(std::size_t requested_threads,
                                   std::size_t available_threads,
                                   std::size_t episodes_per_generation,
                                   std::size_t agent_decision_threads) {
    const std::size_t pool_target = requested_threads == 0 ? available_threads : requested_threads;
    const std::size_t per_world_threads = std::max<std::size_t>(1, agent_decision_threads);
    const std::size_t world_budget = std::max<std::size_t>(1, available_threads / per_world_threads);
    return std::max<std::size_t>(1, std::min({episodes_per_generation, pool_target, world_budget}));
}

TrainingParams loadTrainingParams(const config::Config& config) {
    TrainingParams params;
    params.generations = config.getOr<std::size_t>("evolution.generations", 0);
    params.episode_ticks = config.getOr<std::size_t>("evolution.episode_ticks", 0);
    params.episode_duration_seconds = config.getOr<double>("simulation.time.episode_duration_seconds",
                                                           config.getOr<double>("evolution.episode_duration_seconds",
                                                                                params.episode_ticks > 0 ? static_cast<double>(params.episode_ticks) : params.episode_duration_seconds));
    params.substep_dt = config.getOr<double>("simulation.time.substep_dt", params.substep_dt);
    params.max_substeps_per_advance = config.getOr<std::size_t>("simulation.time.max_substeps_per_advance", params.max_substeps_per_advance);
    params.episodes_per_generation = config.getOr<std::size_t>("evolution.episodes_per_generation", params.episodes_per_generation);
    params.num_threads = config.getOr<std::size_t>("evolution.num_threads", params.num_threads);
    params.survival_weight = config.getOr<double>("reward.survival_weight", params.survival_weight);
    params.food_weight = config.getOr<double>("reward.food_weight", params.food_weight);
    params.intrinsic_weight = config.getOr<double>("reward.intrinsic_weight", params.intrinsic_weight);
    params.combat_weight = config.getOr<double>("reward.combat_weight", params.combat_weight);
    params.cooperation_weight = config.getOr<double>("reward.cooperation_weight", params.cooperation_weight);
    params.communication_weight = config.getOr<double>("reward.communication_weight", params.communication_weight);
    params.worksite_proximity_reward = config.getOr<float>("reward.worksite_proximity_reward", params.worksite_proximity_reward);
    params.approach_tree_reward = config.getOr<float>("reward.approach_tree_reward", params.approach_tree_reward);
    params.approach_worksite_reward = config.getOr<float>("reward.approach_worksite_reward", params.approach_worksite_reward);
    params.repertoire_bonus = config.getOr<float>("reward.repertoire_bonus", params.repertoire_bonus);
    params.worksite_sighting_radius = config.getOr<float>("perception.worksite_sighting_radius", params.worksite_sighting_radius);
    params.worksite_proximity_cap_seconds = config.getOr<float>("reward.worksite_proximity_cap_seconds", params.worksite_proximity_cap_seconds);
    params.worksite_completion_reward = config.getOr<float>("reward.worksite_completion_reward", params.worksite_completion_reward);
    params.worksite_material_deposit_reward = config.getOr<float>("reward.worksite_material_deposit_reward", params.worksite_material_deposit_reward);
    params.cooperative_team_reward = config.getOr<float>("reward.cooperative_team_reward", params.cooperative_team_reward);
    params.cooperative_transport_progress_reward = config.getOr<float>("reward.cooperative_transport_progress_reward", params.cooperative_transport_progress_reward);
    params.cooperative_transport_progress_bin = config.getOr<float>("reward.cooperative_transport_progress_bin", params.cooperative_transport_progress_bin);
    params.cooperative_alignment_reward = config.getOr<float>("reward.cooperative_alignment_reward", params.cooperative_alignment_reward);
    params.cooperative_motion_reward = config.getOr<float>("reward.cooperative_motion_reward", params.cooperative_motion_reward);
    params.cooperative_ready_reward = config.getOr<float>("reward.cooperative_ready_reward", params.cooperative_ready_reward);
    params.storage_deposit_reward = config.getOr<float>("reward.storage_deposit_reward", params.storage_deposit_reward);
    params.storage_forward_reward = config.getOr<float>("reward.storage_forward_reward", params.storage_forward_reward);
    params.object_drop_penalty = config.getOr<float>("reward.object_drop_penalty", params.object_drop_penalty);
    params.shelter_camp_reward = config.getOr<float>("reward.shelter_camp_reward", params.shelter_camp_reward);
    params.shelter_camp_predator_radius = config.getOr<float>("reward.shelter_camp_predator_radius", params.shelter_camp_predator_radius);
    // L2.2 v2: drive-delta reward toggles.
    params.drive_weight = config.getOr<double>("reward.drive_weight", params.drive_weight);
    params.outcome_weight = config.getOr<double>("reward.outcome_weight", params.outcome_weight);
    params.drive_thirst_from_hydration = config.getOr<bool>("reward.drive_thirst_from_hydration", params.drive_thirst_from_hydration);
    // L2.7 v13: HRL goal-completion sub-reward weights (mirrored from
    // route config so the per-tick reward loop has them available).
    params.social_proximity_reward = config.getOr<float>("reward.social_proximity_reward", params.social_proximity_reward);
    params.social_proximity_cap_seconds = config.getOr<float>("reward.social_proximity_cap_seconds", params.social_proximity_cap_seconds);
    params.social_proximity_radius = config.getOr<float>("reward.social_proximity_radius", params.social_proximity_radius);
    params.signal_emit_reward = config.getOr<float>("reward.signal_emit_reward", params.signal_emit_reward);
    params.signal_emit_companion_radius = config.getOr<float>("reward.signal_emit_companion_radius", params.signal_emit_companion_radius);
    params.signal_co_attendance_reward = config.getOr<float>("reward.signal_co_attendance_reward", params.signal_co_attendance_reward);
    params.signal_co_attendance_radius = config.getOr<float>("reward.signal_co_attendance_radius", params.signal_co_attendance_radius);
    params.signal_co_attendance_window_seconds = config.getOr<double>("reward.signal_co_attendance_window_seconds",
                                                                      config.getOr<double>("reward.signal_co_attendance_window", params.signal_co_attendance_window_seconds));
    params.signal_response_reward = config.getOr<float>("reward.signal_response_reward", params.signal_response_reward);
    params.signal_response_dense_reward = config.getOr<float>("reward.signal_response_dense_reward", params.signal_response_dense_reward);
    params.signal_response_share_reward = config.getOr<float>("reward.signal_response_share_reward", params.signal_response_share_reward);
    params.signal_response_require_approach = config.getOr<bool>("reward.signal_response_require_approach", params.signal_response_require_approach);
    params.signal_response_approach_ratio = config.getOr<float>("reward.signal_response_approach_ratio", params.signal_response_approach_ratio);
    params.joint_hunt_reward = config.getOr<float>("reward.joint_hunt_reward", params.joint_hunt_reward);
    params.joint_hunt_radius = config.getOr<float>("reward.joint_hunt_radius", params.joint_hunt_radius);
    params.checkpoint_every = config.getOr<std::size_t>("evolution.checkpoint_every", params.checkpoint_every);
    params.save_best_per_generation = config.getOr<bool>("evolution.save_best_per_generation", params.save_best_per_generation);
    params.combat_attack_reward = config.getOr<float>("combat.attack_reward", params.combat_attack_reward);
    params.combat_kill_bonus = config.getOr<float>("combat.kill_bonus", params.combat_kill_bonus);
    params.combat_death_penalty = config.getOr<float>("combat.death_penalty", params.combat_death_penalty);
    params.elite_ratio = config.getOr<double>("evolution.selection.elite_ratio", params.elite_ratio);
    params.tournament_size = config.getOr<std::size_t>("evolution.selection.tournament_size", params.tournament_size);
    params.weight_perturb_rate = config.getOr<double>("evolution.mutation.weight_perturb_rate", params.weight_perturb_rate);
    params.weight_reset_rate = config.getOr<double>("evolution.mutation.weight_reset_rate", params.weight_reset_rate);
    params.weight_perturb_sigma = config.getOr<double>("evolution.mutation.weight_perturb_sigma", params.weight_perturb_sigma);
    params.action_feedback_mutation_rate_scale = config.getOr<double>("evolution.mutation.action_feedback_rate_scale", params.action_feedback_mutation_rate_scale);
    params.action_feedback_mutation_sigma_scale = config.getOr<double>("evolution.mutation.action_feedback_sigma_scale", params.action_feedback_mutation_sigma_scale);
    params.mutation_self_adaptive = config.getOr<bool>("evolution.mutation.self_adaptive", params.mutation_self_adaptive);
    params.mutation_initial_sigma = config.getOr<double>("evolution.mutation.initial_sigma", params.mutation_initial_sigma);
    params.mutation_sigma_learning_rate = config.getOr<double>("evolution.mutation.sigma_learning_rate", params.mutation_sigma_learning_rate);
    params.mutation_sigma_min = config.getOr<double>("evolution.mutation.sigma_min", params.mutation_sigma_min);
    params.mutation_sigma_max = config.getOr<double>("evolution.mutation.sigma_max", params.mutation_sigma_max);

    params.prey_survival_weight = config.getOr<double>("reward.prey.survival_weight", params.prey_survival_weight);
    params.prey_food_weight = config.getOr<double>("reward.prey.food_weight", params.prey_food_weight);
    params.prey_social_weight = config.getOr<double>("reward.prey.social_weight", params.prey_social_weight);
    params.prey_retaliation_weight = config.getOr<double>("reward.prey.retaliation_weight", params.prey_retaliation_weight);
    params.prey_death_penalty = config.getOr<double>("reward.prey.death_penalty", params.prey_death_penalty);
    params.predator_survival_weight = config.getOr<double>("reward.predator.survival_weight", params.predator_survival_weight);
    params.predator_kill_weight = config.getOr<double>("reward.predator.kill_weight", params.predator_kill_weight);
    params.predator_attack_weight = config.getOr<double>("reward.predator.attack_weight", params.predator_attack_weight);
    params.predator_social_weight = config.getOr<double>("reward.predator.social_weight", params.predator_social_weight);
    params.predator_death_penalty = config.getOr<double>("reward.predator.death_penalty", params.predator_death_penalty);
    params.prey_social_radius = config.getOr<float>("reward.prey.social_radius", params.prey_social_radius);
    params.predator_social_radius = config.getOr<float>("reward.predator.social_radius", params.predator_social_radius);

    params.neat_add_node_rate = config.getOr<double>("evolution.neat.add_node_rate", params.neat_add_node_rate);
    params.neat_add_connection_rate = config.getOr<double>("evolution.neat.add_connection_rate", params.neat_add_connection_rate);
    params.neat_toggle_connection_rate = config.getOr<double>("evolution.neat.toggle_connection_rate", params.neat_toggle_connection_rate);
    params.neat_add_modulatory_rate = config.getOr<double>("evolution.neat.add_modulatory_rate", params.neat_add_modulatory_rate);
    params.neat_compatibility_threshold = config.getOr<double>("evolution.neat.compatibility_threshold", params.neat_compatibility_threshold);
    params.neat_target_species_count = config.getOr<std::size_t>("evolution.neat.target_species_count", params.neat_target_species_count);
    params.neat_compat_adjustment_rate = config.getOr<double>("evolution.neat.compatibility_threshold_adjustment_rate", params.neat_compat_adjustment_rate);
    params.neat_compat_threshold_min = config.getOr<double>("evolution.neat.compatibility_threshold_min", params.neat_compat_threshold_min);
    params.neat_compat_threshold_max = config.getOr<double>("evolution.neat.compatibility_threshold_max", params.neat_compat_threshold_max);
    params.memory_cognition_enabled = config.getOr<bool>("population.protagonist.memory_cognition_enabled", params.memory_cognition_enabled);
    params.spatial_memory_writes_enabled = config.getOr<bool>("population.protagonist.spatial_memory_writes_enabled", params.spatial_memory_writes_enabled);
    params.episodic_memory_writes_enabled = config.getOr<bool>("population.protagonist.episodic_memory_writes_enabled", params.episodic_memory_writes_enabled);
    params.social_memory_writes_enabled = config.getOr<bool>("population.protagonist.social_memory_writes_enabled", params.social_memory_writes_enabled);
    params.goal_manager_enabled = config.getOr<bool>("population.protagonist.goal_manager_enabled", params.goal_manager_enabled);

    return params;
}

std::filesystem::path makeRunDir(const config::Config& config) {
    const auto runs_dir = std::filesystem::path(config.getOr<std::string>("output.runs_dir", "data/runs/protagonist"));
    const auto run_dir = runs_dir / makeTimestamp();
    std::filesystem::create_directories(run_dir);
    return run_dir;
}

TrainingParams configureMemoryAblationTaskParams(const config::Config& config,
                                                 MemoryAblationTaskKind task) {
    auto params = loadTrainingParams(config);
    switch (task) {
        case MemoryAblationTaskKind::WaterReturn:
            params.survival_weight = 2.0;
            params.food_weight = 0.0;
            params.intrinsic_weight = 0.0;
            params.combat_weight = 0.0;
            params.cooperation_weight = 0.0;
            params.communication_weight = 0.0;
            params.worksite_proximity_reward = 0.0f;
            params.worksite_completion_reward = 0.0f;
            params.signal_emit_reward = 0.0f;
            params.signal_co_attendance_reward = 0.0f;
            params.joint_hunt_reward = 0.0f;
            break;

        case MemoryAblationTaskKind::DangerAvoidance:
            params.survival_weight = 2.5;
            params.food_weight = 0.5;
            params.intrinsic_weight = 0.0;
            params.combat_weight = 0.0;
            params.cooperation_weight = 0.0;
            params.communication_weight = 0.0;
            params.worksite_proximity_reward = 0.0f;
            params.worksite_completion_reward = 0.0f;
            params.signal_emit_reward = 0.0f;
            params.signal_co_attendance_reward = 0.0f;
            params.joint_hunt_reward = 0.0f;
            break;

        case MemoryAblationTaskKind::WorksiteReturn:
            params.survival_weight = 0.2;
            params.food_weight = 0.0;
            params.intrinsic_weight = 0.0;
            params.combat_weight = 0.0;
            params.cooperation_weight = 6.0;
            params.communication_weight = 0.0;
            params.worksite_proximity_reward = 0.08f;
            params.worksite_completion_reward = 80.0f;
            params.signal_emit_reward = 0.0f;
            params.signal_co_attendance_reward = 0.0f;
            params.joint_hunt_reward = 0.0f;
            break;

        case MemoryAblationTaskKind::SignalResponse:
            params.survival_weight = 0.2;
            params.food_weight = 4.0;
            params.intrinsic_weight = 0.0;
            params.combat_weight = 0.0;
            params.cooperation_weight = 0.0;
            params.communication_weight = 10.0;
            params.worksite_proximity_reward = 0.0f;
            params.worksite_completion_reward = 0.0f;
            params.signal_emit_reward = 0.2f;
            params.signal_emit_companion_radius = 30.0f;
            params.signal_co_attendance_reward = 2.5f;
            // The emitter pulses every 30s. To count as a response the
            // agent has to be inside a 12m halo within 15s of the pulse.
            // The 15s slot lets a listener that just heard the pulse walk
            // up to the emitter; the 15s silent gap that follows is what
            // forces SpatialMemory / EpisodicMemory to carry the heading
            // until the next pulse arrives.
            //
            // v6 softening: 8m -> 12m halo. With 8m the v5 retrain (which
            // already fixed the train companion_radius mismatch) still
            // produced events=0 across all variants. The dense distance
            // gradient inside 30m was being collected, but the 8m halo
            // was effectively a precision target the controller could
            // not learn in 30 generations without driving fitness through
            // food / emit-side rewards. 12m is still well inside the
            // 30m perception range so "I heard a peer therefore I am in
            // the halo" remains a non-trivial spatial task.
            params.signal_co_attendance_radius = 12.0f;
            params.signal_co_attendance_window_seconds = 15.0;
            // Listener-side rewards (audit § 4.4). Halo entry pays out
            // signal_response_reward once per (listener, emitter, emit_tick),
            // and the distance gradient inside the 30m companion radius
            // pays out signal_response_dense_reward * (1 - dist/radius)
            // every tick, both multiplied by communication_weight.
            // The dense channel exists to break the chicken-and-egg
            // observed in the prior three failed runs: the agent had no
            // perception gradient toward the emitter, so it never
            // reached the halo and never collected any reward, so it
            // never learned to head that way. With the gradient and the
            // new peer_signal_heard memory readback on perception
            // dim 18-21, the controller can now learn the chain
            // "heard signal -> turn toward source -> enter halo".
            params.signal_response_reward = 1.5f;
            params.signal_response_dense_reward = 1.0f;
            params.joint_hunt_reward = 0.0f;
            break;

        case MemoryAblationTaskKind::CommScoutWorker:
            // A3.S2 reward profile. Heavy food weight so a worker that
            // follows the signal to the emitter's food drop is paid; light
            // survival; same signal_response gradient + halo entry as
            // SignalResponse so the worker has a learnable signal path.
            params.survival_weight = 0.3;
            params.food_weight = 6.0;  // food at emitter is the win condition
            params.intrinsic_weight = 0.0;
            params.combat_weight = 0.0;
            params.cooperation_weight = 0.0;
            params.communication_weight = 8.0;
            params.worksite_proximity_reward = 0.0f;
            params.worksite_completion_reward = 0.0f;
            params.signal_emit_reward = 0.0f;
            params.signal_co_attendance_reward = 1.5f;
            params.signal_emit_companion_radius = 30.0f;
            params.signal_co_attendance_radius = 10.0f;
            params.signal_co_attendance_window_seconds = 10.0;
            params.signal_response_reward = 1.0f;
            params.signal_response_dense_reward = 0.8f;
            params.joint_hunt_reward = 0.0f;
            break;

        case MemoryAblationTaskKind::CommDangerWarning:
            // A3.S3 reward profile - Phase 2 redesign 2026-05-22.
            // Original Phase 1 used signal_response_dense_reward = -0.6
            // (signal -> flee), but in 200s eval episodes v8 NEAT could
            // not invert its learned positive listener gradient and the
            // primary metric (survived) stayed pinned at 8/8 because
            // randomPosition() spread predators too thin to ever kill.
            //
            // Phase 2 flips the semantics: signal = "rally to nest =
            // safe direction". Combined with route changes (12 predators
            // on a 60x60 map, emitter pinned near nest), without signal
            // the protagonist wanders and gets caught; with signal it
            // walks toward emitter (= near nest) and survives. Survived
            // becomes the real primary metric again.
            params.survival_weight = 2.0;            // bigger reward for living
            params.food_weight = 0.5;                // small, just keep them eating
            params.intrinsic_weight = 0.0;
            params.combat_weight = 0.0;
            params.combat_death_penalty = 20.0f;     // 12 -> 20 (loud loss signal)
            params.cooperation_weight = 0.0;
            params.communication_weight = 6.0;
            params.worksite_proximity_reward = 0.0f;
            params.worksite_completion_reward = 0.0f;
            params.signal_emit_reward = 0.0f;
            params.signal_co_attendance_reward = 1.0f;
            params.signal_emit_companion_radius = 30.0f;
            params.signal_co_attendance_radius = 12.0f;
            params.signal_co_attendance_window_seconds = 12.0;
            // Positive halo + dense reward = "follow signal toward nest".
            params.signal_response_reward = 1.5f;
            params.signal_response_dense_reward = 0.6f;
            params.joint_hunt_reward = 0.0f;
            break;

        case MemoryAblationTaskKind::CommBuildRequest:
            // A3.S4 reward profile. Combines worksite completion + signal
            // following. The protagonist must (a) listen to the signal to
            // know where worksite is, (b) gather sticks/stones, (c) deposit.
            // Largest of the three tasks because worksite logistics is its
            // own coupled mechanism.
            params.survival_weight = 0.2;
            params.food_weight = 0.0;
            params.intrinsic_weight = 0.0;
            params.combat_weight = 0.0;
            params.cooperation_weight = 6.0;
            params.communication_weight = 6.0;
            params.worksite_proximity_reward = 0.10f;
            params.worksite_completion_reward = 80.0f;
            params.signal_emit_reward = 0.0f;
            params.signal_co_attendance_reward = 1.2f;
            params.signal_emit_companion_radius = 30.0f;
            params.signal_co_attendance_radius = 10.0f;
            params.signal_co_attendance_window_seconds = 12.0;
            params.signal_response_reward = 0.8f;
            params.signal_response_dense_reward = 0.6f;
            params.joint_hunt_reward = 0.0f;
            break;
    }
    return params;
}

void applyMemoryAblationVariant(TrainingParams& params, const MemoryAblationVariant& variant) {
    params.spatial_memory_writes_enabled = variant.spatial_memory_writes_enabled;
    params.episodic_memory_writes_enabled = variant.episodic_memory_writes_enabled;
    params.social_memory_writes_enabled = variant.social_memory_writes_enabled;
    params.goal_manager_enabled = variant.goal_manager_enabled;
}

// L2.4 v2 (SPECIES_DIFFERENTIATION_SPEC.md § 4 autocurriculum). Pick
// a TaskTemplate from `templates` weighted by `weight`, deterministic
// in the (generation, episode) pair so that re-running the same
// seed produces the same template assignment. Returns nullptr if the
// template list is empty.
const TaskTemplate* selectTaskTemplate(const std::vector<TaskTemplate>& templates,
                                       std::size_t generation,
                                       std::size_t episode,
                                       std::uint32_t base_seed,
                                       std::size_t* out_idx = nullptr) {
    if (templates.empty()) return nullptr;
    float total_weight = 0.0f;
    for (const auto& t : templates) total_weight += std::max(0.0f, t.weight);
    if (total_weight <= 0.0f) {
        if (out_idx) *out_idx = 0;
        return &templates.front();
    }
    std::mt19937 rng(base_seed
                     + static_cast<std::uint32_t>(generation * 1009u)
                     + static_cast<std::uint32_t>(episode * 31u));
    std::uniform_real_distribution<float> u(0.0f, total_weight);
    const float r = u(rng);
    float acc = 0.0f;
    for (std::size_t i = 0; i < templates.size(); ++i) {
        acc += std::max(0.0f, templates[i].weight);
        if (r <= acc) {
            if (out_idx) *out_idx = i;
            return &templates[i];
        }
    }
    if (out_idx) *out_idx = templates.size() - 1;
    return &templates.back();
}

// L2.6 v12: dynamic template selection. Replaces the static-weight
// version above with one that also accepts an `effective_weights`
// vector (computed from base weight, ACCEL regret score, and SMT
// hard-tasks-first boost). Falls back to base weights if effective
// is empty / wrong size.
const TaskTemplate* selectTaskTemplateDynamic(const std::vector<TaskTemplate>& templates,
                                              const std::vector<float>& effective_weights,
                                              std::size_t generation,
                                              std::size_t episode,
                                              std::uint32_t base_seed,
                                              std::size_t* out_idx) {
    if (templates.empty()) return nullptr;
    const bool use_eff = (effective_weights.size() == templates.size());
    float total_weight = 0.0f;
    for (std::size_t i = 0; i < templates.size(); ++i) {
        total_weight += std::max(0.0f, use_eff ? effective_weights[i] : templates[i].weight);
    }
    if (total_weight <= 0.0f) {
        if (out_idx) *out_idx = 0;
        return &templates.front();
    }
    std::mt19937 rng(base_seed
                     + static_cast<std::uint32_t>(generation * 1009u)
                     + static_cast<std::uint32_t>(episode * 31u));
    std::uniform_real_distribution<float> u(0.0f, total_weight);
    const float r = u(rng);
    float acc = 0.0f;
    for (std::size_t i = 0; i < templates.size(); ++i) {
        acc += std::max(0.0f, use_eff ? effective_weights[i] : templates[i].weight);
        if (r <= acc) {
            if (out_idx) *out_idx = i;
            return &templates[i];
        }
    }
    if (out_idx) *out_idx = templates.size() - 1;
    return &templates.back();
}

// L2.6 v12 (ACCEL Parker-Holder 2022 + SMT ICML 2024): combine
// base weight, regret-based dynamic weight, and hard-tasks-first
// difficulty boost into a single effective weight vector for the
// upcoming generation's template sampling. regret_score is a per-
// template EMA of (best_in_episodes_using_this_template - avg).
// High regret = "agent ALMOST solves it" -> ACCEL says boost it.
// Hard-Tasks-First only applies for the first N generations.
std::vector<float> computeEffectiveTemplateWeights(
    const std::vector<TaskTemplate>& templates,
    const std::vector<float>& regret_score,
    std::size_t generation,
    bool dynamic_weight_enabled,
    std::size_t hard_first_generations) {
    std::vector<float> weights(templates.size(), 0.0f);
    for (std::size_t i = 0; i < templates.size(); ++i) {
        float w = std::max(0.0f, templates[i].weight);
        if (dynamic_weight_enabled && i < regret_score.size()) {
            // Squash regret to [0, 2] to avoid runaway weights.
            const float r = std::clamp(regret_score[i], 0.0f, 2.0f);
            w *= (1.0f + r);
        }
        if (hard_first_generations > 0 && generation < hard_first_generations) {
            // Difficulty 1.0 = no boost; 2.0 = +50% in early gens; tapers
            // linearly to 0 as generation approaches the warm-up window.
            const float diff_boost = std::max(0.0f, templates[i].difficulty - 1.0f);
            const float taper = 1.0f - static_cast<float>(generation) /
                                static_cast<float>(hard_first_generations);
            w *= (1.0f + 0.5f * diff_boost * taper);
        }
        weights[i] = w;
    }
    return weights;
}

// Apply a TaskTemplate's overrides on top of a (per-episode-copy)
// route + TrainingParams. Empty/has=false fields leave the route
// untouched; explicit overrides win over base toml.
void applyTaskTemplate(ProtagonistEcologyConfig& route,
                       TrainingParams& params,
                       const TaskTemplate& tpl) {
    if (tpl.has_protagonist_count) {
        route.protagonist.count = tpl.protagonist_count;
    }
    if (tpl.has_worksite_count) {
        route.worksite.count = tpl.worksite_count;
    }
    if (tpl.has_tree_count) {
        route.tree.count = tpl.tree_count;
    }
    if (tpl.has_worksite_preactivate) {
        route.worksite.preactivate = tpl.worksite_preactivate;
    }
    // Background slot count overrides. We replace the existing slot's
    // count if archetype matches; we don't add new slots (the toml
    // base setup must declare the archetype's slot at least once).
    for (const auto& ov : tpl.background_overrides) {
        bool matched = false;
        for (auto& slot : route.background.slots) {
            if (slot.archetype == ov.archetype) {
                slot.count = ov.count;
                matched = true;
                break;
            }
        }
        if (!matched && ov.count > 0) {
            // Auto-add the slot if it doesn't exist.
            SpeciesSlotConfig slot{};
            slot.archetype = ov.archetype;
            slot.count = ov.count;
            route.background.slots.push_back(std::move(slot));
        }
    }
    if (tpl.has_drive_weight) params.drive_weight = tpl.drive_weight;
    if (tpl.has_outcome_weight) params.outcome_weight = tpl.outcome_weight;
    if (tpl.has_worksite_completion_reward) {
        params.worksite_completion_reward = tpl.worksite_completion_reward;
    }
    if (tpl.has_shelter_camp_reward) {
        params.shelter_camp_reward = tpl.shelter_camp_reward;
    }
    // L5 #11: must_build_to_survive gate. Stored on the params so the
    // episode-end fitness pass can apply the penalty.
    if (tpl.has_must_build_to_survive) {
        params.must_build_to_survive = tpl.must_build_to_survive;
    }
    if (tpl.has_must_build_penalty) {
        params.must_build_penalty = tpl.must_build_penalty;
    }
}

void mergeBehaviorAccumulator(BehaviorAccumulator& dst, const BehaviorAccumulator& src) {
    dst.deposits_total += src.deposits_total;
    dst.deposits_stick += src.deposits_stick;
    dst.deposits_stone += src.deposits_stone;
    dst.worksite_material_deposits_total += src.worksite_material_deposits_total;
    dst.worksite_material_deposits_stick += src.worksite_material_deposits_stick;
    dst.worksite_material_deposits_stone += src.worksite_material_deposits_stone;
    dst.storage_material_deposits_total += src.storage_material_deposits_total;
    dst.storage_material_deposits_stick += src.storage_material_deposits_stick;
    dst.storage_material_deposits_stone += src.storage_material_deposits_stone;
    dst.storage_retrievals_total += src.storage_retrievals_total;
    dst.storage_retrievals_stick += src.storage_retrievals_stick;
    dst.storage_retrievals_stone += src.storage_retrievals_stone;
    dst.storage_forwarded_deposits_total += src.storage_forwarded_deposits_total;
    dst.cooperative_teams_formed_total += src.cooperative_teams_formed_total;
    dst.cooperative_worksite_deliveries_total += src.cooperative_worksite_deliveries_total;
    dst.cooperative_delivery_participations_total += src.cooperative_delivery_participations_total;
    dst.cooperative_team_seconds += src.cooperative_team_seconds;
    dst.cooperative_closest_worksite_distance = std::min(dst.cooperative_closest_worksite_distance, src.cooperative_closest_worksite_distance);
    dst.cooperative_target_inside_seconds += src.cooperative_target_inside_seconds;
    dst.cooperative_blocked_inside_seconds += src.cooperative_blocked_inside_seconds;
    dst.cooperative_no_valid_target_seconds += src.cooperative_no_valid_target_seconds;
    dst.cooperative_transport_progress_distance += src.cooperative_transport_progress_distance;
    dst.cooperative_transport_progress_events += src.cooperative_transport_progress_events;
    dst.cooperative_initial_worksite_distance_sum += src.cooperative_initial_worksite_distance_sum;
    dst.cooperative_initial_worksite_distance_count += src.cooperative_initial_worksite_distance_count;
    dst.cooperative_net_progress_distance += src.cooperative_net_progress_distance;
    dst.cooperative_net_progress_teams += src.cooperative_net_progress_teams;
    dst.cooperative_alignment_sum += src.cooperative_alignment_sum;
    dst.cooperative_alignment_samples += src.cooperative_alignment_samples;
    dst.storage_forwarded_deposits_stick += src.storage_forwarded_deposits_stick;
    dst.storage_forwarded_deposits_stone += src.storage_forwarded_deposits_stone;
    dst.completed_worksites += src.completed_worksites;
    dst.active_fires += src.active_fires;
    dst.harvested_trees += src.harvested_trees;
    dst.chop_attempts += src.chop_attempts;
    dst.chop_successes += src.chop_successes;
    dst.craft_attempts += src.craft_attempts;
    dst.craft_successes += src.craft_successes;
    dst.throw_attempts += src.throw_attempts;
    dst.throw_hits += src.throw_hits;
    dst.hunt_attempts += src.hunt_attempts;
    dst.hunt_successes += src.hunt_successes;
    dst.drank_water_events += src.drank_water_events;
    dst.signal_emits += src.signal_emits;
    dst.signal_response_events += src.signal_response_events;
    dst.signal_co_attendance += src.signal_co_attendance;
    dst.signal_producer_count += src.signal_producer_count;
    dst.signal_listener_count += src.signal_listener_count;
    dst.signal_responder_count += src.signal_responder_count;
    dst.worksite_completion_events += src.worksite_completion_events;
    dst.cooperative_co_presence_seconds += src.cooperative_co_presence_seconds;
    dst.reward_survival_sum += src.reward_survival_sum;
    dst.reward_food_sum += src.reward_food_sum;
    dst.reward_intrinsic_sum += src.reward_intrinsic_sum;
    dst.reward_approach_sum += src.reward_approach_sum;
    dst.reward_goal_completion_sum += src.reward_goal_completion_sum;
    dst.reward_drive_sum += src.reward_drive_sum;
    dst.reward_combat_sum += src.reward_combat_sum;
    dst.reward_construction_sum += src.reward_construction_sum;
    dst.reward_communication_sum += src.reward_communication_sum;
    dst.reward_social_sum += src.reward_social_sum;
    dst.reward_hunt_credit_sum += src.reward_hunt_credit_sum;
    dst.survived_protagonists += src.survived_protagonists;
    dst.total_protagonists += src.total_protagonists;
    dst.dnc_usage_mean_sum += src.dnc_usage_mean_sum;
    dst.dnc_write_peak_sum += src.dnc_write_peak_sum;
    dst.dnc_read_peak_sum += src.dnc_read_peak_sum;
    dst.dnc_precedence_peak_sum += src.dnc_precedence_peak_sum;
    dst.dnc_samples += src.dnc_samples;
    for (std::size_t i = 0; i < dst.species_spatial.size(); ++i) {
        auto& out = dst.species_spatial[i];
        const auto& in = src.species_spatial[i];
        out.sum_x += in.sum_x;
        out.sum_y += in.sum_y;
        out.sum_x2 += in.sum_x2;
        out.sum_y2 += in.sum_y2;
        out.samples += in.samples;
        for (std::size_t cell = 0; cell < out.grid5x5.size(); ++cell) {
            out.grid5x5[cell] += in.grid5x5[cell];
        }
    }
}

double averagePerEpisode(double total, std::size_t episodes) {
    return episodes == 0 ? 0.0 : total / static_cast<double>(episodes);
}

double primaryMetricValue(const MemoryAblationResultRow& row) {
    switch (row.task) {
        case MemoryAblationTaskKind::WaterReturn: return row.drank_water_events_avg;
        case MemoryAblationTaskKind::DangerAvoidance: return row.survived_avg;
        case MemoryAblationTaskKind::WorksiteReturn: return row.worksite_completion_events_avg;
        case MemoryAblationTaskKind::SignalResponse: return row.signal_response_events_avg;
        // A3.S2 scout-worker: primary = signal_responder_count (how many
        // workers actually reached the emitter/food halo). signal_response_
        // events_avg is also reasonable but counts halo entries per emit,
        // while responder_count counts unique agents.
        case MemoryAblationTaskKind::CommScoutWorker: return row.signal_responder_count_avg;
        // A3.S3 danger warning: primary = survived (deaths ablation drop is
        // the cleanest probe; high signal noise should reduce survival).
        case MemoryAblationTaskKind::CommDangerWarning: return row.survived_avg;
        // A3.S4 build request: primary = worksite_completion_events (the
        // same as WorksiteReturn but expected to drop with signal_disabled
        // since the worksite is no longer directly visible).
        case MemoryAblationTaskKind::CommBuildRequest: return row.worksite_completion_events_avg;
    }
    return 0.0;
}

std::string_view primaryMetricName(MemoryAblationTaskKind task) {
    switch (task) {
        case MemoryAblationTaskKind::WaterReturn: return "drank_water_events";
        case MemoryAblationTaskKind::DangerAvoidance: return "survived";
        case MemoryAblationTaskKind::WorksiteReturn: return "worksite_completion_events";
        case MemoryAblationTaskKind::SignalResponse: return "signal_response_events";
        case MemoryAblationTaskKind::CommScoutWorker: return "signal_responder_count";
        case MemoryAblationTaskKind::CommDangerWarning: return "survived";
        case MemoryAblationTaskKind::CommBuildRequest: return "worksite_completion_events";
    }
    return "metric";
}

std::string jsonEscape(std::string_view input) {
    std::string out;
    out.reserve(input.size() + 8);
    for (const char ch : input) {
        switch (ch) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += ch; break;
        }
    }
    return out;
}

std::vector<ResolvedBackgroundSlot> resolveBackgroundSlots(const ProtagonistEcologyConfig& route) {
    std::vector<ResolvedBackgroundSlot> resolved_slots;
    if (!route.background.slots.empty()) {
        resolved_slots.reserve(route.background.slots.size());
        for (const auto& slot : route.background.slots) {
            resolved_slots.push_back({parseSpeciesArchetype(slot.archetype), slot.count});
        }
        return resolved_slots;
    }

    if (route.background.forager_count > 0) {
        resolved_slots.push_back({SpeciesArchetype::SmallForager, route.background.forager_count});
    }
    if (route.background.predator_count > 0) {
        resolved_slots.push_back({SpeciesArchetype::PackHunter, route.background.predator_count});
    }
    return resolved_slots;
}

std::vector<std::unique_ptr<IGenome>> loadProtagonistCheckpointPopulation(const ProtagonistEcologyConfig& route,
                                                                          const std::filesystem::path& checkpoint_dir);

void copyIfExists(const std::filesystem::path& from, const std::filesystem::path& to) {
    if (!std::filesystem::exists(from) || !std::filesystem::is_regular_file(from)) {
        return;
    }
    std::error_code ec;
    if (to.has_parent_path()) {
        std::filesystem::create_directories(to.parent_path(), ec);
    }
    std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing, ec);
}

std::size_t saveNeatCheckpointPopulation(const std::vector<std::unique_ptr<IGenome>>& population,
                                         const std::filesystem::path& checkpoint_dir,
                                         std::vector<std::string>& saved_files) {
    std::error_code ec;
    std::filesystem::create_directories(checkpoint_dir, ec);
    saved_files.clear();
    saved_files.reserve(population.size());
    std::size_t saved = 0;
    for (const auto& genome : population) {
        if (genome == nullptr) {
            continue;
        }
        const auto* neat_genome = dynamic_cast<const NeatGenome*>(genome.get());
        if (neat_genome == nullptr) {
            continue;
        }
        const auto filename = std::string("genome_") + std::to_string(genome->id().value) + ".bin";
        if (neat_genome->saveToFile(checkpoint_dir / filename)) {
            ++saved;
            saved_files.push_back(filename);
        }
    }
    return saved;
}

std::vector<std::unique_ptr<IGenome>> loadBackgroundCheckpointPopulation(const ProtagonistEcologyConfig& route,
                                                                         SpeciesArchetype archetype,
                                                                         std::size_t expected_count,
                                                                         const std::filesystem::path& checkpoint_dir) {
    if (!std::filesystem::exists(checkpoint_dir) || !std::filesystem::is_directory(checkpoint_dir)) {
        throw std::runtime_error("background checkpoint directory is not a directory: " + checkpoint_dir.string());
    }

    std::vector<std::filesystem::path> genome_paths;
    for (const auto& entry : std::filesystem::directory_iterator(checkpoint_dir)) {
        if (!entry.is_regular_file()) {
            continue;
        }
        const auto filename = entry.path().filename().string();
        if (filename.starts_with("genome_") && entry.path().extension() == ".bin") {
            genome_paths.push_back(entry.path());
        }
    }
    std::sort(genome_paths.begin(), genome_paths.end());

    std::vector<std::unique_ptr<IGenome>> population;
    population.reserve(genome_paths.size());
    for (const auto& path : genome_paths) {
        auto genome = NeatGenome::loadFromFile(path);
        if (genome == nullptr) {
            throw std::runtime_error("failed to load background checkpoint genome: " + path.string());
        }
        if (genome->inputDim() != backgroundSensoryDim(route)
            || genome->outputDim() != backgroundOutputDim(archetype, &route)) {
            throw std::runtime_error("checkpoint background genome shape does not match current scenario: " + path.string());
        }
        population.push_back(std::move(genome));
    }

    if (population.empty()) {
        throw std::runtime_error("background checkpoint contains no genome_*.bin files: " + checkpoint_dir.string());
    }
    if (expected_count > 0 && population.size() != expected_count) {
        throw std::runtime_error("background checkpoint genome file count does not match the count recorded in the checkpoint manifest: " + checkpoint_dir.string());
    }
    return population;
}

void saveBackgroundEvolutionState(const NeatEvolutionState& state,
                                  SpeciesArchetype archetype,
                                  const std::filesystem::path& checkpoint_dir,
                                  std::size_t population_count) {
    std::error_code ec;
    std::filesystem::create_directories(checkpoint_dir, ec);
    std::ofstream meta(checkpoint_dir / "meta.toml", std::ios::out | std::ios::trunc);
    if (!meta.is_open()) {
        throw std::runtime_error("failed to write background checkpoint meta: " + (checkpoint_dir / "meta.toml").string());
    }

    std::vector<std::pair<SpeciesId, std::string>> representatives;
    representatives.reserve(state.speciation_state.previous_species.size());
    for (const auto& previous : state.speciation_state.previous_species) {
        const auto filename = std::string("species_") + std::to_string(previous.id.value) + "_representative.bin";
        if (!previous.representative.saveToFile(checkpoint_dir / filename)) {
            throw std::runtime_error("failed to write background representative genome: " + (checkpoint_dir / filename).string());
        }
        representatives.push_back({previous.id, filename});
    }

    meta << "schema_version = 1\n";
    meta << "archetype = \"" << jsonEscape(std::string(speciesArchetypeName(archetype))) << "\"\n";
    meta << "population_count = " << population_count << "\n";
    meta << "rng_state = \"" << jsonEscape(state.rng_state) << "\"\n";
    meta << "innovation_next_value = " << state.innovation_tracker_state.next_innovation_value << "\n";
    meta << "innovation_next_node_id = " << static_cast<std::uint64_t>(state.innovation_tracker_state.next_node_id) << "\n\n";
    meta << "[speciation]\n";
    meta << "compatibility_threshold = " << state.speciation_state.compatibility_threshold << "\n";
    meta << "next_species_id = " << state.speciation_state.next_species_id.value << "\n";
    for (const auto& [species_id, filename] : representatives) {
        meta << "\n[[previous_species]]\n";
        meta << "id = " << species_id.value << "\n";
        meta << "representative_file = \"" << jsonEscape(filename) << "\"\n";
    }
}

NeatEvolutionState loadBackgroundEvolutionState(const std::filesystem::path& checkpoint_dir) {
    const auto meta_path = checkpoint_dir / "meta.toml";
    const auto meta = config::Config::loadFromFile(meta_path);

    NeatEvolutionState state;
    state.rng_state = meta.getOr<std::string>("rng_state", "");
    state.innovation_tracker_state.next_innovation_value =
        static_cast<std::uint64_t>(meta.getOr<std::size_t>("innovation_next_value", 1));
    state.innovation_tracker_state.next_node_id =
        static_cast<NodeId>(meta.getOr<std::size_t>("innovation_next_node_id", 1));
    state.speciation_state.compatibility_threshold =
        meta.getOr<double>("speciation.compatibility_threshold", 3.0);
    state.speciation_state.next_species_id =
        SpeciesId{meta.getOr<std::size_t>("speciation.next_species_id", 1)};

    if (auto previous_species = meta.raw().at_path("previous_species"); previous_species && previous_species.is_array()) {
        if (const auto* arr = previous_species.as_array()) {
            state.speciation_state.previous_species.reserve(arr->size());
            for (const auto& element : *arr) {
                const auto* previous_table = element.as_table();
                if (previous_table == nullptr) {
                    continue;
                }
                const auto species_id = SpeciesId{
                    static_cast<std::uint64_t>((*previous_table)["id"].value<std::int64_t>().value_or(0))};
                const auto filename = (*previous_table)["representative_file"].value<std::string>().value_or("");
                if (!species_id || filename.empty()) {
                    continue;
                }
                auto representative = NeatGenome::loadFromFile(checkpoint_dir / filename);
                if (representative == nullptr) {
                    throw std::runtime_error("failed to load background representative genome: " + (checkpoint_dir / filename).string());
                }
                state.speciation_state.previous_species.push_back(
                    SpeciationPreviousSpeciesState{species_id, std::move(*representative)});
            }
        }
    }

    return state;
}

void saveTrainingCheckpointState(const std::filesystem::path& checkpoint_dir,
                                 const TrainingCheckpointState& state) {
    std::ofstream file(checkpoint_dir / "checkpoint_state.toml", std::ios::out | std::ios::trunc);
    if (!file.is_open()) {
        throw std::runtime_error("failed to write checkpoint_state.toml: " + (checkpoint_dir / "checkpoint_state.toml").string());
    }

    file << "schema_version = 1\n";
    file << "evaluated_generation = " << state.evaluated_generation << "\n";
    file << "resume_generation = " << state.resume_generation << "\n";
    file << "best_fitness_seen = " << state.best_fitness_seen << "\n\n";
    file << "[protagonist_evolution]\n";
    file << "rng_state = \"" << jsonEscape(state.protagonist_evolution_state.rng_state) << "\"\n";
    for (const auto& entry : state.background_species) {
        file << "\n[[background_species]]\n";
        file << "slot_index = " << entry.slot_index << "\n";
        file << "archetype = \"" << jsonEscape(std::string(speciesArchetypeName(entry.archetype))) << "\"\n";
        file << "directory = \"" << jsonEscape(entry.directory) << "\"\n";
        file << "population_count = " << entry.population_count << "\n";
    }
}

TrainingCheckpointState loadTrainingCheckpointState(const std::filesystem::path& checkpoint_dir) {
    const auto config = config::Config::loadFromFile(checkpoint_dir / "checkpoint_state.toml");
    TrainingCheckpointState state;
    state.evaluated_generation = config.getOr<std::size_t>("evaluated_generation", 0);
    state.resume_generation = config.getOr<std::size_t>("resume_generation", state.evaluated_generation);
    state.best_fitness_seen = config.getOr<double>("best_fitness_seen", -std::numeric_limits<double>::infinity());
    state.protagonist_evolution_state.rng_state = config.getOr<std::string>("protagonist_evolution.rng_state", "");

    if (auto background_species = config.raw().at_path("background_species"); background_species && background_species.is_array()) {
        if (const auto* arr = background_species.as_array()) {
            state.background_species.reserve(arr->size());
            for (const auto& element : *arr) {
                const auto* table = element.as_table();
                if (table == nullptr) {
                    continue;
                }
                TrainingCheckpointBackgroundEntry entry;
                entry.slot_index = static_cast<std::size_t>((*table)["slot_index"].value<std::int64_t>().value_or(0));
                entry.population_count = static_cast<std::size_t>((*table)["population_count"].value<std::int64_t>().value_or(0));
                entry.directory = (*table)["directory"].value<std::string>().value_or("");
                entry.archetype = parseSpeciesArchetype((*table)["archetype"].value<std::string>().value_or("large_herbivore"));
                if (!entry.directory.empty()) {
                    state.background_species.push_back(std::move(entry));
                }
            }
        }
    }

    return state;
}

std::optional<LoadedTrainingCheckpoint> tryLoadTrainingCheckpoint(const ProtagonistEcologyConfig& route,
                                                                  const std::filesystem::path& checkpoint_dir,
                                                                  const std::vector<ResolvedBackgroundSlot>& resolved_slots) {
    const auto state_path = checkpoint_dir / "checkpoint_state.toml";
    if (!std::filesystem::exists(state_path)) {
        return std::nullopt;
    }

    auto checkpoint_state = loadTrainingCheckpointState(checkpoint_dir);
    LoadedTrainingCheckpoint loaded;
    loaded.start_generation = checkpoint_state.resume_generation;
    loaded.best_fitness_seen = checkpoint_state.best_fitness_seen;
    loaded.protagonist_evolution_state = std::move(checkpoint_state.protagonist_evolution_state);
    loaded.protagonist_population = loadProtagonistCheckpointPopulation(route, checkpoint_dir);

    const std::size_t expected_background_slots = std::count_if(
        resolved_slots.begin(),
        resolved_slots.end(),
        [](const ResolvedBackgroundSlot& slot) { return slot.count > 0; });
    if (checkpoint_state.background_species.size() != expected_background_slots) {
        throw std::runtime_error("checkpoint background species slot count does not match current scenario");
    }

    loaded.background_species.reserve(expected_background_slots);
    std::size_t expected_slot_index = 0;
    for (const auto& slot : resolved_slots) {
        if (slot.count == 0) {
            ++expected_slot_index;
            continue;
        }
        const auto entry_it = std::find_if(
            checkpoint_state.background_species.begin(),
            checkpoint_state.background_species.end(),
            [&](const TrainingCheckpointBackgroundEntry& entry) {
                return entry.slot_index == expected_slot_index;
            });
        if (entry_it == checkpoint_state.background_species.end()) {
            throw std::runtime_error("checkpoint missing background species slot state");
        }
        if (entry_it->archetype != slot.archetype) {
            throw std::runtime_error("checkpoint background species archetype does not match current scenario");
        }
        const auto species_dir = checkpoint_dir / entry_it->directory;
        LoadedTrainingCheckpoint::BackgroundSpeciesState species_state;
        species_state.archetype = slot.archetype;
        // Background populations evolve in size across generations (predator/prey
        // dynamics grow or shrink each species), so the saved count is authoritative
        // for resume rather than the configured initial count. Validate the on-disk
        // genome files against the checkpoint manifest's recorded population_count
        // (integrity), not against slot.count (the scenario's initial seed count).
        species_state.population = loadBackgroundCheckpointPopulation(
            route, slot.archetype, entry_it->population_count, species_dir);
        species_state.evolution_state = loadBackgroundEvolutionState(species_dir);
        loaded.background_species.push_back(std::move(species_state));
        ++expected_slot_index;
    }

    return loaded;
}

ProtagonistBrainArchitecture configuredBrainArchitecture(const ProtagonistEcologyConfig& config) {
    return config.compute.protagonist_recurrent_cfc_enabled
        ? ProtagonistBrainArchitecture::BottleneckCfc
        : ProtagonistBrainArchitecture::DenseDnc;
}

std::size_t configuredHiddenDim(const ProtagonistEcologyConfig& config) {
    return config.compute.protagonist_recurrent_cfc_enabled
        ? config.compute.protagonist_recurrent_cfc_hidden_dim
        : config.protagonist.hidden_dim;
}

std::vector<std::unique_ptr<IGenome>> createInitialPopulation(const ProtagonistEcologyConfig& route) {
    std::mt19937 rng(route.random_seed == 0 ? std::random_device{}() : route.random_seed);
    std::vector<std::unique_ptr<IGenome>> population;
    population.reserve(route.protagonist.count);
    const auto sensory_dim = protagonistSensoryDim(route);
    for (std::size_t i = 0; i < route.protagonist.count; ++i) {
        population.push_back(ProtagonistGenome::random(
            GenomeId{i + 1},
            sensory_dim,
            configuredHiddenDim(route),
            route.protagonist.memory_cells,
            route.protagonist.memory_slots,
            route.protagonist.read_heads,
            route.protagonist.action_dim,
            rng,
            configuredBrainArchitecture(route),
            route.compute.protagonist_recurrent_cfc_backbone_dim));
    }
    return population;
}

void seedExtendedActionFeedbackWeights(const ProtagonistEcologyConfig& route,
                                       ProtagonistGenome& genome,
                                       bool input_was_extended) {
    if (!input_was_extended
        || !route.compute.protagonist_recurrent_cfc_enabled
        || !route.compute.protagonist_recurrent_cfc_action_feedback_enabled
        || route.compute.protagonist_recurrent_cfc_action_feedback_init_scale <= 0.0f) {
        return;
    }
    const std::size_t target_input_dim = protagonistSensoryDim(route);
    if (target_input_dim < route.protagonist.action_dim) {
        return;
    }
    const std::size_t begin = target_input_dim - route.protagonist.action_dim;
    const std::uint32_t seed = route.random_seed
        ^ static_cast<std::uint32_t>(genome.id().value * 0x9E3779B9u);
    genome.seedInputChannelWeights(begin,
                                   route.protagonist.action_dim,
                                   route.compute.protagonist_recurrent_cfc_action_feedback_init_scale,
                                   seed);
}

std::vector<std::unique_ptr<IGenome>> loadProtagonistCheckpointPopulation(const ProtagonistEcologyConfig& route,
                                                                         const std::filesystem::path& checkpoint_dir) {
    if (!std::filesystem::exists(checkpoint_dir) || !std::filesystem::is_directory(checkpoint_dir)) {
        throw std::runtime_error("runtime.resume_checkpoint_path is not a directory: " + checkpoint_dir.string());
    }

    std::vector<std::filesystem::path> genome_paths;
    for (const auto& entry : std::filesystem::directory_iterator(checkpoint_dir)) {
        if (!entry.is_regular_file()) {
            continue;
        }
        const auto filename = entry.path().filename().string();
        if (filename.starts_with("genome_") && entry.path().extension() == ".bin") {
            genome_paths.push_back(entry.path());
        }
    }
    std::sort(genome_paths.begin(), genome_paths.end());

    std::vector<std::unique_ptr<IGenome>> population;
    population.reserve(genome_paths.size());
    for (const auto& path : genome_paths) {
        auto genome = ProtagonistGenome::loadFromFile(path);
        if (genome == nullptr) {
            throw std::runtime_error(describeProtagonistGenomeLoadFailure(path,
                                                                         "failed to load protagonist checkpoint genome: "));
        }
        // One-pot warmstart: a checkpoint evolved with a smaller action_dim is
        // grown to the configured (locked) action_dim by zero-filling the new
        // action columns, so old behavior is preserved while phases D/E reserve
        // their output slots. Only the action dimension may differ; every other
        // dimension must still match the shape check below.
        if (route.protagonist_unified_encoding_enabled
            && route.protagonist.action_dim > genome->actionDim()) {
            if (!genome->extendActionDim(route.protagonist.action_dim)) {
                throw std::runtime_error("failed to extend protagonist checkpoint genome action dimension: " + path.string());
            }
        }
        if (route.allow_append_only_input_extension
            && genome->inputDim() < protagonistSensoryDim(route)) {
            const bool input_was_extended = genome->extendInputDim(protagonistSensoryDim(route));
            seedExtendedActionFeedbackWeights(route, *genome, input_was_extended);
        }
        if (genome->inputDim() != protagonistSensoryDim(route)
            || genome->architecture() != configuredBrainArchitecture(route)
            || (genome->architecture() == ProtagonistBrainArchitecture::BottleneckCfc
                && genome->cfcBackboneDim() != route.compute.protagonist_recurrent_cfc_backbone_dim)
            || genome->hiddenDim() != configuredHiddenDim(route)
            || genome->memoryCells() != route.protagonist.memory_cells
            || genome->memorySlots() != route.protagonist.memory_slots
            || genome->readHeads() != route.protagonist.read_heads
            || genome->actionDim() != route.protagonist.action_dim) {
            throw std::runtime_error("checkpoint protagonist genome shape does not match current scenario: " + path.string());
        }
        population.push_back(std::move(genome));
    }

    if (population.empty()) {
        throw std::runtime_error("runtime.resume_checkpoint_path contains no protagonist genome_*.bin files: " + checkpoint_dir.string());
    }
    return population;
}

std::vector<std::unique_ptr<IGenome>> createPopulationFromGenomeFile(const ProtagonistEcologyConfig& route,
                                                                     const std::filesystem::path& genome_path) {
    auto loaded = ProtagonistGenome::loadFromFile(genome_path);
    if (loaded == nullptr) {
        throw std::runtime_error(describeProtagonistGenomeLoadFailure(genome_path,
                                                                     "failed to load protagonist genome: "));
    }

    // One-pot warmstart: grow a smaller-action_dim genome to the configured
    // (locked) action_dim, zero-filling new action columns (see checkpoint
    // population path above for rationale).
    if (route.protagonist_unified_encoding_enabled
        && route.protagonist.action_dim > loaded->actionDim()) {
        if (!loaded->extendActionDim(route.protagonist.action_dim)) {
            throw std::runtime_error("failed to extend protagonist genome action dimension");
        }
    }

    if (route.allow_append_only_input_extension
        && loaded->inputDim() < protagonistSensoryDim(route)) {
        const bool input_was_extended = loaded->extendInputDim(protagonistSensoryDim(route));
        seedExtendedActionFeedbackWeights(route, *loaded, input_was_extended);
    }

    if (loaded->inputDim() != protagonistSensoryDim(route)
        || loaded->architecture() != configuredBrainArchitecture(route)
        || (loaded->architecture() == ProtagonistBrainArchitecture::BottleneckCfc
            && loaded->cfcBackboneDim() != route.compute.protagonist_recurrent_cfc_backbone_dim)
        || loaded->hiddenDim() != configuredHiddenDim(route)
        || loaded->memoryCells() != route.protagonist.memory_cells
        || loaded->memorySlots() != route.protagonist.memory_slots
        || loaded->readHeads() != route.protagonist.read_heads
        || loaded->actionDim() != route.protagonist.action_dim) {
        throw std::runtime_error("loaded protagonist genome shape does not match current scenario");
    }

    std::vector<std::unique_ptr<IGenome>> population;
    population.reserve(route.protagonist.count);
    for (std::size_t i = 0; i < route.protagonist.count; ++i) {
        auto cloned = std::make_unique<ProtagonistGenome>(*loaded);
        cloned->setId(GenomeId{i + 1});
        population.push_back(std::move(cloned));
    }
    return population;
}

std::vector<std::unique_ptr<IGenome>> createConfiguredPreviewPopulation(const config::Config& config,
                                                                        const ProtagonistEcologyConfig& route) {
    const auto genome_path = config.getOr<std::string>("runtime.protagonist_genome_path", "");
    if (genome_path.empty()) {
        return {};
    }
    return createPopulationFromGenomeFile(route, std::filesystem::path(genome_path));
}

std::vector<std::unique_ptr<IGenome>> createEvaluationPopulationFromConfig(const config::Config& config,
                                                                           const ProtagonistEcologyConfig& route) {
    const auto checkpoint_path = config.getOr<std::string>("runtime.resume_checkpoint_path", "");
    if (!checkpoint_path.empty()) {
        return loadProtagonistCheckpointPopulation(route, std::filesystem::path(checkpoint_path));
    }

    const auto genome_path = config.getOr<std::string>("runtime.protagonist_genome_path", "");
    if (!genome_path.empty()) {
        return createPopulationFromGenomeFile(route, std::filesystem::path(genome_path));
    }

    throw std::runtime_error(
        "memory ablation requires runtime.resume_checkpoint_path or runtime.protagonist_genome_path");
}

std::vector<IGenome*> rawGenomePointers(std::vector<std::unique_ptr<IGenome>>& population) {
    std::vector<IGenome*> raw;
    raw.reserve(population.size());
    for (auto& genome : population) {
        raw.push_back(genome.get());
    }
    return raw;
}

std::vector<std::unique_ptr<IGenome>> createInitialNeatPopulation(std::size_t count,
                                                                  std::size_t input_dim,
                                                                  std::size_t output_dim,
                                                                  GenomeId start_id,
                                                                  InnovationTracker& tracker,
                                                                  std::mt19937& rng) {
    std::vector<std::unique_ptr<IGenome>> population;
    population.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        population.push_back(NeatGenome::minimal(
            GenomeId{start_id.value + i},
            input_dim,
            output_dim,
            tracker,
            rng));
    }
    return population;
}

double evaluateFoodReward(const Agent& agent, const IWorld& world) {
    (void)world;
    const double plant = static_cast<double>(agent.plantFoodThisTick());
    const double meat = static_cast<double>(agent.meatFoodThisTick());
    const double total = plant + meat;
    const double diet = static_cast<double>(agent.dietPreference());
    const double match = total > 0.0
        ? (((1.0 - diet) * plant) + (diet * meat)) / total
        : 0.0;
    return total > 0.0 ? total * (0.5 + 0.75 * match) : static_cast<double>(agent.foodEatenThisTick());
}

double evaluateIntrinsicReward(const Agent& agent) {
    if (!agent.discoveredNewCellThisTick()) {
        return 0.0;
    }
    const double visited_cells = static_cast<double>(std::max<std::size_t>(std::size_t{1}, agent.visitedCellCount()));
    return 1.0 / std::sqrt(visited_cells);
}

bool usesControlledSignalEmitter(const ProtagonistEcologyConfig& route) {
    if (route.signal.controlled_emitter_enabled) {
        return true;
    }
    // Backward-compat: keep the old behaviour for memory ablation eval even
    // if the new flag was forgotten in an older config.
    return route.isEvalRole() && route.scenario_name == "memory_ablation_signal_response";
}

// Pick a controlled-emitter position for a single episode. When randomisation
// is off, falls back to the legacy fixed offset so memory ablation eval keeps
// its existing distribution. When randomisation is on, samples a fresh angle
// + radius jitter around base.center, so the policy cannot just memorise one
// fixed direction.
Vec2 controlledSignalEmitterPosition(const ProtagonistEcologyConfig& route, std::mt19937& rng) {
    const auto& cfg = route.signal;
    if (!cfg.controlled_emitter_randomize_position) {
        // Place the emitter so its SignalPerception halo (radius 16) just
        // reaches the nest edge. Agents in the nest sometimes hear the pulse,
        // switch goal to RespondSignal, walk towards it, and then have to
        // remember the heading during the silent gap between pulses.
        return Vec2{
            std::clamp(route.base.center.x - 18.0f, 0.0f, route.world_size.x),
            std::clamp(route.base.center.y + 8.0f, 0.0f, route.world_size.y),
        };
    }
    std::uniform_real_distribution<float> angle_dist(0.0f, 6.2831853f);
    std::uniform_real_distribution<float> jitter_dist(-cfg.controlled_emitter_offset_jitter, cfg.controlled_emitter_offset_jitter);
    const float angle = angle_dist(rng);
    const float radius = std::max(2.0f, cfg.controlled_emitter_offset_radius + jitter_dist(rng));
    return Vec2{
        std::clamp(route.base.center.x + radius * std::cos(angle), 0.0f, route.world_size.x),
        std::clamp(route.base.center.y + radius * std::sin(angle), 0.0f, route.world_size.y),
    };
}

void emitControlledSignal(World2D& world,
                          SignalLayer& signal_layer,
                          const ProtagonistEcologyConfig& route,
                          const Vec2& emitter_pos,
                          ResourceLayer* resource_layer,
                          std::mt19937& rng) {
    // A3.S1 ablation::Disabled - drop the emit entirely. The downstream
    // food drop still happens (so the listener has a reachable target if
    // any other emit signals the same area), but no signal pulse exists
    // for any listener to follow. ablation::Noise perturbs emit position.
    const bool ablation_disabled = route.signal.ablation == SignalAblation::Disabled;
    if (ablation_disabled) {
        return;  // no pulse, no food (food without signal is no probe target)
    }
    Vec2 effective_pos = emitter_pos;
    if (route.signal.ablation == SignalAblation::Noise && route.signal.noise_position_stddev > 0.0f) {
        std::normal_distribution<float> noise(0.0f, route.signal.noise_position_stddev);
        effective_pos.x = std::clamp(emitter_pos.x + noise(rng), 0.0f, route.world_size.x);
        effective_pos.y = std::clamp(emitter_pos.y + noise(rng), 0.0f, route.world_size.y);
    }

    std::vector<float> signal(signal_layer.channels(), 0.0f);
    if (signal.empty()) {
        return;
    }

    // A3.S1 ablation::OneChannelOnly forces channel 0; for the controlled
    // emitter this is already the default so no change is required, but
    // we keep the logic explicit for symmetry with the EmitSignalCapability
    // subscriber path.
    signal[0] = 1.0f;
    signal_layer.emitWithHistory(
        kInvalidAgentId,
        effective_pos,
        signal,
        world.currentTick(),
        world.currentTimeSeconds());
    world.eventBus().publish(events::Event{
        events::EventType::AgentEmittedSignal,
        events::AgentEmittedSignal{kInvalidAgentId, effective_pos, 0, signal[0]},
        world.currentTick(),
        world.currentTimeSeconds()});

    // Drop transient food at the emitter so an agent that learns "follow the
    // signal" gets a real reward signal once it arrives. Without this hook the
    // policy has no concrete reason to traverse the silent gap.
    const auto& cfg = route.signal;
    if (resource_layer != nullptr && cfg.controlled_emitter_food_count > 0 && cfg.controlled_emitter_food_amount > 0.0f) {
        std::uniform_real_distribution<float> r_dist(0.0f, cfg.controlled_emitter_food_radius);
        std::uniform_real_distribution<float> a_dist(0.0f, 6.2831853f);
        for (std::size_t i = 0; i < cfg.controlled_emitter_food_count; ++i) {
            const float r = r_dist(rng);
            const float a = a_dist(rng);
            const Vec2 food_pos{
                std::clamp(emitter_pos.x + r * std::cos(a), 0.0f, route.world_size.x),
                std::clamp(emitter_pos.y + r * std::sin(a), 0.0f, route.world_size.y),
            };
            resource_layer->addCorpse(food_pos, cfg.controlled_emitter_food_amount, world);
        }
    }
}

void evaluatePopulation(World2D& world,
                        const ProtagonistEcologyConfig& route,
                        const TrainingParams& params,
                        const std::vector<std::unique_ptr<IGenome>>& population,
                        const std::vector<BackgroundSpecies>& background_species,
                        BehaviorAccumulator& behavior,
                        const std::atomic<bool>& stop_requested,
                        TraceRecorder* trace_recorder,
                        CreditFairnessMetrics* out_fairness = nullptr,
                        // D-044: empty path = debug CSVs disabled. Ablation
                        // runs pass run_dir so per-payout / per-channel /
                        // signal_debug logs land inside that single run's
                        // directory instead of accumulating in a global
                        // data/runs/_*.csv across every ablation ever run
                        // (which previously grew to multi-GB; see
                        // 2026-05-23 7.07 GB / 110M-row incident).
                        const std::filesystem::path& debug_csv_dir = {},
                        std::unordered_map<GenomeId, std::size_t>* out_worksite_materials = nullptr) {
    auto* agent_layer = world.getLayer<AgentLayer>();
    if (agent_layer == nullptr) {
        throw std::runtime_error("AgentLayer missing from protagonist training world");
    }
    auto* worksite_layer = world.getLayer<WorksiteLayer>();
    auto* object_layer = world.getLayer<ObjectLayer>();
    auto* logistics_layer = world.getLayer<NurseryLogisticsLayer>();
    auto* campfire_layer = world.getLayer<CampfireLayer>();
    auto* signal_layer = world.getLayer<SignalLayer>();
    auto* resource_layer = world.getLayer<ResourceLayer>();
    auto* survival_layer = world.getLayer<SurvivalStatusLayer>();
    auto* tree_layer = world.getLayer<TreeLayer>();
    auto* water_layer = world.getLayer<WaterLayer>();
    const bool controlled_signal_emitter = signal_layer != nullptr && usesControlledSignalEmitter(route);
    SimTimeSeconds next_controlled_signal_emit_seconds = 0.0;
    // Episode-local RNG for controlled-emitter position randomisation + food
    // scatter. Seeded from world tick so resumed runs are reproducible per
    // episode but episodes within a generation get distinct emitter angles.
    std::mt19937 controlled_emitter_rng{
        static_cast<std::mt19937::result_type>(
            static_cast<std::uint64_t>(world.currentTick()) ^
            (static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(&world)) >> 4))};
    Vec2 controlled_emitter_pos = controlled_signal_emitter
        ? controlledSignalEmitterPosition(route, controlled_emitter_rng)
        : Vec2{0.0f, 0.0f};
    const SimTimeSeconds controlled_emitter_period_seconds = std::max<SimTimeSeconds>(
        0.1, route.signal.controlled_emitter_period_seconds);

    std::unordered_set<GenomeId> protagonist_ids;
    protagonist_ids.reserve(population.size());
    for (const auto& genome : population) {
        protagonist_ids.insert(genome->id());
    }
    std::unordered_map<GenomeId, SpeciesArchetype> bg_archetype_by_id;
    for (const auto& species : background_species) {
        if (species.population == nullptr) continue;
        for (const auto& genome : *species.population) {
            if (genome != nullptr) {
                bg_archetype_by_id.emplace(genome->id(), species.archetype);
            }
        }
    }

    const std::size_t worksite_completion_baseline = worksite_layer != nullptr ? worksite_layer->completedSiteCount() : 0;
    std::size_t worksite_completion_running = worksite_completion_baseline;
    struct SignalEmitInfo {
        SimTimeSeconds time_seconds{0.0};
        Vec2 position{};
        Tick tick{0};
        std::uint8_t channel{0};  // A3.S1: track which channel this emit was on.
    };
    struct AttackEventInfo {
        AgentId attacker{0};
        AgentId victim{0};
        float damage{0.0f};
        Vec2 attacker_pos{};
        Vec2 victim_pos{};
        bool attacker_is_predator{false};
    };
    std::unordered_map<AgentId, SignalEmitInfo> last_signal_emit;
    std::vector<events::AgentEmittedSignal> tick_emits;
    tick_emits.reserve(64);
    std::vector<AttackEventInfo> tick_attacks;
    tick_attacks.reserve(64);
    // CT-2/CT-3 structured action events collected per tick. The memory write
    // loop reads these to populate episodic memory with chop/build/deposit
    // experiences for each participating agent.
    std::vector<events::ChopCompleted> tick_chop_completed;
    tick_chop_completed.reserve(16);
    std::vector<events::BuildCompleted> tick_build_completed;
    tick_build_completed.reserve(8);
    std::vector<events::WorksiteMaterialDeposited> tick_deposits;
    tick_deposits.reserve(32);
    std::vector<events::ObjectDropped> tick_object_drops;
    tick_object_drops.reserve(32);
    std::vector<events::ObjectPickedUp> tick_object_pickups;
    tick_object_pickups.reserve(32);
    std::unordered_set<std::uint64_t> storage_sourced_object_ids;
    // Stage 2 hunt credit: track cumulative damage each attacker dealt to
    // each victim across the episode. When a victim dies (collected via the
    // AgentDied subscriber's tick_deaths list), we look up this ledger and
    // distribute joint_hunt_reward by damage share, so a bystander who
    // happened to be near the kill but contributed no damage gets zero.
    std::unordered_map<AgentId, std::unordered_map<AgentId, float>> hunt_damage_ledger;
    // A2.signal credit ledger (audit § 8 follow-up). Mirrors hunt_damage_ledger
    // structurally but indexed by emit_tick (emit event uniqueness key within
    // an episode). Each entry tracks listener dwell time inside the response
    // halo. Settlement happens when current_world_time > emit_time + window:
    // we compute dwell-share per listener, publish CreditAssigned{kind=2,
    // source_id=emit_tick}, and push share*signal_response_share_reward into
    // `pending_signal_share_credit` so the next protagonist loop iter can
    // claim it (avoids needing Agent* lookup mid-settlement). Episode-end
    // settles any remaining entries to prevent dropped credit.
    struct SignalLedgerEntry {
        AgentId emitter_id{0};
        Vec2 emit_pos{};
        SimTimeSeconds emit_time{0.0};
        Tick emit_tick{0};
        std::unordered_map<AgentId, float> response_seconds;
        // require_approach gate: listener position at its FIRST dwell tick,
        // compared against its position at settlement time.
        std::unordered_map<AgentId, Vec2> first_pos;
        bool settled{false};
    };
    std::unordered_map<Tick, SignalLedgerEntry> signal_response_ledger;
    std::unordered_map<AgentId, double> pending_signal_share_credit;
    // A2.Step2 CreditLedger: centralises share computation + payout log for
    // build / hunt / signal credit. Per-evaluatePopulation lifecycle (no
    // explicit clear needed; instance scoped to this function call).
    CreditLedger credit_ledger;
    // A3.S1 CommunicationMetrics: per-channel emit/listener stats with KL-style
    // policy shift between active and silent listener-ticks. Scoped to this
    // evaluatePopulation call; flushed at end. Channel count == signal_layer
    // channels (or 0 if no signal layer at all). Action_dim=2 = (velocity.x,
    // velocity.y) — a minimal observable that reflects whether the listener's
    // post-perception movement direction changed after hearing the signal.
    const std::size_t comm_num_channels = signal_layer != nullptr ? signal_layer->channels() : 0u;
    constexpr std::size_t kCommActionDim = 2u;
    CommunicationMetrics comm_metrics(comm_num_channels, kCommActionDim);
    // A2.Step3 signal 3-role sets (per-episode unique agents).
    std::unordered_set<AgentId> signal_producers;
    std::unordered_set<AgentId> signal_listeners;
    std::unordered_set<AgentId> signal_responders;
    std::vector<AgentId> tick_deaths;
    tick_deaths.reserve(8);
    std::unordered_map<AgentId, float> previous_damage;
    std::unordered_map<AgentId, std::size_t> previous_kills;
    std::unordered_map<AgentId, float> previous_hydration;
    std::unordered_map<AgentId, std::unordered_map<AgentId, Tick>> last_signal_response_tick;
    // Anti-camping dwell accounting (seconds of *paid* proximity dwell per
    // agent this episode). Once an agent hits the cap, further dwell pays 0.
    std::unordered_map<AgentId, float> worksite_dwell_paid_seconds;
    std::unordered_map<AgentId, float> social_dwell_paid_seconds;
    // D-136 audit (approach-tree PBRS): last tick's distance to the nearest
    // available tree per protagonist. Used to pay a dense "got closer"
    // gradient; see params.approach_tree_reward.
    std::unordered_map<AgentId, float> prev_nearest_tree_dist;
    std::unordered_map<AgentId, float> prev_nearest_site_dist;
    std::unordered_map<AgentId, std::uint32_t> repertoire_paid_mask;
    // Audit § 4.4 / 4.2 fix: each (listener, emitter, emit_tick) tuple
    // generates exactly one peer_signal_heard episodic event, so the
    // listener's EpisodicMemoryBank carries a "last heard signal pos"
    // entry that perception dim 18-21 can read back. Without this dedup
    // we would write a fresh episodic event every tick the listener
    // stays in companion radius.
    std::unordered_map<AgentId, std::unordered_map<AgentId, Tick>> last_signal_heard_episodic_tick;
    std::unordered_set<AgentId> alive_last_tick;
    // Stage 1 extension: track the predator-visible state per agent across
    // ticks so we can emit saw_predator on the rising edge (i.e. predator
    // *just* entered view), instead of every tick the predator stays in
    // range. Avoids spamming episodic memory.
    std::unordered_set<AgentId> had_predator_in_view_last_tick;

    std::unordered_map<AgentId, float> bg_previous_damage;
    std::unordered_map<AgentId, std::size_t> bg_previous_kills;
    std::unordered_set<AgentId> bg_alive_last_tick;

    // DEBUG INSTRUMENTATION (audit § 7 - signal_response_events root cause probe)
    std::size_t debug_emit_calls = 0;
    std::size_t debug_subscriber_invokes = 0;
    std::size_t debug_listener_skip_self = 0;
    std::size_t debug_listener_skip_tick_zero = 0;
    std::size_t debug_listener_skip_window = 0;
    std::size_t debug_listener_dense_only = 0;
    std::size_t debug_listener_in_halo = 0;
    std::size_t debug_listener_already_credited = 0;
    float debug_min_dist_to_emitter = std::numeric_limits<float>::infinity();
    // A3.S1 ablation noise rng: subscriber-side perturbation of
    // protagonist-originated emits (controlled emitter is perturbed in
    // emitControlledSignal). Seeded once per evaluatePopulation so runs
    // are reproducible.
    std::mt19937 signal_ablation_rng{
        static_cast<std::mt19937::result_type>(
            static_cast<std::uint64_t>(world.currentTick()) ^
            0x9E3779B97F4A7C15ull)};
    const SignalAblation signal_ablation_mode = route.signal.ablation;
    const float signal_noise_stddev = route.signal.noise_position_stddev;
    auto subscribe_signals = signal_layer != nullptr ? world.eventBus().subscribe(
        events::EventType::AgentEmittedSignal,
        [&](const events::Event& event) {
            const auto& payload = event.payloadAs<events::AgentEmittedSignal>();
            ++debug_subscriber_invokes;
            // A3.S1 ablation::Disabled: drop the emit at the subscriber
            // layer. This catches every emit path (protagonist's
            // EmitSignalCapability + controlled emitter), so no
            // last_signal_emit / signal_response_ledger / metrics row
            // is written. The signal field on the world still gets the
            // value (EmitSignalCapability::apply already wrote it before
            // publishing the event), but with no ledger/listener entry
            // the listener block treats the field as silent.
            if (signal_ablation_mode == SignalAblation::Disabled) {
                return;
            }
            // A3.S1 ablation::OneChannelOnly - force channel to 0 inside
            // last_signal_emit / metrics so the multi-channel listener
            // path collapses to a single channel.
            std::uint8_t effective_channel = (signal_ablation_mode == SignalAblation::OneChannelOnly)
                ? std::uint8_t{0}
                : payload.channel;
            // A3.S1 ablation::Noise (protagonist emits): perturb position
            // before it lands in last_signal_emit / ledger. We do not
            // re-publish the event; the world signal field already
            // reflects the un-perturbed emit (cheap approximation: the
            // perturbation is small relative to halo radius so the
            // field-only listener path stays consistent).
            Vec2 effective_pos = payload.pos;
            if (signal_ablation_mode == SignalAblation::Noise && signal_noise_stddev > 0.0f
                && payload.id != kInvalidAgentId) {
                std::normal_distribution<float> noise(0.0f, signal_noise_stddev);
                effective_pos.x += noise(signal_ablation_rng);
                effective_pos.y += noise(signal_ablation_rng);
            }
            last_signal_emit[payload.id] = SignalEmitInfo{event.timeSeconds(), effective_pos, event.tick(), effective_channel};
            tick_emits.push_back(payload);
            // A2.signal credit ledger: open a new ledger entry for each
            // emit so we can collect listener dwell time and settle later.
            // Key by emit_tick (unique within an episode given dt ~ 0.1s).
            // Same key collision = same emitter same tick = duplicate event
            // (won't happen in normal flow), the second write overwrites.
            auto& entry = signal_response_ledger[event.tick()];
            entry.emitter_id = payload.id;
            entry.emit_pos = effective_pos;
            entry.emit_time = event.timeSeconds();
            entry.emit_tick = event.tick();
            entry.settled = false;
            // A2.Step3 producer set: only actual protagonist emits count
            // (controlled emitter uses kInvalidAgentId, excluded).
            if (payload.id != kInvalidAgentId) {
                signal_producers.insert(payload.id);
            }
            // A3.S1 communication metrics: record per-channel emit. Both
            // controlled emitter (id=kInvalidAgentId) and protagonist
            // emits flow through this event, so this counts the full
            // signal traffic on the channel.
            comm_metrics.recordEmit(static_cast<std::size_t>(effective_channel),
                                    payload.id,
                                    event.timeSeconds());
        }) : 0u;

    auto subscribe_attacked = world.eventBus().subscribe(
        events::EventType::AgentAttacked,
        [&](const events::Event& event) {
            const auto& payload = event.payloadAs<events::AgentAttacked>();
            Vec2 attacker_pos{};
            Vec2 victim_pos{};
            bool attacker_is_predator = false;
            for (auto* actor : agent_layer->agents()) {
                if (actor == nullptr) {
                    continue;
                }
                if (actor->id() == payload.attacker) {
                    attacker_pos = actor->position();
                    const auto archetype_it = bg_archetype_by_id.find(actor->genomeId());
                    attacker_is_predator = archetype_it != bg_archetype_by_id.end()
                        ? isPredatorArchetype(archetype_it->second)
                        : actor->isPredator();
                }
                if (actor->id() == payload.victim) {
                    victim_pos = actor->position();
                }
            }
            tick_attacks.push_back(AttackEventInfo{payload.attacker, payload.victim, payload.damage, attacker_pos, victim_pos, attacker_is_predator});
            hunt_damage_ledger[payload.victim][payload.attacker] += payload.damage;
        });

    // Separate subscriber for hunt credit. The existing subscribe_died below
    // is conditional on resource_layer; this one always runs so the ledger
    // stays accurate even when corpse spawn is disabled.
    auto subscribe_died_for_hunt = world.eventBus().subscribe(
        events::EventType::AgentDied,
        [&](const events::Event& event) {
            const auto& payload = event.payloadAs<events::AgentDied>();
            tick_deaths.push_back(payload.id);
        });

    // Spawn corpse meat at death position when any agent dies.
    // Scavengers/predators/omnivores can then eat it via EatCapability.
    // Corpse energy = 60% of an average forager's initial energy.
    constexpr float kCorpseEnergyDefault = 60.0f;
    auto subscribe_died = (resource_layer != nullptr) ? world.eventBus().subscribe(
        events::EventType::AgentDied,
        [agent_layer, resource_layer, &world](const events::Event& event) {
            const auto& payload = event.payloadAs<events::AgentDied>();
            for (auto* a : agent_layer->agents()) {
                if (a != nullptr && a->id() == payload.id) {
                    resource_layer->addCorpse(a->position(), kCorpseEnergyDefault, world);
                    break;
                }
            }
        }) : 0u;

    auto subscribe_chop_completed = world.eventBus().subscribe(
        events::EventType::ChopCompleted,
        [&](const events::Event& event) {
            tick_chop_completed.push_back(event.payloadAs<events::ChopCompleted>());
        });
    auto subscribe_build_completed = world.eventBus().subscribe(
        events::EventType::BuildCompleted,
        [&](const events::Event& event) {
            tick_build_completed.push_back(event.payloadAs<events::BuildCompleted>());
        });
    auto subscribe_material_deposited = world.eventBus().subscribe(
        events::EventType::WorksiteMaterialDeposited,
        [&](const events::Event& event) {
            tick_deposits.push_back(event.payloadAs<events::WorksiteMaterialDeposited>());
        });
    auto subscribe_object_dropped = world.eventBus().subscribe(
        events::EventType::ObjectDropped,
        [&](const events::Event& event) {
            tick_object_drops.push_back(event.payloadAs<events::ObjectDropped>());
        });
    auto subscribe_object_picked_up = world.eventBus().subscribe(
        events::EventType::ObjectPickedUp,
        [&](const events::Event& event) {
            tick_object_pickups.push_back(event.payloadAs<events::ObjectPickedUp>());
        });

    std::unordered_map<std::uint64_t, std::vector<AgentId>> collective_carriers_by_object;
    std::unordered_set<std::uint64_t> active_collective_objects;
    std::unordered_set<std::uint64_t> cooperative_team_rewarded_objects;
    std::unordered_set<std::uint64_t> cooperative_ready_rewarded_objects;
    std::unordered_map<std::uint64_t, std::pair<std::size_t, float>> cooperative_best_worksite_distance;
    struct CooperativeJourney {
        std::size_t site_id{0};
        float initial_distance{0.0f};
        float last_distance{0.0f};
    };
    std::unordered_map<std::uint64_t, CooperativeJourney> cooperative_journeys;
    struct CooperativeMotionState {
        std::size_t site_id{0};
        Vec2 position{};
    };
    std::unordered_map<std::uint64_t, CooperativeMotionState> cooperative_motion_states;
    const auto finish_cooperative_journey = [&](std::uint64_t object_id) {
        const auto it = cooperative_journeys.find(object_id);
        if (it == cooperative_journeys.end()) return;
        behavior.cooperative_net_progress_distance += it->second.initial_distance - it->second.last_distance;
        ++behavior.cooperative_net_progress_teams;
        cooperative_journeys.erase(it);
        cooperative_motion_states.erase(object_id);
    };

    const SimTimeSeconds effective_substep_dt = std::max<SimTimeSeconds>(1.0e-3, params.substep_dt);
    SimTimeSeconds elapsed_seconds = 0.0;
    while (elapsed_seconds + 1.0e-9 < params.episode_duration_seconds) {
        if (stop_requested.load()) {
            break;
        }

        const SimTimeSeconds remaining_seconds = params.episode_duration_seconds - elapsed_seconds;
        const SimTimeSeconds dt_seconds = std::min(effective_substep_dt, remaining_seconds);
        const float dt = static_cast<float>(dt_seconds);
        tick_emits.clear();
        tick_attacks.clear();
        tick_chop_completed.clear();
        tick_build_completed.clear();
        tick_deposits.clear();
        tick_object_drops.clear();
        tick_object_pickups.clear();
        tick_deaths.clear();
        while (controlled_signal_emitter && elapsed_seconds + 1.0e-9 >= next_controlled_signal_emit_seconds) {
            emitControlledSignal(world, *signal_layer, route, controlled_emitter_pos, resource_layer, controlled_emitter_rng);
            ++debug_emit_calls;  // DEBUG (audit § 7)
            // Long silent gap (configured via controlled_emitter_period_seconds,
            // default 30s) forces listeners to remember the emitter's last
            // known position via SpatialMemory / EpisodicMemory: SignalPerception
            // (radius 16) only senses the field briefly after each pulse, so
            // without memory the agent loses its heading mid-silence.
            next_controlled_signal_emit_seconds += controlled_emitter_period_seconds;
        }
        {
            TrainingProfiler::Scope world_scope(TrainingProfiler::Phase::kWorldTick);
            world.tick(dt);
        }
        if (!tick_object_pickups.empty() && worksite_layer != nullptr) {
            for (const auto& pickup : tick_object_pickups) {
                if (pickup.object_type == 255
                    || !worksite_layer->buildingAt(pickup.pos, BuildingType::Storage).has_value()) {
                    continue;
                }
                ++behavior.storage_retrievals_total;
                if (pickup.object_type == static_cast<std::uint8_t>(ObjectType::Stone)) {
                    ++behavior.storage_retrievals_stone;
                } else if (pickup.object_type == static_cast<std::uint8_t>(ObjectType::Stick)) {
                    ++behavior.storage_retrievals_stick;
                }
                if (worksite_layer->wasObjectDepositedToStorage(pickup.object_id)) {
                    storage_sourced_object_ids.insert(pickup.object_id);
                }
            }
        }
        if (world.currentTick() % 20 == 0) {
            const Vec2 world_size = world.size();
            for (const auto* agent : agent_layer->agents()) {
                if (agent == nullptr || !agent->alive()) continue;
                const std::size_t tag = agent->archetypeTag();
                if (tag >= behavior.species_spatial.size()) continue;
                auto& spatial = behavior.species_spatial[tag];
                const double x = static_cast<double>(agent->position().x);
                const double y = static_cast<double>(agent->position().y);
                spatial.sum_x += x;
                spatial.sum_y += y;
                spatial.sum_x2 += x * x;
                spatial.sum_y2 += y * y;
                ++spatial.samples;
                const int cell_x = std::clamp(static_cast<int>((x / world_size.x) * 5.0), 0, 4);
                const int cell_y = std::clamp(static_cast<int>((y / world_size.y) * 5.0), 0, 4);
                ++spatial.grid5x5[static_cast<std::size_t>(cell_y * 5 + cell_x)];
            }
        }
        elapsed_seconds += dt_seconds;
        bool any_alive = false;

        std::size_t completed_this_tick = 0;
        if (worksite_layer != nullptr) {
            const auto current_completed = worksite_layer->completedSiteCount();
            if (current_completed > worksite_completion_running) {
                completed_this_tick = current_completed - worksite_completion_running;
                worksite_completion_running = current_completed;
                behavior.worksite_completion_events += completed_this_tick;
                // L2.7 v13 HRL sub-reward: BuildWorksite (GoalType=6).
                // The completion is a team event (multiple protagonists
                // contributed deposits), so reward all alive protagonists
                // who are within 28m of any completed worksite this tick.
                // Background NEAT species don't have GoalMemory, so we
                // skip them; protagonists are filtered by genome id.
                for (auto* agent : agent_layer->agents()) {
                    if (agent == nullptr || !agent->alive()) continue;
                    if (!protagonist_ids.contains(agent->genomeId())) continue;
                    auto* concrete = dynamic_cast<Agent*>(agent);
                    if (concrete == nullptr) continue;
                    bool near_any_site = false;
                    for (const auto& site : worksite_layer->sites()) {
                        if (!site.completed) continue;
                        if (Vec2::distanceSquared(concrete->position(), site.position) <= 28.0f * 28.0f) {
                            near_any_site = true;
                            break;
                        }
                    }
                    if (near_any_site) {
                        concrete->noteGoalCompletion(6, static_cast<int>(completed_this_tick));
                    }
                }
            }
        }

        std::vector<Agent*> alive_protagonists;
        alive_protagonists.reserve(population.size());
        for (auto* agent : agent_layer->agents()) {
            if (agent == nullptr || !protagonist_ids.contains(agent->genomeId())) {
                continue;
            }
            auto* concrete = dynamic_cast<Agent*>(agent);
            if (concrete != nullptr && concrete->alive()) {
                alive_protagonists.push_back(concrete);
            }
        }

        for (auto* agent : agent_layer->agents()) {
            if (agent == nullptr || !protagonist_ids.contains(agent->genomeId())) {
                continue;
            }
            auto* concrete = dynamic_cast<Agent*>(agent);
            if (concrete == nullptr) {
                continue;
            }

            double reward = 0.0;
            auto add_reward_component = [&](double amount, double& component) {
                reward += amount;
                component += amount;
            };
            // A2.signal credit ledger: claim any deferred signal-share credit
            // from prior ticks' settlements. Settlement happens in the
            // post-protagonist-loop block below, but the share_reward applies
            // to this listener on whichever tick it next runs alive. Cleared
            // after claim so a single settle pays out exactly once.
            if (auto pend_it = pending_signal_share_credit.find(agent->id());
                pend_it != pending_signal_share_credit.end()) {
                add_reward_component(pend_it->second, behavior.reward_communication_sum);
                pending_signal_share_credit.erase(pend_it);
            }
            const bool alive_now = concrete->alive();
            // L2.2 v2: outcome_weight scales the legacy v9 reward
            // components down when drive_weight > 0 takes over as the
            // primary signal. When drive_weight = 0 (default), this is
            // a no-op pass-through (outcome_weight default = 1.0).
            const double outcome_w = params.outcome_weight;
            if (alive_now) {
                any_alive = true;
                // D-136 audit: dense survival baseline lowered 0.01 -> 0.004.
                // At 0.01 a do-nothing survivor banked ~7.2 fitness per 720s
                // episode, dwarfing the marginal fitness of chop/build/craft
                // chains and letting "lazy survivor" genomes dominate NEAT
                // selection. 0.004 keeps survival mattering (~2.9/episode)
                // while letting mechanism completions differentiate genomes.
                add_reward_component(outcome_w * params.survival_weight * 0.004 * static_cast<double>(dt_seconds), behavior.reward_survival_sum);
                add_reward_component(outcome_w * params.food_weight * evaluateFoodReward(*concrete, world), behavior.reward_food_sum);
                // L2.6 v12: NEAT-style intrinsic motivation (Cuccu &
                // Schmidhuber 2011, "Intrinsically Motivated NeuroEvolution").
                // Decoupled from outcome_w on purpose - novelty is what
                // drives the network OUT of the lazy-agent local optimum
                // when sparse outcome rewards (worksite/craft) are too
                // weak to overcome drive penalty. v10/v11 had it
                // multiplied by outcome_w which silently zeroed it.
                add_reward_component(params.intrinsic_weight * evaluateIntrinsicReward(*concrete), behavior.reward_intrinsic_sum);
                // D-136 audit (approach-tree PBRS): pay for net progress
                // toward the nearest available tree. Only positive deltas
                // pay (walking away just resets the baseline), and the
                // per-tick payment is bounded by agent speed * dt, so the
                // episode total is bounded by total distance walked toward
                // trees - it cannot be farmed by oscillating.
                if (params.approach_tree_reward > 0.0f && tree_layer != nullptr) {
                    if (const auto nearest = tree_layer->nearestTree(concrete->position());
                        nearest.has_value() && nearest->available) {
                        const float cur_dist = Vec2::distance(concrete->position(), nearest->position);
                        auto [dist_it, inserted] = prev_nearest_tree_dist.try_emplace(agent->id(), cur_dist);
                        if (!inserted) {
                            const float closer_by = dist_it->second - cur_dist;
                            if (closer_by > 0.0f) {
                                add_reward_component(static_cast<double>(params.approach_tree_reward) * static_cast<double>(closer_by), behavior.reward_approach_sum);
                            }
                            dist_it->second = cur_dist;
                        }
                    }
                }
                // D-136 audit round 2: carry-to-worksite gradient (see
                // params.approach_worksite_reward). Only while carrying, so
                // dropping the object resets nothing exploitable - the
                // baseline entry is erased when not carrying.
                if (params.approach_worksite_reward > 0.0f && worksite_layer != nullptr) {
                    if (!concrete->isCarrying()) {
                        prev_nearest_site_dist.erase(agent->id());
                    } else {
                        float best = -1.0f;
                        for (const auto& site : worksite_layer->sites()) {
                            if (!site.active || site.completed) {
                                continue;
                            }
                            const float d = Vec2::distance(concrete->position(), site.position);
                            if (best < 0.0f || d < best) {
                                best = d;
                            }
                        }
                        if (best >= 0.0f) {
                            auto [site_it, site_inserted] = prev_nearest_site_dist.try_emplace(agent->id(), best);
                            if (!site_inserted) {
                                const float closer_by = site_it->second - best;
                                if (closer_by > 0.0f) {
                                    add_reward_component(static_cast<double>(params.approach_worksite_reward) * static_cast<double>(closer_by), behavior.reward_approach_sum);
                                }
                                site_it->second = best;
                            }
                        }
                    }
                }
                // L2.7 v13: Hierarchical RL sub-rewards. Each goal-type
                // completion event in this tick contributes a dense
                // reward independent of outcome_weight, breaking the
                // long chop->carry->deposit->build chain into 4 short
                // sub-tasks each with its own learning signal.
                for (std::size_t g = 0; g < params.goal_completion_rewards.size(); ++g) {
                    const float w = params.goal_completion_rewards[g];
                    if (w == 0.0f) continue;
                    const int n = concrete->goalCompletionThisTick(static_cast<int>(g));
                    if (n > 0) {
                        add_reward_component(static_cast<double>(w) * static_cast<double>(n), behavior.reward_goal_completion_sum);
                    }
                }
                // D-136 audit round 3: repertoire breadth bonus (see
                // params.repertoire_bonus). Pays once per distinct goal type
                // per episode, on its first completion.
                if (params.repertoire_bonus > 0.0f) {
                    auto& paid = repertoire_paid_mask[agent->id()];
                    for (std::size_t g = 0; g < params.goal_completion_rewards.size(); ++g) {
                        const std::uint32_t bit = 1u << g;
                        if ((paid & bit) == 0u
                            && concrete->goalCompletionThisTick(static_cast<int>(g)) > 0) {
                            paid |= bit;
                            add_reward_component(static_cast<double>(params.repertoire_bonus), behavior.reward_goal_completion_sum);
                        }
                    }
                }
                alive_last_tick.insert(agent->id());

                // L2.2 v2: thirst drive sync from SurvivalStatusLayer.
                // Done before the drive_weight penalty so the penalty
                // reflects the up-to-date thirst.
                if (params.drive_thirst_from_hydration && survival_layer != nullptr) {
                    const float hydr = survival_layer->hydrationRatio(agent->id());
                    concrete->driveState().thirst = std::clamp(1.0f - hydr, 0.0f, 1.0f);
                }
                // L2.2 v2: drive-delta reward.
                if (params.drive_weight != 0.0) {
                    add_reward_component(params.drive_weight
                              * static_cast<double>(concrete->driveSetpointPenalty())
                              * static_cast<double>(dt_seconds), behavior.reward_drive_sum);
                }
            } else if (alive_last_tick.contains(agent->id())) {
                add_reward_component(-outcome_w * params.combat_weight * static_cast<double>(params.combat_death_penalty), behavior.reward_combat_sum);
                alive_last_tick.erase(agent->id());
            }

            const float current_damage = concrete->damageDealt();
            const auto current_kills = concrete->kills();
            const float damage_delta = current_damage - previous_damage[agent->id()];
            const std::size_t previous_kill_count = previous_kills[agent->id()];
            const std::size_t kill_delta = current_kills >= previous_kill_count
                ? current_kills - previous_kill_count
                : 0;
            previous_damage[agent->id()] = current_damage;
            previous_kills[agent->id()] = current_kills;
            add_reward_component(outcome_w * params.combat_weight * static_cast<double>(std::max(0.0f, damage_delta) * params.combat_attack_reward), behavior.reward_combat_sum);
            add_reward_component(outcome_w * params.combat_weight * static_cast<double>(kill_delta) * params.combat_kill_bonus, behavior.reward_combat_sum);

            if (alive_now) {
                // Memory V2: Record sensory sightings & episodic events to brain banks
                auto* brain = dynamic_cast<ProtagonistBrain*>(&concrete->brain());
                if (brain != nullptr) {
                    const auto agent_pos = concrete->position();
                    const auto current_world_tick = world.currentTick();
                    const auto current_world_time = world.currentTimeSeconds();
                    const float hydration_ratio = survival_layer != nullptr ? survival_layer->hydrationRatio(agent->id()) : 1.0f;
                    const float health_ratio = survival_layer != nullptr ? survival_layer->healthRatio(agent->id()) : 1.0f;
                    const auto dnc = brain->dncSummary();
                    behavior.dnc_usage_mean_sum += static_cast<double>(dnc.usage_mean);
                    behavior.dnc_write_peak_sum += static_cast<double>(dnc.write_peak);
                    behavior.dnc_read_peak_sum += static_cast<double>(dnc.read_peak);
                    behavior.dnc_precedence_peak_sum += static_cast<double>(dnc.precedence_peak);
                    behavior.dnc_samples += 1;
                    bool predator_nearby = false;
                    bool worksite_nearby = false;
                    bool fire_nearby = false;
                    auto record_spatial = [&](Vec2 sight_pos,
                                              float water,
                                              float food,
                                              float tree,
                                              float stone,
                                              float stick,
                                              float danger,
                                              float base,
                                              float fire,
                                              float worksite) {
                        if (!params.spatial_memory_writes_enabled) {
                            return;
                        }
                        brain->spatialMemory().recordSighting(sight_pos, water, food, tree, stone, stick, danger, base, fire, worksite);
                    };
                    auto record_episode = [&](Vec2 event_pos, const char* event_type, float salience) {
                        if (!params.episodic_memory_writes_enabled) {
                            return;
                        }
                        brain->episodicMemory().recordEvent(current_world_tick, current_world_time, event_pos, event_type, salience);
                    };
                    auto social_sighting = [&](AgentId peer_id, Vec2 peer_pos, bool is_predator) {
                        if (!params.social_memory_writes_enabled) {
                            return;
                        }
                        brain->socialMemory().recordSighting(peer_id, peer_pos, current_world_tick, current_world_time, is_predator);
                    };
                    auto social_coop = [&](AgentId peer_id, float amount) {
                        if (!params.social_memory_writes_enabled) {
                            return;
                        }
                        brain->socialMemory().rewardCooperation(peer_id, amount);
                    };
                    auto social_comm = [&](AgentId peer_id, float amount) {
                        if (!params.social_memory_writes_enabled) {
                            return;
                        }
                        brain->socialMemory().rewardCommunication(peer_id, amount);
                    };
                    auto social_hostility = [&](AgentId peer_id, float amount) {
                        if (!params.social_memory_writes_enabled) {
                            return;
                        }
                        brain->socialMemory().recordHostility(peer_id, amount);
                    };

                    // 1. Spatial Memory Sightings (Visual radius approx 24.0 - 36.0)
                    if (water_layer != nullptr) {
                        for (const auto& source : water_layer->sources()) {
                            if (Vec2::distanceSquared(agent_pos, source.position) <= 36.0f * 36.0f) {
                                record_spatial(source.position, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
                            }
                        }
                    }
                    if (tree_layer != nullptr) {
                        for (const auto& tree : tree_layer->trees()) {
                            if (tree.available && Vec2::distanceSquared(agent_pos, tree.position) <= 30.0f * 30.0f) {
                                record_spatial(tree.position, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
                            }
                        }
                    }
                    auto* base_layer = world.getLayer<BaseLayer>();
                    if (base_layer != nullptr) {
                        const auto base_center = base_layer->baseCenter();
                        if (Vec2::distanceSquared(agent_pos, base_center) <= 28.0f * 28.0f) {
                            record_spatial(base_center, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
                        }
                    }
                    if (campfire_layer != nullptr) {
                        for (const auto& fire : campfire_layer->fires()) {
                            if (fire.active && Vec2::distanceSquared(agent_pos, fire.position) <= 24.0f * 24.0f) {
                                fire_nearby = true;
                                record_spatial(fire.position, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
                            }
                        }
                    }
                    if (worksite_layer != nullptr) {
                        for (const auto& site : worksite_layer->sites()) {
                            // D-136 audit round 3: a worksite is a large
                            // landmark; the legacy 28m sighting radius made
                            // worksite memory (and thus the BuildWorksite /
                            // GatherStick goals plus the carry-hold guard)
                            // unreachable for agents foraging away from the
                            // base. Radius is configurable for A/B tests.
                            if (site.active && Vec2::distanceSquared(agent_pos, site.position)
                                    <= params.worksite_sighting_radius * params.worksite_sighting_radius) {
                                worksite_nearby = true;
                                record_spatial(site.position, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
                            }
                        }
                    }
                    if (object_layer != nullptr) {
                        for (const auto& obj : object_layer->objects()) {
                            if (!obj.carried && Vec2::distanceSquared(agent_pos, obj.pos) <= 18.0f * 18.0f) {
                                const float is_stone = (obj.type == ObjectType::Stone) ? 1.0f : 0.0f;
                                const float is_stick = (obj.type == ObjectType::Stick) ? 1.0f : 0.0f;
                                record_spatial(obj.pos, 0.0f, 0.0f, 0.0f, is_stone, is_stick, 0.0f, 0.0f, 0.0f, 0.0f);
                            }
                        }
                    }
                    if (resource_layer != nullptr) {
                        for (const auto& res : resource_layer->resources()) {
                            if (res.available && res.amount > 0.0f && Vec2::distanceSquared(agent_pos, res.position) <= 24.0f * 24.0f) {
                                record_spatial(res.position, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
                            }
                        }
                    }
                    for (auto* other : agent_layer->agents()) {
                        if (other == nullptr || other == agent || !other->alive()) {
                            continue;
                        }
                        const auto archetype_it = bg_archetype_by_id.find(other->genomeId());
                        if (archetype_it == bg_archetype_by_id.end()) {
                            if (!other->isPredator()) {
                                continue;
                            }
                        } else if (!isPredatorArchetype(archetype_it->second)) {
                            continue;
                        }
                        if (Vec2::distanceSquared(agent_pos, other->position()) <= 28.0f * 28.0f) {
                            predator_nearby = true;
                            record_spatial(other->position(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
                            social_sighting(other->id(), other->position(), true);
                        }
                    }
                    for (const auto& attack : tick_attacks) {
                        if (attack.victim != agent->id()) {
                            continue;
                        }
                        social_sighting(attack.attacker, attack.attacker_pos, attack.attacker_is_predator);
                        social_hostility(attack.attacker, attack.damage);
                    }

                    if (params.goal_manager_enabled) {
                        // Stage 3 / P7: hierarchical-ish goal manager. We
                        // still keep the rule-based switching (true
                        // Manager/Worker brain heads are Phase B), but the
                        // rule set now covers a richer chain so the brain
                        // sees a goal_index distribution closer to the full
                        // 13-class GoalType set. Higher-priority rules
                        // short-circuit lower ones.
                        const auto goal_state = brain->goalMemory().state();
                        const Vec2 remembered_worksite_target = brain->spatialMemory().findNearestWorksite(agent_pos, 0.15f);
                        const bool remembered_worksite = remembered_worksite_target.x != 0.0f
                                                     || remembered_worksite_target.y != 0.0f;

                        // Inspect nearest active worksite material needs so the
                        // manager can pick GatherStick / GatherStone / ChopTree
                        // when supplies are short instead of always BuildWorksite.
                        bool site_needs_sticks = false;
                        bool site_needs_stones = false;
                        if (worksite_layer != nullptr) {
                            for (const auto& site : worksite_layer->sites()) {
                                if (!site.active || site.completed) continue;
                                if (Vec2::distanceSquared(agent_pos, site.position)
                                        > params.worksite_sighting_radius * params.worksite_sighting_radius) continue;
                                if (site.stored_sticks < site.required_sticks) site_needs_sticks = true;
                                if (site.stored_stones < site.required_stones) site_needs_stones = true;
                            }
                        }
                        // Recent peer signal nearby -> chance to switch into
                        // RespondSignal so listeners actually act on heard
                        // signals. We look at the persistent last_signal_emit
                        // map (kept across ticks) and accept any emit that
                        // fired within signal_co_attendance_window_seconds.
                        // tick_emits alone is too sparse: with a 30s pulse
                        // interval and a 6s GoalManager refresh, listeners
                        // would almost never catch the emit on the right tick.
                        bool peer_signal_nearby = false;
                        const SimTimeSeconds peer_now_time = world.currentTimeSeconds();
                        const float companion_r2 = params.signal_emit_companion_radius * params.signal_emit_companion_radius;
                        for (const auto& [emitter_id, emit] : last_signal_emit) {
                            if (emitter_id == agent->id()) continue;
                            // Audit § 7 fix: removed the `emit.tick == 0` skip
                            // because controlled emitter's first pulse fires at
                            // elapsed=0 with world.currentTick()=0 — the very
                            // emit we want listeners to react to. The map only
                            // contains entries the subscribe handler wrote, so
                            // any entry already corresponds to a real emit.
                            if (peer_now_time <= emit.time_seconds) continue;
                            if (peer_now_time - emit.time_seconds > params.signal_co_attendance_window_seconds) continue;
                            if (Vec2::distanceSquared(agent_pos, emit.position) <= companion_r2) {
                                peer_signal_nearby = true;
                                break;
                            }
                        }

                        const GoalDecisionContext goal_context{
                            .goal_state = goal_state,
                            .health_ratio = health_ratio,
                            .hydration_ratio = hydration_ratio,
                            .energy = concrete->energy(),
                            .predator_nearby = predator_nearby,
                            .predator_warn_enabled = route.protagonist.predator_warn_enabled,
                            .alive_protagonists = alive_protagonists.size(),
                            .peer_signal_nearby = peer_signal_nearby,
                            .fire_nearby = fire_nearby,
                            .worksite_nearby = worksite_nearby,
                            .remembered_worksite = remembered_worksite,
                            .carrying = concrete->isCarrying(),
                            .site_needs_sticks = site_needs_sticks,
                            .site_needs_stones = site_needs_stones,
                        };
                        const auto goal_decision = decideRuleBasedGoal(goal_context);
                        if (goal_decision.action == GoalDecisionAction::SetGoal) {
                            brain->goalMemory().setGoal(goal_decision.goal, goal_decision.commitment);
                        }
                    }

                    // 2. Episodic Memory Key Events
                    if (concrete->foodEatenThisTick() > 0.0f) {
                        record_episode(agent_pos, "ate_food", 0.5f);
                    }
                    // saw_predator: rising edge only (no spam while the predator
                    // stays in view). High salience because predators are the
                    // single biggest threat - we want the brain to remember
                    // the location strongly. We do not have the actual predator
                    // position here without re-walking the agent list, but
                    // record_spatial above already wrote the danger cell at
                    // the predator's position; for episodic we use the
                    // protagonist's own position as the "where I noticed it"
                    // anchor (which is what the brain actually had access to).
                    {
                        const bool seen_now = predator_nearby;
                        const bool seen_last = had_predator_in_view_last_tick.contains(agent->id());
                        if (seen_now && !seen_last) {
                            record_episode(agent_pos, "saw_predator", 0.85f);
                        }
                        if (seen_now) {
                            had_predator_in_view_last_tick.insert(agent->id());
                        } else {
                            had_predator_in_view_last_tick.erase(agent->id());
                        }
                    }
                    // drank_water: detect a noticeable hydration jump tick-over-tick.
                    // SurvivalStatusLayer raises hydration when an agent uses
                    // DrinkWaterCapability inside a water source's drink radius;
                    // there is no dedicated event for it, so we infer from the
                    // delta. Threshold 0.02 of max hydration filters routine
                    // metabolism noise. Salience 0.55 puts it slightly above
                    // ate_food because water is far scarcer.
                    {
                        const auto prev_hydr_it = previous_hydration.find(agent->id());
                        if (prev_hydr_it != previous_hydration.end()
                            && hydration_ratio > prev_hydr_it->second + 0.02f) {
                            record_episode(agent_pos, "drank_water", 0.55f);
                            ++behavior.drank_water_events;
                        }
                        previous_hydration[agent->id()] = hydration_ratio;
                    }
                    if (kill_delta > 0) {
                        record_episode(agent_pos, "killed_prey", 0.9f);
                    }
                    if (completed_this_tick > 0 && worksite_nearby) {
                        record_episode(agent_pos, "completed_worksite", 1.0f);
                    }
                    for (const auto& attack : tick_attacks) {
                        if (attack.attacker == agent->id()) {
                            record_episode(attack.victim_pos, "attacked_enemy", std::clamp(attack.damage, 0.2f, 1.0f));
                        }
                        if (attack.victim == agent->id()) {
                            record_episode(attack.attacker_pos, "was_attacked", std::clamp(attack.damage, 0.2f, 1.0f));
                        }
                    }
                    // CT-2/CT-3 structured action episodes. The salience model:
                    // - chopped_tree: salience scales with session duration so a
                    //   long, hard chop is more memorable than a quick one.
                    // - built_worksite: top contributors get higher salience.
                    // - deposited_material: low salience but still useful for
                    //   reconstructing logistics chains in episodic queries.
                    // - signal_emitted: low salience; co-attendance reward path
                    //   already exercises social memory separately.
                    for (const auto& chop : tick_chop_completed) {
                        if (chop.chopper != agent->id()) continue;
                        const float salience = std::clamp(0.4f + 0.1f * static_cast<float>(chop.duration_seconds), 0.4f, 1.0f);
                        record_episode(chop.tree_pos, "chopped_tree", salience);
                    }
                    for (const auto& build : tick_build_completed) {
                        bool participated = false;
                        std::size_t rank = 0;
                        for (std::size_t i = 0; i < build.contributors.size(); ++i) {
                            if (build.contributors[i] == agent->id()) {
                                participated = true;
                                rank = i;
                                break;
                            }
                        }
                        if (!participated) continue;
                        // Top contributor: 1.0; falls off ~10% per rank.
                        const float salience = std::clamp(1.0f - 0.10f * static_cast<float>(rank), 0.30f, 1.0f);
                        record_episode(build.site_pos, "built_worksite", salience);
                    }
                    if (params.object_drop_penalty > 0.0f) {
                        for (const auto& drop : tick_object_drops) {
                            if (drop.id != agent->id()) continue;
                            add_reward_component(-static_cast<double>(params.object_drop_penalty),
                                                 behavior.reward_construction_sum);
                        }
                    }
                    for (const auto& deposit : tick_deposits) {
                        const auto team_it = collective_carriers_by_object.find(deposit.object_id);
                        const std::vector<AgentId>* team_members = &deposit.carrier_ids;
                        if (team_members->empty() && team_it != collective_carriers_by_object.end()) {
                            team_members = &team_it->second;
                        }
                        const bool team_member = std::find(team_members->begin(), team_members->end(), agent->id()) != team_members->end();
                        const bool is_depositor = deposit.depositor == agent->id();
                        if (!is_depositor && !team_member) continue;
                        const bool cooperative_deposit = team_members->size() > 1;
                        if (is_depositor && cooperative_deposit && deposit.required_for_active_site) {
                            ++behavior.cooperative_worksite_deliveries_total;
                            behavior.cooperative_delivery_participations_total += team_members->size();
                        }
                        const char* kind = deposit.material_type == static_cast<std::uint8_t>(ObjectType::Stone)
                            ? "deposited_stone"
                            : "deposited_stick";
                        record_episode(agent_pos, kind, 0.30f);
                        if (deposit.required_for_active_site) {
                            if (out_worksite_materials != nullptr) {
                                ++(*out_worksite_materials)[agent->genomeId()];
                            }
                            if (is_depositor) {
                                ++behavior.worksite_material_deposits_total;
                                if (deposit.material_type == static_cast<std::uint8_t>(ObjectType::Stone)) {
                                    ++behavior.worksite_material_deposits_stone;
                                } else {
                                    ++behavior.worksite_material_deposits_stick;
                                }
                            }
                            if (is_depositor
                                && deposit.object_id != 0
                                && storage_sourced_object_ids.erase(deposit.object_id) > 0) {
                                ++behavior.storage_forwarded_deposits_total;
                                if (deposit.material_type == static_cast<std::uint8_t>(ObjectType::Stone)) {
                                    ++behavior.storage_forwarded_deposits_stone;
                                } else {
                                    ++behavior.storage_forwarded_deposits_stick;
                                }
                                if (params.storage_forward_reward > 0.0f) {
                                    add_reward_component(params.cooperation_weight
                                            * static_cast<double>(params.storage_forward_reward), behavior.reward_construction_sum);
                                }
                            }
                        }
                        // L5 #8: pay storage_deposit_reward if this
                        // deposit landed in a completed Storage building.
                        // worksite_layer->sites() iteration is small (<8
                        // sites typical) so the per-deposit lookup is
                        // cheap. Off by default (reward=0) so existing
                        // training distributions are unaffected.
                        if (worksite_layer != nullptr) {
                            for (const auto& site : worksite_layer->sites()) {
                                if (site.id != deposit.worksite_id) continue;
                                if (params.worksite_material_deposit_reward > 0.0f
                                    && deposit.required_for_active_site) {
                                    add_reward_component(params.cooperation_weight
                                            * static_cast<double>(params.worksite_material_deposit_reward), behavior.reward_construction_sum);
                                }
                                if (!deposit.required_for_active_site
                                    && site.completed
                                    && site.building_type == BuildingType::Storage) {
                                    if (is_depositor) {
                                        ++behavior.storage_material_deposits_total;
                                        if (deposit.material_type == static_cast<std::uint8_t>(ObjectType::Stone)) {
                                            ++behavior.storage_material_deposits_stone;
                                        } else {
                                            ++behavior.storage_material_deposits_stick;
                                        }
                                    }
                                }
                                if (params.storage_deposit_reward > 0.0f
                                    && !deposit.required_for_active_site
                                    && deposit.net_new_storage_deposit
                                    && site.completed
                                    && site.building_type == BuildingType::Storage) {
                                    add_reward_component(params.cooperation_weight
                                            * static_cast<double>(params.storage_deposit_reward), behavior.reward_construction_sum);
                                }
                                break;
                            }
                        }
                    }
                    // Signal emission as low-salience episodic marker (so memory
                    // can recall "where did I last try to shout?").
                    for (const auto& emit : tick_emits) {
                        if (emit.id != agent->id()) continue;
                        record_episode(emit.pos, "signal_emitted", 0.20f);
                        break;
                    }

                    // Audit § 4.4 fix: listener-side peer_signal_heard
                    // episodic write. For each peer emit currently within
                    // companion_radius and within the response window, write
                    // one episodic event so EpisodicMemoryBank carries the
                    // signal source position. Perception dim 18-21 reads
                    // this back, giving the controller a memory-driven
                    // gradient toward the emitter instead of relying on
                    // GoalManager priority or instantaneous SignalLayer
                    // queries. Salience scales with proximity so a nearby
                    // signal source is more memorable than a distant one.
                    // Dedup by (listener, emitter, emit_tick): one episodic
                    // event per emit, not per tick of in-range exposure.
                    // A3.S1 ablation::ListenerBlind: skip the episodic write
                    // so dim 18-21 stays empty when listening is disabled.
                    if (signal_ablation_mode != SignalAblation::ListenerBlind) {
                        const float heard_radius = params.signal_emit_companion_radius;
                        const float heard_radius_sq = heard_radius * heard_radius;
                        const SimTimeSeconds heard_window = params.signal_co_attendance_window_seconds;
                        for (const auto& [emitter_id, emit] : last_signal_emit) {
                            if (emitter_id == agent->id()) continue;
                            // Audit § 7 fix: dropped emit.tick==0 sentinel skip;
                            // the map entry alone proves a real emit happened.
                            if (current_world_time <= emit.time_seconds
                                || current_world_time - emit.time_seconds > heard_window) {
                                continue;
                            }
                            const float dist_sq = Vec2::distanceSquared(agent_pos, emit.position);
                            if (dist_sq > heard_radius_sq) continue;

                            auto& last_heard_tick = last_signal_heard_episodic_tick[agent->id()][emitter_id];
                            if (last_heard_tick == emit.tick) continue;
                            last_heard_tick = emit.tick;

                            const float dist = std::sqrt(dist_sq);
                            const float salience = std::clamp(
                                1.0f - dist / std::max(heard_radius, 1.0f),
                                0.10f,
                                1.0f);
                            record_episode(emit.position, "peer_signal_heard", salience);
                        }
                    }

                    // 3. Social Sightings (Record other living companions and predators)
                    for (const auto* peer : alive_protagonists) {
                        if (peer != nullptr && peer != concrete) {
                            const float peer_dist_sq = Vec2::distanceSquared(agent_pos, peer->position());
                            if (peer_dist_sq <= 24.0f * 24.0f) {
                                social_sighting(peer->id(), peer->position(), false);
                                if (peer_dist_sq <= params.social_proximity_radius * params.social_proximity_radius) {
                                    social_coop(peer->id(), 0.01f * dt);
                                }
                                if (worksite_nearby && peer_dist_sq <= params.social_proximity_radius * params.social_proximity_radius) {
                                    social_coop(peer->id(), 0.02f * dt);
                                }
                            }
                        }
                    }

                    // 4. Goal Commitment Reinforce on actions
                    if (params.goal_manager_enabled) {
                        if (concrete->foodEatenThisTick() > 0.0f && brain->goalMemory().currentGoal() == GoalType::FindFood) {
                            brain->goalMemory().reinforceCommitment(0.35f);
                            brain->goalMemory().progress(0.40f);
                        }
                        if (brain->goalMemory().currentGoal() == GoalType::FindWater && hydration_ratio >= 0.90f) {
                            brain->goalMemory().reinforceCommitment(0.20f);
                            brain->goalMemory().progress(0.35f);
                        }
                        if (worksite_nearby && concrete->isCarrying() && brain->goalMemory().currentGoal() == GoalType::BuildWorksite) {
                            brain->goalMemory().reinforceCommitment(0.08f);
                            brain->goalMemory().progress(0.05f);
                        }
                        if (completed_this_tick > 0 && brain->goalMemory().currentGoal() == GoalType::BuildWorksite) {
                            brain->goalMemory().reinforceCommitment(0.45f);
                            brain->goalMemory().progress(0.65f);
                        }
                    }

                    // signal_response_events: measures *physical proximity*
                    // to a recent emit, decoupled from the GoalManager. The
                    // old metric wrapped this in (currentGoal==RespondSignal),
                    // but GoalManager's rule-based priority almost always
                    // demoted RespondSignal under carrying / site_needs /
                    // hydration, so the metric effectively tested GoalManager
                    // priority instead of agent ability. Now the metric and
                    // the listener-side reward use the same condition
                    // (distance + window), so what gets rewarded in training
                    // is exactly what gets measured in eval.
                    //
                    // Audit § 4.4 chicken-and-egg break. We now pay out two
                    // listener rewards in this block:
                    //
                    // 1. Dense distance gradient (signal_response_dense_reward):
                    //    For every peer emit within companion_radius and the
                    //    response window, the listener accrues `weight *
                    //    (1 - dist/companion_radius) * dt` per tick. This
                    //    rewards walking toward the emitter even before the
                    //    listener enters the response halo. Without it, the
                    //    only reward was the binary halo entry, which was
                    //    unreachable because the controller had no learned
                    //    gradient. The dense channel + the new
                    //    peer_signal_heard episodic readback (perception
                    //    dim 18-21) together give the controller both the
                    //    direction (memory) and the reinforcement (dense
                    //    gradient) needed to learn the heading.
                    //
                    // 2. Halo entry (signal_response_reward): unchanged,
                    //    once per (listener, emitter, emit_tick).
                    if (signal_ablation_mode != SignalAblation::ListenerBlind) {
                        const SimTimeSeconds now_time = world.currentTimeSeconds();
                        const float halo_r2 = params.signal_co_attendance_radius
                                            * params.signal_co_attendance_radius;
                        const float dense_radius = std::max(params.signal_emit_companion_radius, 1.0f);
                        const float dense_radius_sq = dense_radius * dense_radius;
                        bool halo_credited_this_tick = false;
                        // A3.S1: build channel_active_mask for this listener-tick.
                        // Bit c set <=> at least one peer emit on channel c is
                        // currently within dense_radius of this listener.
                        std::uint32_t channel_active_mask = 0u;
                        for (const auto& [emitter_id, emit] : last_signal_emit) {
                            if (emitter_id == agent->id()) {
                                ++debug_listener_skip_self;  // DEBUG (audit § 7)
                                continue;
                            }
                            // Audit § 7 fix: dropped emit.tick==0 sentinel skip;
                            // the map entry alone proves a real emit happened.
                            if (now_time <= emit.time_seconds
                                || now_time - emit.time_seconds > params.signal_co_attendance_window_seconds) {
                                ++debug_listener_skip_window;  // DEBUG (audit § 7)
                                continue;
                            }
                            const float dist_sq = Vec2::distanceSquared(agent_pos, emit.position);
                            const float dist = std::sqrt(dist_sq);
                            if (dist < debug_min_dist_to_emitter) {  // DEBUG (audit § 7)
                                debug_min_dist_to_emitter = dist;
                            }

                            // A2.Step3 listener set: protagonist heard signal
                            // (within companion radius and window).
                            if (dist_sq <= dense_radius_sq) {
                                signal_listeners.insert(agent->id());
                                // A3.S1: mark this channel as active for the
                                // policy-shift accumulator. Cap at 32 channels
                                // (matches std::uint32_t mask width).
                                if (emit.channel < 32u) {
                                    channel_active_mask |= (1u << emit.channel);
                                }
                            }
                            if (params.signal_response_dense_reward != 0.0f
                                && dist_sq <= dense_radius_sq) {
                                const float strength = std::clamp(1.0f - dist / dense_radius, 0.0f, 1.0f);
                                add_reward_component(params.communication_weight
                                        * static_cast<double>(params.signal_response_dense_reward)
                                        * static_cast<double>(strength)
                                        * static_cast<double>(dt_seconds), behavior.reward_communication_sum);
                            }

                            if (dist_sq > halo_r2) {
                                ++debug_listener_dense_only;  // DEBUG (audit § 7)
                                continue;
                            }
                            // A2.Step3 responder set: protagonist entered the
                            // response halo (subset of listeners).
                            signal_responders.insert(agent->id());
                            // A2.signal credit ledger: listener is inside the
                            // halo this tick, accumulate dwell time for the
                            // share calculation at settlement. We accumulate
                            // even after `halo_credited_this_tick` triggers,
                            // because dwell-share is per (emitter, emit_tick)
                            // not per (listener, tick). Look up the ledger
                            // entry by emit.tick; if absent (would only happen
                            // if the subscribe handler never wrote it, which
                            // shouldn't occur), skip silently.
                            if (auto ledger_it = signal_response_ledger.find(emit.tick);
                                ledger_it != signal_response_ledger.end() && !ledger_it->second.settled) {
                                auto& lentry = ledger_it->second;
                                if (lentry.response_seconds[agent->id()] == 0.0f) {
                                    lentry.first_pos[agent->id()] = agent_pos;
                                }
                                lentry.response_seconds[agent->id()] += static_cast<float>(dt_seconds);
                            }
                            if (halo_credited_this_tick) {
                                continue;
                            }

                            auto& last_response_tick = last_signal_response_tick[agent->id()][emitter_id];
                            if (last_response_tick == emit.tick) {
                                ++debug_listener_already_credited;  // DEBUG (audit § 7)
                                continue;
                            }
                            last_response_tick = emit.tick;
                            ++behavior.signal_response_events;
                            ++debug_listener_in_halo;  // DEBUG (audit § 7)
                            if (params.signal_response_reward != 0.0f) {
                                add_reward_component(params.communication_weight * static_cast<double>(params.signal_response_reward), behavior.reward_communication_sum);
                            }
                            halo_credited_this_tick = true;
                        }
                        // A3.S1: per-listener-tick recordListenerAction. action
                        // vector = (velocity.x, velocity.y) — kCommActionDim=2.
                        // The metric internally sums into active_ticks or
                        // silent_ticks per channel based on mask bits, and
                        // tracks (listener_id, action_vec) for response_events
                        // / latency-from-last-emit.
                        if (comm_num_channels > 0) {
                            const Vec2 vel = concrete->velocity();
                            const std::vector<float> action_vec = {vel.x, vel.y};
                            comm_metrics.recordListenerAction(agent->id(),
                                                              action_vec,
                                                              channel_active_mask,
                                                              now_time);
                        }
                    }
                }

                bool inside_active_worksite = false;
                if (worksite_layer != nullptr) {
                    for (const auto& site : worksite_layer->sites()) {
                        if (!site.active || site.completed) {
                            continue;
                        }
                        if (Vec2::distanceSquared(concrete->position(), site.position) <= site.radius * site.radius) {
                            inside_active_worksite = true;
                            break;
                        }
                    }
                }
                if (inside_active_worksite) {
                    // D-136 audit: dwell shaping is gated on isCarrying().
                    // Paying for bare presence let "stand next to the
                    // worksite all day" out-earn actual building work even
                    // with the 120s cap. Requiring carried material aligns
                    // the dense signal with the intended behaviour (bring
                    // sticks/stones to the site); empty-handed dwell pays 0
                    // and does not consume the cap.
                    float& ws_paid = worksite_dwell_paid_seconds[agent->id()];
                    if (concrete->isCarrying()
                        && (params.worksite_proximity_cap_seconds <= 0.0f
                            || ws_paid < params.worksite_proximity_cap_seconds)) {
                        add_reward_component(params.cooperation_weight * static_cast<double>(params.worksite_proximity_reward) * static_cast<double>(dt_seconds), behavior.reward_construction_sum);
                        ws_paid += static_cast<float>(dt_seconds);
                    }
                    if (params.social_memory_writes_enabled) {
                        if (auto* protagonist_brain = dynamic_cast<ProtagonistBrain*>(&concrete->brain()); protagonist_brain != nullptr) {
                            for (const auto* peer : alive_protagonists) {
                                if (peer == nullptr || peer == concrete) {
                                    continue;
                                }
                                if (Vec2::distanceSquared(concrete->position(), peer->position()) <= params.social_proximity_radius * params.social_proximity_radius) {
                                    protagonist_brain->socialMemory().rewardCooperation(peer->id(), 0.015f * dt);
                                }
                            }
                        }
                    }
                }

                // Emergent shelter L1 (2026-05-22): "use the shelter"
                // reward. Pays a per-tick bonus when the protagonist is
                // standing inside a completed worksite (i.e. behind a
                // built wall) AND there is at least one predator within
                // shelter_camp_predator_radius. Off by default
                // (shelter_camp_reward = 0) so existing scenarios are
                // unaffected. Without the predator gate this would just
                // pay agents to camp on completed worksites all day,
                // which is a free-camp exploit; with the gate the only
                // way to collect is to have actually retreated to a
                // shelter while predators are nearby - the late-game
                // half of "fang wei du jian" (the early-game half is
                // already covered by worksite_proximity_reward, which
                // pays in-progress builders even without immediate
                // threat).
                if (params.shelter_camp_reward > 0.0f && worksite_layer != nullptr) {
                    bool inside_completed_shelter = false;
                    for (const auto& site : worksite_layer->sites()) {
                        if (!site.completed) {
                            continue;
                        }
                        if (Vec2::distanceSquared(concrete->position(), site.position)
                            <= site.radius * site.radius) {
                            inside_completed_shelter = true;
                            break;
                        }
                    }
                    if (inside_completed_shelter && agent_layer != nullptr) {
                        const float shelter_predator_r2 =
                            params.shelter_camp_predator_radius
                            * params.shelter_camp_predator_radius;
                        bool predator_nearby = false;
                        for (const auto* threat : agent_layer->agents()) {
                            if (threat == nullptr || !threat->alive()) {
                                continue;
                            }
                            const auto* threat_concrete =
                                dynamic_cast<const Agent*>(threat);
                            if (threat_concrete == nullptr || !threat_concrete->isPredator()) {
                                continue;
                            }
                            if (Vec2::distanceSquared(concrete->position(),
                                                      threat->position())
                                <= shelter_predator_r2) {
                                predator_nearby = true;
                                break;
                            }
                        }
                        if (predator_nearby) {
                            add_reward_component(params.cooperation_weight
                                    * static_cast<double>(params.shelter_camp_reward)
                                    * static_cast<double>(dt_seconds), behavior.reward_construction_sum);
                        }
                    }
                }

                // P3 ContributionLedger: distribute the worksite completion
                // reward by *time-weighted contribution share* instead of the
                // old "everyone-in-radius-at-the-moment-of-completion gets the
                // full reward". Free riders (contribution below threshold) get
                // exactly zero, so a passer-by who happens to walk through the
                // site at completion time no longer gets paid.
                //
                // Total payout per BuildCompleted is held at
                // worksite_completion_reward (the same nominal scale as
                // before), redistributed across legitimate contributors.
                // Cooperation social memory is also written between the agent
                // and *each other ledger contributor* (not radius peers),
                // weighted by their share, so social memory tracks who
                // actually built together.
                constexpr float kBuildCreditMinSeconds = 0.5f;
                for (const auto& build : tick_build_completed) {
                    const float build_reward_scale = static_cast<float>(
                        params.cooperation_weight * static_cast<double>(params.worksite_completion_reward));
                    const auto build_payouts = credit_ledger.settleBuild(
                        world.currentTick(),
                        build,
                        kBuildCreditMinSeconds,
                        build_reward_scale);
                    // Find this protagonist's payout (if any) and apply.
                    // settleBuild returns the full payout list every call
                    // so we can pick out our own share without recomputing.
                    const CreditPayout* my_payout = nullptr;
                    for (const auto& p : build_payouts) {
                        if (p.recipient == agent->id()) {
                            my_payout = &p;
                            break;
                        }
                    }
                    if (my_payout == nullptr) continue;
                    add_reward_component(static_cast<double>(my_payout->reward), behavior.reward_construction_sum);
                    world.eventBus().publish(events::Event{
                        events::EventType::CreditAssigned,
                        events::CreditAssigned{
                            agent->id(),
                            /*source_kind=*/0u,
                            static_cast<std::uint64_t>(build.worksite_id),
                            my_payout->share,
                            my_payout->reward},
                        world.currentTick(),
                        world.currentTimeSeconds()});

                    if (params.social_memory_writes_enabled) {
                        if (auto* protagonist_brain = dynamic_cast<ProtagonistBrain*>(&concrete->brain()); protagonist_brain != nullptr) {
                            for (const auto& peer_payout : build_payouts) {
                                if (peer_payout.recipient == agent->id()) continue;
                                protagonist_brain->socialMemory().rewardCooperation(
                                    peer_payout.recipient,
                                    0.20f * peer_payout.share);
                            }
                        }
                    }
                }

                std::size_t neighbours = 0;
                for (const auto* peer : alive_protagonists) {
                    if (peer == nullptr || peer == concrete) {
                        continue;
                    }
                    if (Vec2::distanceSquared(concrete->position(), peer->position()) <= params.social_proximity_radius * params.social_proximity_radius) {
                        ++neighbours;
                        if (neighbours >= 2) break;
                    }
                }
                if (neighbours >= 1) {
                    float& soc_paid = social_dwell_paid_seconds[agent->id()];
                    if (params.social_proximity_cap_seconds <= 0.0f
                        || soc_paid < params.social_proximity_cap_seconds) {
                        add_reward_component(params.cooperation_weight * static_cast<double>(params.social_proximity_reward) * static_cast<double>(neighbours) * static_cast<double>(dt_seconds), behavior.reward_social_sum);
                        soc_paid += static_cast<float>(dt_seconds);
                    }
                    if (neighbours >= 2) {
                        behavior.cooperative_co_presence_seconds += dt_seconds;
                    }
                }

                if (signal_layer != nullptr) {
                    bool emitted_now = false;
                    Vec2 emit_pos{};
                    for (const auto& payload : tick_emits) {
                        if (payload.id == agent->id()) {
                            emitted_now = true;
                            emit_pos = payload.pos;
                            break;
                        }
                    }
                    if (emitted_now) {
                        for (const auto* peer : alive_protagonists) {
                            if (peer == nullptr || peer == concrete) {
                                continue;
                            }
                            if (Vec2::distanceSquared(emit_pos, peer->position()) <= params.signal_emit_companion_radius * params.signal_emit_companion_radius) {
                                add_reward_component(params.communication_weight * static_cast<double>(params.signal_emit_reward), behavior.reward_communication_sum);
                                if (params.social_memory_writes_enabled) {
                                    if (auto* protagonist_brain = dynamic_cast<ProtagonistBrain*>(&concrete->brain()); protagonist_brain != nullptr) {
                                        protagonist_brain->socialMemory().rewardCommunication(peer->id(), 0.10f);
                                    }
                                }
                                break;
                            }
                        }
                    }

                    const auto signal_emit_it = last_signal_emit.find(agent->id());
                    if (signal_emit_it != last_signal_emit.end()) {
                        const SimTimeSeconds emitted_at = signal_emit_it->second.time_seconds;
                        const SimTimeSeconds now_time = world.currentTimeSeconds();
                        if (now_time > emitted_at && now_time - emitted_at <= params.signal_co_attendance_window_seconds) {
                            for (const auto* peer : alive_protagonists) {
                                if (peer == nullptr || peer == concrete) {
                                    continue;
                                }
                                if (Vec2::distanceSquared(concrete->position(), peer->position()) <= params.signal_co_attendance_radius * params.signal_co_attendance_radius
                                    && peer->foodEatenThisTick() > 0.0f) {
                                    add_reward_component(params.communication_weight * static_cast<double>(params.signal_co_attendance_reward), behavior.reward_communication_sum);
                                    ++behavior.signal_co_attendance;
                                    if (params.social_memory_writes_enabled) {
                                        if (auto* protagonist_brain = dynamic_cast<ProtagonistBrain*>(&concrete->brain()); protagonist_brain != nullptr) {
                                            protagonist_brain->socialMemory().rewardCommunication(peer->id(), 0.18f);
                                        }
                                    }
                                    break;
                                }
                            }
                        }
                    }
                }

                // Stage 2 hunt credit: walk this tick's deaths. For each
                // dying victim, the cumulative damage ledger names every
                // attacker. Joint_hunt_reward is split by damage share. A
                // bystander who never landed a hit gets zero; a finisher
                // who only landed the last 5% gets only 5% of the reward.
                //
                // Threshold: skip attackers with < 1% of the total damage
                // (these are usually scratches from unrelated incidents).
                constexpr float kHuntCreditMinShare = 0.01f;
                for (AgentId victim_id : tick_deaths) {
                    auto ledger_it = hunt_damage_ledger.find(victim_id);
                    if (ledger_it == hunt_damage_ledger.end()) continue;
                    const auto& damage_map = ledger_it->second;
                    const float hunt_reward_scale = static_cast<float>(
                        params.cooperation_weight * static_cast<double>(params.joint_hunt_reward));
                    const auto hunt_payouts = credit_ledger.settleHunt(
                        world.currentTick(),
                        victim_id,
                        damage_map,
                        kHuntCreditMinShare,
                        hunt_reward_scale);
                    const CreditPayout* my_payout = nullptr;
                    for (const auto& p : hunt_payouts) {
                        if (p.recipient == agent->id()) {
                            my_payout = &p;
                            break;
                        }
                    }
                    if (my_payout == nullptr) continue;
                    add_reward_component(static_cast<double>(my_payout->reward), behavior.reward_hunt_credit_sum);
                    world.eventBus().publish(events::Event{
                        events::EventType::CreditAssigned,
                        events::CreditAssigned{
                            agent->id(),
                            /*source_kind=*/1u,
                            static_cast<std::uint64_t>(victim_id.value),
                            my_payout->share,
                            my_payout->reward},
                        world.currentTick(),
                        world.currentTimeSeconds()});

                    if (params.social_memory_writes_enabled) {
                        if (auto* protagonist_brain = dynamic_cast<ProtagonistBrain*>(&concrete->brain()); protagonist_brain != nullptr) {
                            for (const auto& peer_payout : hunt_payouts) {
                                if (peer_payout.recipient == agent->id()) continue;
                                protagonist_brain->socialMemory().rewardCooperation(
                                    peer_payout.recipient,
                                    0.25f * peer_payout.share);
                            }
                        }
                    }
                }
            }

            if (reward != 0.0) {
                agent->addFitness(reward);
            }
        }

        for (auto* agent : agent_layer->agents()) {
            if (agent == nullptr) continue;
            const auto archetype_it = bg_archetype_by_id.find(agent->genomeId());
            if (archetype_it == bg_archetype_by_id.end()) continue;
            const SpeciesArchetype archetype = archetype_it->second;
            auto* concrete = dynamic_cast<Agent*>(agent);
            if (concrete == nullptr) continue;

            const bool is_predator = isPredatorArchetype(archetype);
            const bool is_herbivore = isHerbivoreArchetype(archetype);
            const bool is_scavenger = (archetype == SpeciesArchetype::Scavenger);
            const bool is_omnivore = (archetype == SpeciesArchetype::Omnivore);

            double bg_reward = 0.0;
            const bool alive_now = concrete->alive();
            if (alive_now) {
                bg_alive_last_tick.insert(agent->id());

                // Per-archetype survival + base food
                if (is_herbivore) {
                    bg_reward += params.prey_survival_weight * 0.005 * static_cast<double>(dt_seconds);
                    bg_reward += params.prey_food_weight * static_cast<double>(concrete->foodEatenThisTick());
                    if (archetype == SpeciesArchetype::SmallForager) {
                        // Small foragers are valued more on plant intake (scaled down survival)
                        bg_reward += params.prey_food_weight * 0.5 * static_cast<double>(concrete->plantFoodThisTick());
                    }
                } else if (is_predator) {
                    bg_reward += params.predator_survival_weight * 0.005 * static_cast<double>(dt_seconds);
                } else if (is_scavenger) {
                    bg_reward += params.prey_survival_weight * 0.004 * static_cast<double>(dt_seconds);
                    bg_reward += params.prey_food_weight * 0.6 * static_cast<double>(concrete->foodEatenThisTick());
                    bg_reward += params.predator_kill_weight * 0.05 * static_cast<double>(concrete->meatFoodThisTick());
                } else if (is_omnivore) {
                    bg_reward += params.prey_survival_weight * 0.005 * static_cast<double>(dt_seconds);
                    bg_reward += params.prey_food_weight * 0.7 * static_cast<double>(concrete->plantFoodThisTick());
                    bg_reward += params.predator_kill_weight * 0.3 * static_cast<double>(concrete->meatFoodThisTick());
                }

                const float current_damage = concrete->damageDealt();
                const auto current_kills = concrete->kills();
                const float damage_delta = current_damage - bg_previous_damage[agent->id()];
                const std::size_t prev_kill_count = bg_previous_kills[agent->id()];
                const std::size_t kill_delta = current_kills > prev_kill_count ? current_kills - prev_kill_count : 0;
                bg_previous_damage[agent->id()] = current_damage;
                bg_previous_kills[agent->id()] = current_kills;

                if (damage_delta > 0.0f) {
                    if (is_herbivore) {
                        bg_reward += params.prey_retaliation_weight * static_cast<double>(damage_delta);
                    } else if (is_predator) {
                        bg_reward += params.predator_attack_weight * static_cast<double>(damage_delta);
                    } else if (is_scavenger) {
                        bg_reward += params.prey_retaliation_weight * 0.3 * static_cast<double>(damage_delta);
                    } else if (is_omnivore) {
                        bg_reward += params.predator_attack_weight * 0.5 * static_cast<double>(damage_delta);
                    }
                }
                if (is_predator) {
                    bg_reward += params.predator_kill_weight * static_cast<double>(kill_delta);
                    // PackHunter: bonus when killing near same-species peers
                    if (archetype == SpeciesArchetype::PackHunter && kill_delta > 0) {
                        std::size_t pack_buddies = 0;
                        const float pack_radius_sq = params.predator_social_radius * params.predator_social_radius;
                        for (auto* peer : agent_layer->agents()) {
                            if (peer == nullptr || peer == agent) continue;
                            if (!peer->alive()) continue;
                            const auto peer_it = bg_archetype_by_id.find(peer->genomeId());
                            if (peer_it == bg_archetype_by_id.end()
                                || peer_it->second != SpeciesArchetype::PackHunter) continue;
                            if (Vec2::distanceSquared(concrete->position(), peer->position()) <= pack_radius_sq) {
                                ++pack_buddies;
                                if (pack_buddies >= 3) break;
                            }
                        }
                        if (pack_buddies > 0) {
                            bg_reward += params.predator_kill_weight * 0.5 * static_cast<double>(pack_buddies);
                        }
                    }
                } else if (is_omnivore) {
                    bg_reward += params.predator_kill_weight * 0.4 * static_cast<double>(kill_delta);
                }

                // Same-species social bonus (small)
                const float social_radius = is_predator
                    ? params.predator_social_radius
                    : params.prey_social_radius;
                const float social_radius_sq = social_radius * social_radius;
                std::size_t same_neighbours = 0;
                for (auto* peer : agent_layer->agents()) {
                    if (peer == nullptr || peer == agent) continue;
                    if (!peer->alive()) continue;
                    const auto peer_it = bg_archetype_by_id.find(peer->genomeId());
                    if (peer_it == bg_archetype_by_id.end() || peer_it->second != archetype) continue;
                    if (Vec2::distanceSquared(concrete->position(), peer->position()) <= social_radius_sq) {
                        ++same_neighbours;
                        if (same_neighbours >= 4) break;
                    }
                }
                if (same_neighbours > 0) {
                    const double social_w = is_predator ? params.predator_social_weight : params.prey_social_weight;
                    bg_reward += social_w * static_cast<double>(same_neighbours) * static_cast<double>(dt_seconds);
                }
            } else if (bg_alive_last_tick.contains(agent->id())) {
                bg_reward -= is_predator ? params.predator_death_penalty : params.prey_death_penalty;
                bg_alive_last_tick.erase(agent->id());
            }

            if (bg_reward != 0.0) {
                concrete->addFitness(bg_reward);
                // Layer 8 R1 (FINAL_BLUEPRINT.md S8.1): Lamarckian online
                // weight adaptation. When |reward|>threshold, apply Hebbian
                // weight update scaled by reward sign so the agent's brain
                // co-adapts to rewarding states within the episode.
                if (route.lamarckian.enabled
                    && std::abs(bg_reward) > route.lamarckian.reward_threshold) {
                    if (auto* neat_brain = dynamic_cast<NeatBrain*>(&concrete->brain())) {
                        const float lr = route.lamarckian.learning_rate
                                       * (bg_reward > 0.0 ? 1.0f : -0.3f);
                        neat_brain->hebbianUpdate(lr);
                    }
                }
            }
        }

        // A2.signal credit ledger: settle any emit whose response window has
        // fully closed (current_world_time > emit_time + window). We route
        // share computation + payout log through CreditLedger (Step 2), then
        // publish CreditAssigned events and push share_reward into the
        // deferred map so the listener's next protagonist-loop iter claims
        // it. Removed from ledger after settle to bound size.
        {
            const SimTimeSeconds now_time = world.currentTimeSeconds();
            const SimTimeSeconds window = params.signal_co_attendance_window_seconds;
            const float signal_reward_scale = static_cast<float>(
                params.cooperation_weight * static_cast<double>(params.signal_response_share_reward));
            // require_approach gate: snapshot current positions once per tick;
            // a listener without a proven approach earns nothing (its dwell
            // was co-presence, not response). Lineage events for gated-out
            // listeners are dropped too -- no reward, no record.
            const bool approach_gate_on = params.signal_response_require_approach
                                       && params.signal_response_share_reward != 0.0f;
            std::unordered_map<AgentId, Vec2> pos_now;
            if (approach_gate_on) {
                for (const auto* ag : agent_layer->agents()) {
                    if (ag != nullptr) pos_now[ag->id()] = ag->position();
                }
            }
            for (auto it = signal_response_ledger.begin(); it != signal_response_ledger.end(); ) {
                auto& entry = it->second;
                if (entry.settled || now_time <= entry.emit_time + window) {
                    ++it;
                    continue;
                }
                const auto signal_payouts = credit_ledger.settleSignal(
                    entry.emit_tick,
                    entry.emitter_id,
                    entry.response_seconds,
                    signal_reward_scale);
                for (const auto& p : signal_payouts) {
                    if (approach_gate_on) {
                        const auto fp = entry.first_pos.find(p.recipient);
                        const auto pn = pos_now.find(p.recipient);
                        if (fp == entry.first_pos.end() || pn == pos_now.end()) {
                            continue;   // no proven approach -> no pay
                        }
                        const float d0 = std::sqrt(
                            Vec2::distanceSquared(fp->second, entry.emit_pos));
                        const float d1 = std::sqrt(
                            Vec2::distanceSquared(pn->second, entry.emit_pos));
                        if (d1 > params.signal_response_approach_ratio * d0) {
                            continue;   // did not close distance -> no pay
                        }
                    }
                    world.eventBus().publish(events::Event{
                        events::EventType::CreditAssigned,
                        events::CreditAssigned{
                            p.recipient,
                            /*source_kind=*/2u,
                            p.source_id,
                            p.share,
                            p.reward},
                        world.currentTick(),
                        world.currentTimeSeconds()});
                    if (p.reward != 0.0f) {
                        pending_signal_share_credit[p.recipient] += static_cast<double>(p.reward);
                    }
                }
                entry.settled = true;
                it = signal_response_ledger.erase(it);
            }
        }

        if (params.cooperative_ready_reward > 0.0f && object_layer != nullptr && agent_layer != nullptr) {
            constexpr float kPickupRadius = 5.0f;
            constexpr float kHelperRadius = 7.5f;
            constexpr float kMaxPairDistance = 6.0f;
            for (const auto& object : object_layer->objects()) {
                if (!object.heavy || object.carried || object.carriers_required != 2
                    || cooperative_ready_rewarded_objects.contains(object.id)) {
                    continue;
                }
                std::vector<Agent*> nearby;
                for (auto* candidate : agent_layer->agents()) {
                    if (candidate == nullptr || !candidate->alive() || candidate->isCarrying()
                        || candidate->archetypeTag() != 0 || !protagonist_ids.contains(candidate->genomeId())) {
                        continue;
                    }
                    if (Vec2::distanceSquared(candidate->position(), object.pos) <= kHelperRadius * kHelperRadius) {
                        nearby.push_back(candidate);
                    }
                }
                bool formed_opportunity = false;
                for (auto* lifter : nearby) {
                    if (Vec2::distanceSquared(lifter->position(), object.pos) > kPickupRadius * kPickupRadius) {
                        continue;
                    }
                    for (auto* helper : nearby) {
                        if (helper == lifter) continue;
                        if (Vec2::distanceSquared(helper->position(), lifter->position()) <= kMaxPairDistance * kMaxPairDistance) {
                            const double amount = params.cooperation_weight * static_cast<double>(params.cooperative_ready_reward);
                            lifter->addFitness(amount);
                            helper->addFitness(amount);
                            behavior.reward_construction_sum += amount * 2.0;
                            cooperative_ready_rewarded_objects.insert(object.id);
                            formed_opportunity = true;
                            break;
                        }
                    }
                    if (formed_opportunity) break;
                }
            }
        }

        {
            std::unordered_map<std::uint64_t, std::vector<AgentId>> next_carriers;
            std::unordered_map<std::uint64_t, std::vector<AgentId>> candidates;
            for (auto* carrier : agent_layer->agents()) {
                if (carrier != nullptr && carrier->alive() && carrier->isCarrying()) {
                    candidates[carrier->carriedObject()].push_back(carrier->id());
                }
            }
            for (auto& [object_id, carriers] : candidates) {
                const auto* object = object_layer != nullptr ? object_layer->findById(object_id) : nullptr;
                if (object == nullptr) continue;
                const std::size_t required = object->carriers_required == 0 ? 1 : object->carriers_required;
                if ((!object->heavy && required <= 1) || carriers.size() < required) continue;
                next_carriers[object_id] = carriers;
                behavior.cooperative_team_seconds += dt_seconds;
                const bool newly_active = active_collective_objects.insert(object_id).second;
                if (newly_active) {
                    ++behavior.cooperative_teams_formed_total;
                }

                const auto award_team = [&](double amount) {
                    if (amount == 0.0) return;
                    for (const AgentId carrier_id : carriers) {
                        for (auto* carrier : agent_layer->agents()) {
                            if (carrier == nullptr || carrier->id() != carrier_id || !carrier->alive()
                                || !protagonist_ids.contains(carrier->genomeId())) {
                                continue;
                            }
                            carrier->addFitness(amount);
                            behavior.reward_construction_sum += amount;
                            break;
                        }
                    }
                };
                if (newly_active
                    && params.cooperative_team_reward > 0.0f
                    && cooperative_team_rewarded_objects.insert(object_id).second) {
                    award_team(params.cooperation_weight * static_cast<double>(params.cooperative_team_reward));
                }

                if (worksite_layer != nullptr) {
                    float best_site_distance = std::numeric_limits<float>::infinity();
                    float best_site_radius = 0.0f;
                    std::size_t best_site_id = 0;
                    Vec2 best_site_position{};
                    float nearest_incomplete_distance = std::numeric_limits<float>::infinity();
                    float nearest_incomplete_radius = 0.0f;
                    for (const auto& site : worksite_layer->sites()) {
                        if (!site.active || site.completed) {
                            continue;
                        }
                        const float distance = std::sqrt(Vec2::distanceSquared(object->pos, site.position));
                        if (distance < nearest_incomplete_distance) {
                            nearest_incomplete_distance = distance;
                            nearest_incomplete_radius = site.radius;
                        }
                        if (site.stored_stones >= site.required_stones
                            && site.stored_heavy_stones >= site.required_heavy_stones) {
                            continue;
                        }
                        if (distance < best_site_distance) {
                            best_site_distance = distance;
                            best_site_radius = site.radius;
                            best_site_id = site.id;
                            best_site_position = site.position;
                        }
                    }
                    if (std::isfinite(best_site_distance)) {
                        auto [journey_it, journey_inserted] = cooperative_journeys.emplace(
                            object_id, CooperativeJourney{best_site_id, best_site_distance, best_site_distance});
                        if (!journey_inserted && journey_it->second.site_id != best_site_id) {
                            journey_it->second = CooperativeJourney{best_site_id, best_site_distance, best_site_distance};
                        } else {
                            journey_it->second.last_distance = best_site_distance;
                        }
                        if (journey_inserted) {
                            behavior.cooperative_initial_worksite_distance_sum += best_site_distance;
                            ++behavior.cooperative_initial_worksite_distance_count;
                        }
                        behavior.cooperative_closest_worksite_distance = std::min(
                            behavior.cooperative_closest_worksite_distance,
                            static_cast<double>(best_site_distance));
                        if (best_site_distance <= best_site_radius) {
                            behavior.cooperative_target_inside_seconds += dt_seconds;
                        }
                        if (params.cooperative_motion_reward != 0.0f) {
                            auto [motion_it, motion_inserted] = cooperative_motion_states.emplace(
                                object_id, CooperativeMotionState{best_site_id, object->pos});
                            if (!motion_inserted && motion_it->second.site_id == best_site_id) {
                                const float previous_distance = std::sqrt(Vec2::distanceSquared(
                                    motion_it->second.position, best_site_position));
                                const float signed_progress = previous_distance - best_site_distance;
                                award_team(params.cooperation_weight
                                    * static_cast<double>(params.cooperative_motion_reward)
                                    * static_cast<double>(signed_progress));
                            }
                            motion_it->second = CooperativeMotionState{best_site_id, object->pos};
                        }
                    } else {
                        cooperative_motion_states.erase(object_id);
                        behavior.cooperative_no_valid_target_seconds += dt_seconds;
                        if (nearest_incomplete_distance <= nearest_incomplete_radius) {
                            behavior.cooperative_blocked_inside_seconds += dt_seconds;
                        }
                    }
                    if (params.cooperative_alignment_reward != 0.0f && std::isfinite(best_site_distance) && best_site_distance > 0.001f) {
                        const Vec2 to_site = (best_site_position - object->pos) / best_site_distance;
                        for (const AgentId carrier_id : carriers) {
                            for (auto* carrier : agent_layer->agents()) {
                                if (carrier == nullptr || carrier->id() != carrier_id || !carrier->alive()
                                    || !protagonist_ids.contains(carrier->genomeId())) {
                                    continue;
                                }
                                const float speed = carrier->velocity().length();
                                if (speed > 0.001f) {
                                    const float alignment = (carrier->velocity().x * to_site.x + carrier->velocity().y * to_site.y) / speed;
                                    behavior.cooperative_alignment_sum += alignment;
                                    ++behavior.cooperative_alignment_samples;
                                    const double amount = params.cooperation_weight
                                        * static_cast<double>(params.cooperative_alignment_reward)
                                        * static_cast<double>(alignment)
                                        * dt_seconds;
                                    carrier->addFitness(amount);
                                    behavior.reward_construction_sum += amount;
                                }
                                break;
                            }
                        }
                    }
                    if (params.cooperative_transport_progress_reward > 0.0f && std::isfinite(best_site_distance)) {
                        auto [best_it, inserted] = cooperative_best_worksite_distance.emplace(
                            object_id, std::pair{best_site_id, best_site_distance});
                        if (inserted || best_it->second.first != best_site_id) {
                            best_it->second = {best_site_id, best_site_distance};
                        } else if (best_site_distance < best_it->second.second) {
                            const float previous_best_distance = best_it->second.second;
                            const float improvement = previous_best_distance - best_site_distance;
                            best_it->second.second = best_site_distance;
                            behavior.cooperative_transport_progress_distance += improvement;
                            ++behavior.cooperative_transport_progress_events;
                            double rewarded_distance = improvement;
                            if (params.cooperative_transport_progress_bin > 0.0f) {
                                const float bin = params.cooperative_transport_progress_bin;
                                const auto bucket = [&](float distance) {
                                    return static_cast<long long>(std::floor(distance / bin));
                                };
                                const long long crossed = bucket(previous_best_distance) - bucket(best_it->second.second);
                                rewarded_distance = crossed > 0 ? static_cast<double>(crossed) * bin : 0.0;
                            }
                            award_team(params.cooperation_weight
                                * static_cast<double>(params.cooperative_transport_progress_reward)
                                * rewarded_distance);
                        }
                    }
                }
            }
            if (params.cooperative_motion_reward != 0.0f && worksite_layer != nullptr) {
                for (const auto& deposit : tick_deposits) {
                    if (!deposit.required_for_active_site) continue;
                    auto motion_it = cooperative_motion_states.find(deposit.object_id);
                    if (motion_it == cooperative_motion_states.end()) continue;
                    const auto site_it = std::find_if(worksite_layer->sites().begin(), worksite_layer->sites().end(),
                        [&](const auto& site) { return site.id == deposit.worksite_id; });
                    if (site_it == worksite_layer->sites().end()) continue;
                    const float previous_distance = std::sqrt(Vec2::distanceSquared(
                        motion_it->second.position, site_it->position));
                    const float final_distance = std::sqrt(Vec2::distanceSquared(
                        deposit.object_pos, site_it->position));
                    const float remaining_progress = previous_distance - final_distance;
                    const double amount = params.cooperation_weight
                        * static_cast<double>(params.cooperative_motion_reward)
                        * static_cast<double>(remaining_progress);
                    if (amount != 0.0) {
                        for (const AgentId carrier_id : deposit.carrier_ids) {
                            for (auto* carrier : agent_layer->agents()) {
                                if (carrier == nullptr || carrier->id() != carrier_id || !carrier->alive()
                                    || !protagonist_ids.contains(carrier->genomeId())) {
                                    continue;
                                }
                                carrier->addFitness(amount);
                                behavior.reward_construction_sum += amount;
                                break;
                            }
                        }
                    }
                    if (auto journey_it = cooperative_journeys.find(deposit.object_id);
                        journey_it != cooperative_journeys.end() && journey_it->second.site_id == deposit.worksite_id) {
                        journey_it->second.last_distance = 0.0f;
                    }
                    cooperative_motion_states.erase(motion_it);
                }
            }
            for (auto it = active_collective_objects.begin(); it != active_collective_objects.end(); ) {
                if (!next_carriers.contains(*it)) {
                    finish_cooperative_journey(*it);
                    it = active_collective_objects.erase(it);
                } else {
                    ++it;
                }
            }
            collective_carriers_by_object = std::move(next_carriers);
        }

        if (trace_recorder != nullptr) {
            trace_recorder->recordTick(world);
        }

        if (!any_alive) {
            break;
        }
    }

    for (const auto object_id : active_collective_objects) {
        finish_cooperative_journey(object_id);
    }
    active_collective_objects.clear();

    // A2.signal credit ledger: episode-end settle for any entries whose
    // window hadn't closed by the time the main loop exited (e.g. agents
    // all died before window expiry, or episode ended within 15s of last
    // emit). Same logic as in-loop settle, but unconditional on emit_time.
    // No pending credit map push because protagonists won't get another
    // loop iteration this episode; we just publish the lineage event.
    {
        const float signal_reward_scale = static_cast<float>(
            params.cooperation_weight * static_cast<double>(params.signal_response_share_reward));
        for (auto& [emit_tick, entry] : signal_response_ledger) {
            if (entry.settled) continue;
            const auto signal_payouts = credit_ledger.settleSignal(
                entry.emit_tick,
                entry.emitter_id,
                entry.response_seconds,
                signal_reward_scale);
            for (const auto& p : signal_payouts) {
                world.eventBus().publish(events::Event{
                    events::EventType::CreditAssigned,
                    events::CreditAssigned{
                        p.recipient,
                        /*source_kind=*/2u,
                        p.source_id,
                        p.share,
                        p.reward},
                    world.currentTick(),
                    world.currentTimeSeconds()});
            }
            entry.settled = true;
        }
        signal_response_ledger.clear();
    }

    if (signal_layer != nullptr && subscribe_signals != 0) {
        world.eventBus().unsubscribe(subscribe_signals);
    }
    if (subscribe_attacked != 0) {
        world.eventBus().unsubscribe(subscribe_attacked);
    }
    if (resource_layer != nullptr && subscribe_died != 0) {
        world.eventBus().unsubscribe(subscribe_died);
    }

    // A2.Step2: flush this episode's credit payouts to a single shared
    // log file. Tag carries scenario_name AND a per-call timestamp so each
    // evaluatePopulation call's payouts can be disambiguated from others
    // sharing the same scenario_name (e.g. multiple episodes of the same
    // ablation variant, or multiple variants of the same task).
    {
        const auto epoch_us = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        std::string credit_tag = route.scenario_name;
        credit_tag += "/ep_";
        credit_tag += std::to_string(epoch_us);
        // A2.4 expose: optional fairness aggregation for caller (e.g. memory
        // ablation) to expose freeloader_ratio / share_gini / top_share_mean
        // / total_reward in its result CSV without re-reading _credit_log.csv.
        // Computed BEFORE appendCsv so payouts_ is the full episode log.
        if (out_fairness != nullptr) {
            *out_fairness = credit_ledger.computeFairness(0xFFu);
        }
        // D-044: write debug CSVs ONLY when caller passed a non-empty
        // run_dir (ablation does; training does not). Files now land in
        // <run_dir>/_credit_log.csv etc. so each run owns its own log
        // and there's no cross-run accumulation. CreditLedger::appendCsv
        // and CommunicationMetrics::appendCsv each enforce a 200 MB
        // per-file ceiling as a final disk-budget guard.
        if (!debug_csv_dir.empty()) {
            credit_ledger.appendCsv(debug_csv_dir / "_credit_log.csv", credit_tag);
            // A3.S1: flush this episode's communication metrics on the
            // same tag. Each row is (scenario_name, generation, channel).
            if (comm_num_channels > 0) {
                comm_metrics.summarise(static_cast<std::size_t>(world.currentTick()));
                comm_metrics.appendCsv(debug_csv_dir / "_communication_metrics.csv", credit_tag);
            }
        }
    }

    // A2.Step3 signal 3-role per-episode counts roll up into behavior.
    // Aggregate caller averages across episodes_per_task later.
    behavior.signal_producer_count += signal_producers.size();
    behavior.signal_listener_count += signal_listeners.size();
    behavior.signal_responder_count += signal_responders.size();

    // DEBUG INSTRUMENTATION (audit § 7 - signal_response_events root cause probe)
    // D-044: writes one row per evaluatePopulation call to
    // <run_dir>/_signal_debug.csv. Same gate as the credit/comm CSVs:
    // training runs leave debug_csv_dir empty so this is a no-op there.
    if (!debug_csv_dir.empty()) {
        std::error_code ec;
        std::filesystem::path debug_path = debug_csv_dir / "_signal_debug.csv";
        std::filesystem::create_directories(debug_path.parent_path(), ec);
        // D-044 size guard: matches CreditLedger / CommunicationMetrics
        // 200 MB ceiling. Warn once per path then skip silently.
        constexpr std::uintmax_t kSignalDebugCapBytes = 200ull * 1024ull * 1024ull;
        const auto current_size = std::filesystem::file_size(debug_path, ec);
        const bool size_capped = (!ec) && (current_size >= kSignalDebugCapBytes);
        if (size_capped) {
            static std::set<std::filesystem::path> warned;
            if (warned.insert(debug_path).second) {
                LOG_WARN("_signal_debug.csv refusing to grow {} past {} MB cap",
                         debug_path.string(),
                         kSignalDebugCapBytes / (1024ull * 1024ull));
            }
        }
        const bool need_header = !std::filesystem::exists(debug_path, ec)
                                 || std::filesystem::file_size(debug_path, ec) == 0;
        std::ofstream debug_csv(size_capped ? std::filesystem::path{} : debug_path, std::ios::app);
        if (debug_csv.is_open()) {
            if (need_header) {
                debug_csv << "scenario_name,emit_calls,subscriber_invokes,last_signal_emit_size,"
                          << "listener_skip_self,listener_skip_tick_zero,listener_skip_window,"
                          << "listener_dense_only,listener_in_halo,listener_already_credited,"
                          << "min_dist_to_emitter,halo_radius,companion_radius,"
                          << "first_emitter_x,first_emitter_y,signal_response_dense_reward,"
                          << "signal_response_reward,episode_seconds\n";
            }
            const float min_dist_out = (debug_min_dist_to_emitter == std::numeric_limits<float>::infinity())
                                       ? -1.0f : debug_min_dist_to_emitter;
            const float emit_x = last_signal_emit.empty() ? -1.0f : last_signal_emit.begin()->second.position.x;
            const float emit_y = last_signal_emit.empty() ? -1.0f : last_signal_emit.begin()->second.position.y;
            debug_csv << route.scenario_name << ','
                      << debug_emit_calls << ','
                      << debug_subscriber_invokes << ','
                      << last_signal_emit.size() << ','
                      << debug_listener_skip_self << ','
                      << debug_listener_skip_tick_zero << ','
                      << debug_listener_skip_window << ','
                      << debug_listener_dense_only << ','
                      << debug_listener_in_halo << ','
                      << debug_listener_already_credited << ','
                      << min_dist_out << ','
                      << params.signal_co_attendance_radius << ','
                      << params.signal_emit_companion_radius << ','
                      << emit_x << ','
                      << emit_y << ','
                      << params.signal_response_dense_reward << ','
                      << params.signal_response_reward << ','
                      << params.episode_duration_seconds << '\n';
        }
    }

    behavior.signal_emits += static_cast<std::size_t>(std::count_if(
        last_signal_emit.begin(),
        last_signal_emit.end(),
        [](const auto& entry) {
            return entry.first != kInvalidAgentId;
        }));
    if (logistics_layer != nullptr) {
        behavior.deposits_total += logistics_layer->totalDeposits();
        behavior.deposits_stick += logistics_layer->totalDeposits(ObjectType::Stick);
        behavior.deposits_stone += logistics_layer->totalDeposits(ObjectType::Stone);
    }
    if (worksite_layer != nullptr) {
        behavior.completed_worksites += worksite_completion_running - worksite_completion_baseline;
    }
    if (campfire_layer != nullptr) {
        behavior.active_fires += campfire_layer->activeFireCount();
    }
    behavior.chop_attempts += ChopTreeCapability::chop_attempts.load();
    behavior.chop_successes += ChopTreeCapability::chop_successes.load();
    behavior.craft_attempts += CraftSpearCapability::craft_attempts.load();
    behavior.craft_successes += CraftSpearCapability::craft_successes.load();
    behavior.throw_attempts += ThrowCarriedObjectCapability::throw_attempts.load();
    behavior.throw_hits += ThrowCarriedObjectCapability::throw_hits.load();
    behavior.hunt_attempts += ProtagonistHuntCapability::hunt_attempts.load();
    behavior.hunt_successes += ProtagonistHuntCapability::hunt_successes.load();
    for (const auto* agent : agent_layer->agents()) {
        if (agent == nullptr) continue;
        if (!protagonist_ids.contains(agent->genomeId())) continue;
        ++behavior.total_protagonists;
        if (agent->alive()) {
            ++behavior.survived_protagonists;
        }
    }

    // L5 #11: must_build_to_survive episode-end penalty. For protagonists
    // that completed the episode WITHOUT a single BuildWorksite goal
    // completion, deduct must_build_penalty from their fitness. The
    // penalty mirrors the proactive_build / wave_attack scenario design
    // where survival requires having built something — without this gate
    // the protagonist can collect ambient survival reward all episode
    // and never learn that building is essential.
    if (params.must_build_to_survive && params.must_build_penalty > 0.0f) {
        const int build_goal = static_cast<int>(GoalType::BuildWorksite);
        std::size_t penalised = 0;
        for (auto* agent : agent_layer->agents()) {
            if (agent == nullptr) continue;
            if (!protagonist_ids.contains(agent->genomeId())) continue;
            auto* concrete = dynamic_cast<Agent*>(agent);
            if (concrete == nullptr) continue;
            if (concrete->goalCompletionTotal(build_goal) > 0) continue;
            concrete->addFitness(-static_cast<double>(params.must_build_penalty));
            ++penalised;
        }
        if (penalised > 0) {
            spdlog::info(
                "must_build_to_survive: penalised {} protagonists by -{:.1f} fitness "
                "(0 BuildWorksite completions this episode)",
                penalised, params.must_build_penalty);
        }
    }
}

void accumulateGenomeFitness(World2D& world,
                             const std::vector<std::unique_ptr<IGenome>>& population,
                             std::unordered_map<GenomeId, double>& fitness_sum) {
    auto* agent_layer = world.getLayer<AgentLayer>();
    if (agent_layer == nullptr) {
        return;
    }
    std::unordered_set<GenomeId> protagonist_ids;
    protagonist_ids.reserve(population.size());
    for (const auto& genome : population) {
        if (genome != nullptr) {
            protagonist_ids.insert(genome->id());
        }
    }
    for (const auto* agent : agent_layer->agents()) {
        if (agent == nullptr || !protagonist_ids.contains(agent->genomeId())) {
            continue;
        }
        fitness_sum[agent->genomeId()] += agent->fitness();
    }
}

// L2.8 v14 ME-NEAT: collect per-genome behavioural descriptor at the end
// of an episode. We read each protagonist agent's lifetime
// goalCompletionTotal counters (chops/builds/crafts/hunts/signal_emits)
// which are reset every episode by Agent::reset, so a sum across episodes
// equals the genome's generation-aggregate behaviour. The archive bins
// these into 5x5 cells (chops x build+craft) and keeps one elite per
// cell, preserving long-chain stepping stones that single-fitness NEAT
// would discard.
void accumulateGenomeBehavior(
    World2D& world,
    const std::vector<std::unique_ptr<IGenome>>& population,
    std::unordered_map<GenomeId, BehaviorDescriptor>& behavior_per_genome) {
    auto* agent_layer = world.getLayer<AgentLayer>();
    if (agent_layer == nullptr) {
        return;
    }
    std::unordered_set<GenomeId> protagonist_ids;
    protagonist_ids.reserve(population.size());
    for (const auto& genome : population) {
        if (genome != nullptr) {
            protagonist_ids.insert(genome->id());
        }
    }
    for (const auto* a : agent_layer->agents()) {
        if (a == nullptr || !protagonist_ids.contains(a->genomeId())) {
            continue;
        }
        const auto* concrete = dynamic_cast<const Agent*>(a);
        if (concrete == nullptr) {
            continue;
        }
        auto& bd = behavior_per_genome[concrete->genomeId()];
        bd.chop_count    += concrete->goalCompletionTotal(static_cast<int>(GoalType::ChopTree));
        bd.build_count   += concrete->goalCompletionTotal(static_cast<int>(GoalType::BuildWorksite));
        bd.craft_count   += concrete->goalCompletionTotal(static_cast<int>(GoalType::CraftWeapon));
        bd.hunt_count    += concrete->goalCompletionTotal(static_cast<int>(GoalType::Hunt));
        bd.signal_emits  += concrete->goalCompletionTotal(static_cast<int>(GoalType::EmitSignal));
        // A1 (v18) expansion axes (social / explore / provision).
        bd.respond_signals  += concrete->goalCompletionTotal(static_cast<int>(GoalType::RespondSignal));
        bd.explore_count    += concrete->goalCompletionTotal(static_cast<int>(GoalType::Explore));
        bd.find_water_count += concrete->goalCompletionTotal(static_cast<int>(GoalType::FindWater));
        bd.find_food_count  += concrete->goalCompletionTotal(static_cast<int>(GoalType::FindFood));
        bd.rest_count       += concrete->goalCompletionTotal(static_cast<int>(GoalType::RestNearFire));
    }
}

std::vector<EvaluatedIndividual> collectEvaluated(const std::vector<std::unique_ptr<IGenome>>& population,
                                                  const std::unordered_map<GenomeId, double>& fitness_sum,
                                                  std::size_t episodes,
                                                  bool require_episode_evaluation = false) {
    std::vector<EvaluatedIndividual> evaluated;
    evaluated.reserve(population.size());
    const double divisor = episodes == 0 ? 1.0 : static_cast<double>(episodes);
    for (const auto& genome : population) {
        if (genome == nullptr) {
            continue;
        }
        const auto it = fitness_sum.find(genome->id());
        if (require_episode_evaluation && it == fitness_sum.end()) {
            continue;
        }
        const double fitness = it == fitness_sum.end() ? 0.0 : it->second / divisor;
        evaluated.push_back(EvaluatedIndividual{
            genome->id(),
            fitness,
            kInvalidSpeciesId,
            genome->complexity(),
            0,
            0.05f,
            {},
        });
    }
    return evaluated;
}

GenerationStats computeStats(const std::vector<EvaluatedIndividual>& evaluated) {
    if (evaluated.empty()) {
        return {};
    }

    GenerationStats stats{};
    stats.min_fitness = evaluated.front().fitness;
    stats.best_fitness = evaluated.front().fitness;
    double total = 0.0;
    for (const auto& item : evaluated) {
        stats.min_fitness = std::min(stats.min_fitness, item.fitness);
        stats.best_fitness = std::max(stats.best_fitness, item.fitness);
        total += item.fitness;
    }
    stats.avg_fitness = total / static_cast<double>(evaluated.size());
    return stats;
}

}  // namespace

ProtagonistEcologyRuntime::ProtagonistEcologyRuntime(config::Config config)
    : config_(std::move(config)) {}

ProtagonistEcologyRuntime::~ProtagonistEcologyRuntime() {
    if (running_.load()) {
        stop();
    }
}

void ProtagonistEcologyRuntime::initialize() {
    if (initialized_) {
        return;
    }

    auto route = ProtagonistEcologyConfig::fromConfig(config_);
    const std::size_t hw_threads = std::max<std::size_t>(1u, std::thread::hardware_concurrency());
    const std::size_t available_threads = hw_threads > 1 ? hw_threads - 1 : 1;
    route.compute.agent_decision_threads = resolveAgentDecisionThreads(route.compute.agent_decision_threads,
                                                                       available_threads,
                                                                       1);
    ChopTreeCapability::resetCounters();
    CraftSpearCapability::resetCounters();
    ProtagonistHuntCapability::resetCounters();
    ThrowCarriedObjectCapability::resetCounters();
    world_ = createBootstrapWorld(route);
    auto preview_population = createConfiguredPreviewPopulation(config_, route);
    std::uint64_t next_agent_id = 1;
    seedBootstrapPopulation(*world_, route, next_agent_id, preview_population.empty() ? nullptr : &preview_population);
    if (!preview_population.empty()) {
        LOG_INFO("ProtagonistEcologyRuntime: loaded protagonist genome population for preview/eval count={}", preview_population.size());
    }
    if (route.compute.protagonist_batched_dense_enabled && batched_dense_runner_ == nullptr) {
        const auto backend = route.compute.protagonist_batched_dense_force_cpu
                                ? ProtagonistBatchedDenseRunner::Backend::kCpu
                                : ProtagonistBatchedDenseRunner::Backend::kAuto;
        batched_dense_runner_ = std::make_unique<ProtagonistBatchedDenseRunner>(backend);
    }
    if (batched_dense_runner_ != nullptr) {
        installBatchedDenseHook(*world_, route, *batched_dense_runner_);
    }

    LOG_INFO(
        "ProtagonistEcologyRuntime: world ready (role={}, scenario={}, mode_train={}, mode_eval={}, mode_live={}, world={}x{}, protagonist={}, background_foragers={}, background_predators={}, protagonist_hidden={}, protagonist_memory={}, protagonist_slots={}, protagonist_read_heads={}, protagonist_dense_gpu={}, agent_decision_threads={})",
        route.world_role,
        route.scenario_name,
        route.isTrainRole(),
        route.isEvalRole(),
        route.isLiveRole(),
        route.world_size.x,
        route.world_size.y,
        route.protagonist.count,
        route.background.forager_count,
        route.background.predator_count,
        configuredHiddenDim(route),
        route.protagonist.memory_cells,
        route.protagonist.memory_slots,
        route.protagonist.read_heads,
        route.compute.protagonist_dense_gpu_enabled,
        route.compute.agent_decision_threads);
    std::mt19937 probe_rng(route.random_seed == 0 ? std::random_device{}() : route.random_seed);
    const auto probe_genome = ProtagonistGenome::random(
        GenomeId{1},
        protagonistSensoryDim(route),
        configuredHiddenDim(route),
        route.protagonist.memory_cells,
        route.protagonist.memory_slots,
        route.protagonist.read_heads,
        route.protagonist.action_dim,
        probe_rng,
        configuredBrainArchitecture(route),
        route.compute.protagonist_recurrent_cfc_backbone_dim);
    const ProtagonistBrain brain_probe(*probe_genome, route.compute.protagonist_dense_gpu_enabled);
    LOG_INFO("ProtagonistEcologyRuntime: protagonist brain parameters per agent={}", brain_probe.parameterCount());

    if (const auto* agent_layer = world_->getLayer<AgentLayer>(); agent_layer != nullptr) {
        LOG_INFO("ProtagonistEcologyRuntime: attached layers ready, current_agents={}, living_agents={}", agent_layer->size(), agent_layer->livingCount());
    }

    initialized_ = true;
}

int ProtagonistEcologyRuntime::run() {
    running_.store(true);
    stop_requested_.store(false);

    if (loadMemoryAblationSettings(config_).enabled) {
        const int rc = runMemoryAblation();
        running_.store(false);
        return rc;
    }

    if (trainingEnabled(config_)) {
        const int rc = runTraining();
        running_.store(false);
        return rc;
    }

    if (!initialized_) {
        initialize();
    }

    const auto route = ProtagonistEcologyConfig::fromConfig(config_);
    const SimTimeSeconds preview_dt = std::max<SimTimeSeconds>(1.0e-3, route.sim_time.substep_dt);
    for (SimTimeSeconds elapsed = 0.0;
         elapsed + 1.0e-9 < route.sim_time.preview_duration_seconds && !stop_requested_.load(); ) {
        const SimTimeSeconds dt = std::min(preview_dt, route.sim_time.preview_duration_seconds - elapsed);
        world_->tick(static_cast<float>(dt));
        elapsed += dt;
    }

    LOG_INFO("ProtagonistEcologyRuntime: scenario {} ({}) advanced {} seconds with substep_dt={}",
             route.scenario_name,
             route.world_role,
             route.sim_time.preview_duration_seconds,
             route.sim_time.substep_dt);

    running_.store(false);
    return 0;
}

int ProtagonistEcologyRuntime::runMemoryAblation() {
    const auto settings = loadMemoryAblationSettings(config_);
    auto base_route = ProtagonistEcologyConfig::fromConfig(config_);
    if (!base_route.base.enabled || !base_route.objects.enabled || !base_route.tree.enabled
        || !base_route.signal.enabled || !base_route.water.enabled
        || !base_route.survival.enabled || !base_route.worksite.enabled) {
        LOG_ERROR("ProtagonistEcologyRuntime: memory ablation requires base/object/tree/signal/water/survival/worksite to stay enabled in the base config");
        return 1;
    }

    const std::size_t hw_threads = std::max<std::size_t>(1u, std::thread::hardware_concurrency());
    const std::size_t available_threads = hw_threads > 1 ? hw_threads - 1 : 1;
    const auto run_dir = makeRunDir(config_);

    std::ofstream csv(run_dir / "memory_ablation_results.csv", std::ios::out | std::ios::trunc);
    if (!csv.is_open()) {
        LOG_ERROR("ProtagonistEcologyRuntime: failed to open memory ablation csv");
        return 1;
    }
    csv << "task,variant,primary_metric,primary_metric_name,avg_fitness,best_fitness,survived_avg,avg_health_ratio,"
           "avg_hydration_ratio,drank_water_events_avg,dehydrated_avg,injured_avg,protagonist_attack_avg,protagonist_deaths_avg,"
           "deposits_avg,completed_worksites_avg,worksite_completion_events_avg,signal_emitters_avg,"
           "signal_emit_events_avg,signal_response_events_avg,signal_co_attendance_avg,"
           "signal_producer_count_avg,signal_listener_count_avg,signal_responder_count_avg,"
           "dnc_usage_mean_avg,dnc_read_peak_avg,"
           "credit_freeloader_ratio,credit_share_gini,credit_top_share_mean,"
           "credit_total_reward,credit_payout_count_avg,credit_source_count_avg\n";

    std::vector<MemoryAblationResultRow> rows;
    rows.reserve(memoryAblationTasks().size() * memoryAblationVariants().size());

    for (const auto task : memoryAblationTasks()) {
        if (stop_requested_.load()) {
            break;
        }

        auto task_route = configureMemoryAblationTask(base_route, task);
        if (protagonistSensoryDim(task_route) != protagonistSensoryDim(base_route)
            || task_route.protagonist.action_dim != base_route.protagonist.action_dim) {
            LOG_ERROR("ProtagonistEcologyRuntime: memory ablation task {} changed protagonist shape; base config does not match checkpoint-compatible full route",
                      memoryAblationTaskName(task));
            return 1;
        }
        task_route.compute.agent_decision_threads = resolveAgentDecisionThreads(
            task_route.compute.agent_decision_threads,
            available_threads,
            1);
        auto population = createEvaluationPopulationFromConfig(config_, task_route);
        std::unordered_set<GenomeId> protagonist_genome_ids;
        protagonist_genome_ids.reserve(population.size());
        for (const auto& genome : population) {
            if (genome != nullptr) {
                protagonist_genome_ids.insert(genome->id());
            }
        }

        for (const auto& variant : memoryAblationVariants()) {
            if (stop_requested_.load()) {
                break;
            }

            auto params = configureMemoryAblationTaskParams(config_, task);
            applyMemoryAblationVariant(params, variant);
            MemoryAblationAggregate aggregate;

            for (std::size_t episode = 0; episode < settings.episodes_per_task; ++episode) {
                auto episode_route = task_route;
                episode_route.random_seed = base_route.random_seed
                    + static_cast<std::uint32_t>(static_cast<std::size_t>(task) * 1000u)
                    + static_cast<std::uint32_t>(episode * 131u + 17u);

                ChopTreeCapability::resetCounters();
                CraftSpearCapability::resetCounters();
                ProtagonistHuntCapability::resetCounters();
                ThrowCarriedObjectCapability::resetCounters();

                auto world = createBootstrapWorld(episode_route);
                std::uint64_t next_agent_id = 1;
                seedBootstrapPopulation(*world, episode_route, next_agent_id, &population);

                std::unique_ptr<ProtagonistBatchedDenseRunner> episode_runner;
                if (episode_route.compute.protagonist_batched_dense_enabled) {
                    const auto backend = episode_route.compute.protagonist_batched_dense_force_cpu
                                            ? ProtagonistBatchedDenseRunner::Backend::kCpu
                                            : ProtagonistBatchedDenseRunner::Backend::kAuto;
                    episode_runner = std::make_unique<ProtagonistBatchedDenseRunner>(backend);
                    installBatchedDenseHook(*world, episode_route, *episode_runner);
                }

                auto* agent_layer = world->getLayer<AgentLayer>();
                if (agent_layer == nullptr) {
                    LOG_ERROR("ProtagonistEcologyRuntime: memory ablation world missing AgentLayer");
                    return 1;
                }

                std::unordered_set<AgentId> protagonist_agent_ids;
                protagonist_agent_ids.reserve(population.size());
                for (const auto* agent : agent_layer->agents()) {
                    if (agent != nullptr && protagonist_genome_ids.contains(agent->genomeId())) {
                        protagonist_agent_ids.insert(agent->id());
                    }
                }

                MemoryAblationEpisodeProbe probe;
                const auto sub_attack = world->eventBus().subscribe(
                    events::EventType::AgentAttacked,
                    [&](const events::Event& event) {
                        const auto& payload = event.payloadAs<events::AgentAttacked>();
                        if (protagonist_agent_ids.contains(payload.victim)) {
                            ++probe.protagonist_attack_events;
                        }
                    });
                const auto sub_died = world->eventBus().subscribe(
                    events::EventType::AgentDied,
                    [&](const events::Event& event) {
                        const auto& payload = event.payloadAs<events::AgentDied>();
                        if (protagonist_agent_ids.contains(payload.id)) {
                            ++probe.protagonist_deaths;
                        }
                    });
                const auto sub_signal = world->eventBus().subscribe(
                    events::EventType::AgentEmittedSignal,
                    [&](const events::Event& event) {
                        const auto& payload = event.payloadAs<events::AgentEmittedSignal>();
                        if (protagonist_agent_ids.contains(payload.id)) {
                            ++probe.signal_emit_events;
                        }
                    });

                std::unique_ptr<TraceRecorder> trace_recorder;
                if (settings.trace_enabled) {
                    TraceRecorderConfig trace_config;
                    trace_config.enabled = true;
                    trace_config.events_enabled = true;
                    trace_config.agents_enabled = true;
                    trace_config.world_enabled = true;
                    trace_config.agent_interval = 5;
                    trace_config.world_interval = 5;
                    trace_recorder = std::make_unique<TraceRecorder>(
                        *world,
                        run_dir / "trace" / std::string(memoryAblationTaskName(task)) / std::string(variant.name)
                            / ("episode_" + std::to_string(episode)),
                        episode_route,
                        trace_config,
                        0,
                        episode);
                }

                BehaviorAccumulator episode_behavior;
                const std::vector<BackgroundSpecies> no_background_species;
                CreditFairnessMetrics episode_fairness;
                // D-044: ablation runs route per-payout lineage CSVs into
                // their own run_dir (<run_dir>/_credit_log.csv etc.). The
                // 200 MB per-file ceiling enforced by CreditLedger /
                // CommunicationMetrics / the inline signal-debug guard
                // backstops any future runaway growth.
                evaluatePopulation(*world,
                                   episode_route,
                                   params,
                                   population,
                                   no_background_species,
                                   episode_behavior,
                                   stop_requested_,
                                   trace_recorder.get(),
                                   &episode_fairness,
                                   /*debug_csv_dir=*/run_dir);
                world->eventBus().unsubscribe(sub_signal);
                world->eventBus().unsubscribe(sub_died);
                world->eventBus().unsubscribe(sub_attack);

                mergeBehaviorAccumulator(aggregate.behavior, episode_behavior);
                aggregate.protagonist_attack_events += probe.protagonist_attack_events;
                aggregate.protagonist_deaths += probe.protagonist_deaths;
                aggregate.signal_emit_events += probe.signal_emit_events;
                accumulateGenomeFitness(*world, population, aggregate.fitness_sum);

                if (const auto* survival = world->getLayer<SurvivalStatusLayer>(); survival != nullptr) {
                    aggregate.avg_health_ratio_sum += survival->averageHealthRatio();
                    aggregate.avg_hydration_ratio_sum += survival->averageHydrationRatio();
                    aggregate.dehydrated_agents_sum += survival->dehydratedCount();
                    aggregate.injured_agents_sum += survival->injuredCount();
                } else {
                    aggregate.avg_health_ratio_sum += 1.0;
                    aggregate.avg_hydration_ratio_sum += 1.0;
                }

                // A2.4: accumulate fairness only over episodes with payouts
                // (otherwise an empty episode injects 0 freeloader_ratio /
                // 0 share_gini and would dilute the signal).
                if (episode_fairness.payout_count > 0) {
                    aggregate.credit_freeloader_ratio_sum += episode_fairness.freeloader_ratio;
                    aggregate.credit_share_gini_sum       += episode_fairness.share_gini;
                    aggregate.credit_top_share_mean_sum   += episode_fairness.top_share_mean;
                    ++aggregate.credit_episodes_with_payouts;
                }
                aggregate.credit_total_reward_sum  += episode_fairness.total_reward;
                aggregate.credit_payout_count_sum  += episode_fairness.payout_count;
                aggregate.credit_source_count_sum  += episode_fairness.source_count;
            }

            const auto evaluated = collectEvaluated(population, aggregate.fitness_sum, settings.episodes_per_task);
            const auto stats = computeStats(evaluated);
            MemoryAblationResultRow row;
            row.task = task;
            row.variant = std::string(variant.name);
            row.avg_fitness = stats.avg_fitness;
            row.best_fitness = stats.best_fitness;
            row.survived_avg = averagePerEpisode(static_cast<double>(aggregate.behavior.survived_protagonists), settings.episodes_per_task);
            row.avg_health_ratio = averagePerEpisode(aggregate.avg_health_ratio_sum, settings.episodes_per_task);
            row.avg_hydration_ratio = averagePerEpisode(aggregate.avg_hydration_ratio_sum, settings.episodes_per_task);
            row.drank_water_events_avg = averagePerEpisode(static_cast<double>(aggregate.behavior.drank_water_events), settings.episodes_per_task);
            row.dehydrated_avg = averagePerEpisode(static_cast<double>(aggregate.dehydrated_agents_sum), settings.episodes_per_task);
            row.injured_avg = averagePerEpisode(static_cast<double>(aggregate.injured_agents_sum), settings.episodes_per_task);
            row.protagonist_attack_avg = averagePerEpisode(static_cast<double>(aggregate.protagonist_attack_events), settings.episodes_per_task);
            row.protagonist_deaths_avg = averagePerEpisode(static_cast<double>(aggregate.protagonist_deaths), settings.episodes_per_task);
            row.deposits_avg = averagePerEpisode(static_cast<double>(aggregate.behavior.deposits_total), settings.episodes_per_task);
            row.completed_worksites_avg = averagePerEpisode(static_cast<double>(aggregate.behavior.completed_worksites), settings.episodes_per_task);
            row.worksite_completion_events_avg = averagePerEpisode(static_cast<double>(aggregate.behavior.worksite_completion_events), settings.episodes_per_task);
            row.signal_emitters_avg = averagePerEpisode(static_cast<double>(aggregate.behavior.signal_emits), settings.episodes_per_task);
            row.signal_emit_events_avg = averagePerEpisode(static_cast<double>(aggregate.signal_emit_events), settings.episodes_per_task);
            row.signal_response_events_avg = averagePerEpisode(static_cast<double>(aggregate.behavior.signal_response_events), settings.episodes_per_task);
            row.signal_co_attendance_avg = averagePerEpisode(static_cast<double>(aggregate.behavior.signal_co_attendance), settings.episodes_per_task);
            row.signal_producer_count_avg = averagePerEpisode(static_cast<double>(aggregate.behavior.signal_producer_count), settings.episodes_per_task);
            row.signal_listener_count_avg = averagePerEpisode(static_cast<double>(aggregate.behavior.signal_listener_count), settings.episodes_per_task);
            row.signal_responder_count_avg = averagePerEpisode(static_cast<double>(aggregate.behavior.signal_responder_count), settings.episodes_per_task);
            row.dnc_usage_mean_avg = aggregate.behavior.dnc_samples > 0
                ? aggregate.behavior.dnc_usage_mean_sum / static_cast<double>(aggregate.behavior.dnc_samples)
                : 0.0;
            row.dnc_read_peak_avg = aggregate.behavior.dnc_samples > 0
                ? aggregate.behavior.dnc_read_peak_sum / static_cast<double>(aggregate.behavior.dnc_samples)
                : 0.0;
            // A2.4: average fairness across episodes with payouts only.
            // total_reward / payout_count / source_count are averaged over
            // episodes_per_task (these are sums, divide-by-0 not possible).
            const double eps_with_pay = static_cast<double>(aggregate.credit_episodes_with_payouts);
            row.credit_freeloader_ratio = eps_with_pay > 0.0
                ? aggregate.credit_freeloader_ratio_sum / eps_with_pay : 0.0;
            row.credit_share_gini = eps_with_pay > 0.0
                ? aggregate.credit_share_gini_sum / eps_with_pay : 0.0;
            row.credit_top_share_mean = eps_with_pay > 0.0
                ? aggregate.credit_top_share_mean_sum / eps_with_pay : 0.0;
            row.credit_total_reward = averagePerEpisode(aggregate.credit_total_reward_sum, settings.episodes_per_task);
            row.credit_payout_count_avg = averagePerEpisode(static_cast<double>(aggregate.credit_payout_count_sum), settings.episodes_per_task);
            row.credit_source_count_avg = averagePerEpisode(static_cast<double>(aggregate.credit_source_count_sum), settings.episodes_per_task);
            rows.push_back(row);

            csv << memoryAblationTaskName(row.task) << ','
                << row.variant << ','
                << primaryMetricValue(row) << ','
                << primaryMetricName(row.task) << ','
                << row.avg_fitness << ','
                << row.best_fitness << ','
                << row.survived_avg << ','
                << row.avg_health_ratio << ','
                << row.avg_hydration_ratio << ','
                << row.drank_water_events_avg << ','
                << row.dehydrated_avg << ','
                << row.injured_avg << ','
                << row.protagonist_attack_avg << ','
                << row.protagonist_deaths_avg << ','
                << row.deposits_avg << ','
                << row.completed_worksites_avg << ','
                << row.worksite_completion_events_avg << ','
                << row.signal_emitters_avg << ','
                << row.signal_emit_events_avg << ','
                << row.signal_response_events_avg << ','
                << row.signal_co_attendance_avg << ','
                << row.signal_producer_count_avg << ','
                << row.signal_listener_count_avg << ','
                << row.signal_responder_count_avg << ','
                << row.dnc_usage_mean_avg << ','
                << row.dnc_read_peak_avg << ','
                << row.credit_freeloader_ratio << ','
                << row.credit_share_gini << ','
                << row.credit_top_share_mean << ','
                << row.credit_total_reward << ','
                << row.credit_payout_count_avg << ','
                << row.credit_source_count_avg << '\n';
            csv.flush();
        }
    }

    std::ofstream md(run_dir / "memory_ablation_summary.md", std::ios::out | std::ios::trunc);
    if (md.is_open()) {
        md << "## Memory Ablation Fixed-Task Summary\n\n";
        md << "| task | variant | primary metric | delta vs baseline | avg fitness | survived | hydration | attacks | deposits | worksite events | signal co-attend |\n";
        md << "|---|---|---|---|---|---|---|---|---|---|---|\n";
        for (const auto task : memoryAblationTasks()) {
            double baseline = 0.0;
            bool have_baseline = false;
            for (const auto& row : rows) {
                if (row.task == task && row.variant == "baseline") {
                    baseline = primaryMetricValue(row);
                    have_baseline = true;
                    break;
                }
            }
            for (const auto& row : rows) {
                if (row.task != task) {
                    continue;
                }
                const double metric = primaryMetricValue(row);
                const double delta = have_baseline ? metric - baseline : 0.0;
                md << "| " << memoryAblationTaskName(row.task)
                   << " | " << row.variant
                   << " | " << primaryMetricName(row.task) << "=" << metric
                   << " | " << (have_baseline ? delta : 0.0)
                   << " | " << row.avg_fitness
                   << " | " << row.survived_avg
                   << " | " << row.avg_hydration_ratio
                   << " | " << row.protagonist_attack_avg
                   << " | " << row.deposits_avg
                   << " | " << row.worksite_completion_events_avg
                   << " | " << row.signal_co_attendance_avg
                   << " |\n";
            }
        }
        md << "\n";
        md << "> trace_enabled=" << (settings.trace_enabled ? "true" : "false")
           << ", episodes_per_task=" << settings.episodes_per_task << "\n";
    }

    LOG_INFO("ProtagonistEcologyRuntime: memory ablation run complete at {}", run_dir.string());
    return 0;
}

int ProtagonistEcologyRuntime::runTraining() {
    auto route = ProtagonistEcologyConfig::fromConfig(config_);
    auto params = loadTrainingParams(config_);
    // L2.7 v13: copy HRL goal-completion reward weights from route to
    // training params so the per-tick reward loop has them by value.
    params.goal_completion_rewards = route.goal_completion_rewards;
    if (params.generations == 0 || params.episode_duration_seconds <= 0.0 || params.substep_dt <= 0.0) {
        LOG_ERROR("ProtagonistEcologyRuntime: invalid training params generations={} episode_duration_seconds={} substep_dt={}",
                  params.generations,
                  params.episode_duration_seconds,
                  params.substep_dt);
        return 1;
    }
    if (route.memory_trial.enabled) {
        const double required_episode_seconds = route.memory_trial.cue_duration_seconds
            + route.memory_trial.hold_duration_seconds
            + route.memory_trial.choice_deadline_seconds;
        if (params.episode_duration_seconds < required_episode_seconds) {
            LOG_ERROR("ProtagonistEcologyRuntime: memory_trial episode duration {} is shorter than cue + hold + choice deadline {}",
                      params.episode_duration_seconds,
                      required_episode_seconds);
            return 1;
        }
    }

    const std::size_t episodes_per_generation = std::max<std::size_t>(params.episodes_per_generation, 1);

    const std::size_t requested_threads = params.num_threads;
    const std::size_t hw_threads = std::max<std::size_t>(1u, std::thread::hardware_concurrency());
    const std::size_t available_threads = hw_threads > 1 ? hw_threads - 1 : 1;
    route.compute.agent_decision_threads = resolveAgentDecisionThreads(route.compute.agent_decision_threads,
                                                                       available_threads,
                                                                       episodes_per_generation);
    const std::size_t pool_size = resolveEpisodePoolSize(requested_threads,
                                                         available_threads,
                                                         episodes_per_generation,
                                                         route.compute.agent_decision_threads);
    runtime::EvaluationPool evaluation_pool(pool_size);

    const auto run_dir = makeRunDir(config_);
    LOG_INFO("ProtagonistEcologyRuntime: training initialize (config={}, run_dir={}, episodes_per_generation={}, pool_threads={}, agent_decision_threads={}, protagonist_dense_gpu={})",
             config_.path().string(),
             run_dir.string(),
             episodes_per_generation,
             pool_size,
             route.compute.agent_decision_threads,
             route.compute.protagonist_dense_gpu_enabled);

    const auto trace_config = loadTraceRecorderConfig(config_);
    SelfAdaptiveSigma protagonist_self_adaptive{};
    protagonist_self_adaptive.enabled = params.mutation_self_adaptive;
    protagonist_self_adaptive.initial_sigma = params.mutation_initial_sigma;
    protagonist_self_adaptive.learning_rate = params.mutation_sigma_learning_rate;
    protagonist_self_adaptive.sigma_min = params.mutation_sigma_min;
    protagonist_self_adaptive.sigma_max = params.mutation_sigma_max;
    if (params.mutation_self_adaptive) {
        LOG_INFO("ProtagonistEcologyRuntime: P0 self-adaptive mutation enabled (initial_sigma={}, lr={}, sigma in [{}, {}])",
                 params.mutation_initial_sigma, params.mutation_sigma_learning_rate,
                 params.mutation_sigma_min, params.mutation_sigma_max);
    }

    ProtagonistEvolution evolution(
        params.elite_ratio,
        params.tournament_size,
        params.weight_perturb_rate,
        params.weight_reset_rate,
        params.weight_perturb_sigma,
        route.random_seed + 5000,
        protagonist_self_adaptive,
        route.compute.protagonist_recurrent_cfc_action_feedback_enabled ? params.action_feedback_mutation_rate_scale : 1.0,
        route.compute.protagonist_recurrent_cfc_action_feedback_enabled ? params.action_feedback_mutation_sigma_scale : 1.0);

    auto make_neat_evolution = [&](std::uint32_t seed_offset) {
        auto neat = std::make_unique<NeatEvolution>(
            params.elite_ratio,
            params.tournament_size,
            params.weight_perturb_rate,
            params.weight_reset_rate,
            params.neat_add_node_rate,
            params.neat_add_connection_rate,
            params.neat_toggle_connection_rate,
            params.neat_add_modulatory_rate,
            params.weight_perturb_sigma,
            params.neat_compatibility_threshold,
            1.0, 1.0, 0.4,
            0.1f, 5.0f,
            route.random_seed + seed_offset);
        // P1: opt the background species into target-species-driven, bounded
        // threshold control. No-op (legacy band) when target_species_count == 0.
        neat->configureSpeciation(params.neat_target_species_count,
                                  params.neat_compat_adjustment_rate,
                                  params.neat_compat_threshold_min,
                                  params.neat_compat_threshold_max);
        return neat;
    };

    const auto resolved_slots = resolveBackgroundSlots(route);
    const std::size_t background_input_dim = backgroundSensoryDim(route);
    std::mt19937 init_rng(route.random_seed + 33333);

    struct SpeciesContext {
        std::size_t slot_index{0};
        std::size_t configured_count{0};
        SpeciesArchetype archetype;
        std::unique_ptr<NeatEvolution> evolution;
        std::vector<std::unique_ptr<IGenome>> population;
    };
    std::vector<SpeciesContext> species_contexts;
    species_contexts.reserve(std::count_if(
        resolved_slots.begin(),
        resolved_slots.end(),
        [](const ResolvedBackgroundSlot& slot) { return slot.count > 0; }));

    constexpr std::uint64_t kIdStride = 100000ULL;
    std::uint32_t evolution_seed_offset = 11111;
    for (std::size_t slot_idx = 0; slot_idx < resolved_slots.size(); ++slot_idx) {
        const auto& slot = resolved_slots[slot_idx];
        if (slot.count == 0) {
            continue;
        }
        SpeciesContext ctx;
        ctx.slot_index = slot_idx;
        ctx.configured_count = slot.count;
        ctx.archetype = slot.archetype;
        ctx.evolution = make_neat_evolution(evolution_seed_offset);
        evolution_seed_offset += 13371;
        species_contexts.push_back(std::move(ctx));
    }

    std::vector<std::unique_ptr<IGenome>> population;
    std::size_t start_generation = 0;
    double best_fitness_seen = -std::numeric_limits<double>::infinity();
    std::size_t best_constructor_count_seen = 0;
    // When resuming a full checkpoint, this points at that checkpoint's
    // triple_world snapshot subdir so the TripleWorldRuntime can restore
    // its borderland/main pools below (empty otherwise = fresh start).
    std::filesystem::path resume_triple_world_dir;
    const auto checkpoint_path = config_.getOr<std::string>("runtime.resume_checkpoint_path", "");
    if (checkpoint_path.empty()) {
        const auto protagonist_genome_path = config_.getOr<std::string>("runtime.protagonist_genome_path", "");
        const bool fresh_random_population = protagonist_genome_path.empty();
        population = fresh_random_population
            ? createInitialPopulation(route)
            : createPopulationFromGenomeFile(route, protagonist_genome_path);
        // P0: seed a random population's self-adaptive sigma from config. Loaded
        // genomes keep their already-evolved sigma, matching checkpoint resume.
        if (params.mutation_self_adaptive && fresh_random_population) {
            for (auto& genome : population) {
                if (auto* pg = dynamic_cast<ProtagonistGenome*>(genome.get())) {
                    pg->setMutationSigma(static_cast<float>(params.mutation_initial_sigma));
                }
            }
        }
        for (auto& ctx : species_contexts) {
            const auto output_dim = backgroundOutputDim(ctx.archetype, &route);
            const std::uint64_t id_base = static_cast<std::uint64_t>(ctx.slot_index + 1) * kIdStride + 1ULL;
            ctx.population = createInitialNeatPopulation(
                ctx.configured_count,
                background_input_dim,
                output_dim,
                GenomeId{id_base},
                ctx.evolution->innovationTracker(),
                init_rng);
        }
    } else {
        const auto checkpoint_dir = std::filesystem::path(checkpoint_path);
        if (auto checkpoint = tryLoadTrainingCheckpoint(route, checkpoint_dir, resolved_slots); checkpoint.has_value()) {
            population = std::move(checkpoint->protagonist_population);
            evolution.importState(checkpoint->protagonist_evolution_state);
            start_generation = checkpoint->start_generation;
            best_fitness_seen = checkpoint->best_fitness_seen;
            if (checkpoint->background_species.size() != species_contexts.size()) {
                throw std::runtime_error("checkpoint background species count does not match initialized species contexts");
            }
            for (std::size_t i = 0; i < species_contexts.size(); ++i) {
                if (species_contexts[i].archetype != checkpoint->background_species[i].archetype) {
                    throw std::runtime_error("checkpoint background species order does not match current scenario");
                }
                species_contexts[i].population = std::move(checkpoint->background_species[i].population);
                species_contexts[i].evolution->importState(checkpoint->background_species[i].evolution_state);
            }
            copyIfExists(checkpoint_dir / "best_genome_overall.bin", run_dir / "best_genome_overall.bin");
            copyIfExists(checkpoint_dir / "best_genome_latest.bin", run_dir / "best_genome_latest.bin");
            copyIfExists(checkpoint_dir / "best_constructor_overall.bin", run_dir / "best_constructor_overall.bin");
            copyIfExists(checkpoint_dir / "best_constructor_latest.bin", run_dir / "best_constructor_latest.bin");
            resume_triple_world_dir = checkpoint_dir / "triple_world";
            LOG_INFO("ProtagonistEcologyRuntime: resumed full checkpoint from {} (generation={} protagonist_count={} background_species={})",
                     checkpoint_path,
                     start_generation,
                     population.size(),
                     species_contexts.size());
        } else {
            population = loadProtagonistCheckpointPopulation(route, checkpoint_dir);
            for (auto& ctx : species_contexts) {
                const auto output_dim = backgroundOutputDim(ctx.archetype, &route);
                const std::uint64_t id_base = static_cast<std::uint64_t>(ctx.slot_index + 1) * kIdStride + 1ULL;
                ctx.population = createInitialNeatPopulation(
                    ctx.configured_count,
                    background_input_dim,
                    output_dim,
                    GenomeId{id_base},
                    ctx.evolution->innovationTracker(),
                    init_rng);
            }
            copyIfExists(checkpoint_dir / "best_genome_overall.bin", run_dir / "best_genome_overall.bin");
            copyIfExists(checkpoint_dir / "best_genome_latest.bin", run_dir / "best_genome_latest.bin");
            copyIfExists(checkpoint_dir / "best_constructor_overall.bin", run_dir / "best_constructor_overall.bin");
            copyIfExists(checkpoint_dir / "best_constructor_latest.bin", run_dir / "best_constructor_latest.bin");
            LOG_INFO("ProtagonistEcologyRuntime: resumed protagonist population count={} from {}",
                     population.size(),
                     checkpoint_path);
            LOG_WARN("ProtagonistEcologyRuntime: checkpoint_state.toml missing; falling back to protagonist-only resume with fresh background species");
        }
    }

    auto build_species_view = [&]() {
        std::vector<BackgroundSpecies> view;
        view.reserve(species_contexts.size());
        for (const auto& ctx : species_contexts) {
            BackgroundSpecies bs;
            bs.archetype = ctx.archetype;
            bs.population = &ctx.population;
            view.push_back(bs);
        }
        return view;
    };

    // ---------------- CSV setup ----------------
    std::ofstream evolution_metrics(run_dir / "evolution.csv", std::ios::out | std::ios::trunc);
    if (!evolution_metrics.is_open()) {
        LOG_ERROR("ProtagonistEcologyRuntime: failed to open evolution metrics output file");
        return 1;
    }
    evolution_metrics << "generation,min_fitness,avg_fitness,best_fitness";
    for (const auto& ctx : species_contexts) {
        const auto name = std::string(speciesArchetypeName(ctx.archetype));
        evolution_metrics << ',' << name << "_avg," << name << "_best";
    }
    evolution_metrics << '\n';

    std::ofstream fitness_csv(run_dir / "fitness.csv", std::ios::out | std::ios::trunc);
    // L2.8 v14 ME-NEAT: extra columns for the quality-diversity archive.
    // me_coverage = number of filled cells / max cells (0..1); me_qd_score
    // = sum of cell elite fitnesses; me_max_fitness = best cell elite
    // fitness. When me_neat_enabled=false these columns are 0 / 0 / 0.
    fitness_csv << "generation,min_fitness,avg_fitness,best_fitness,me_coverage,me_qd_score,me_max_fitness\n";

    std::ofstream behavior_csv(run_dir / "protagonist_behaviors.csv", std::ios::out | std::ios::trunc);
    if (!behavior_csv.is_open()) {
        LOG_ERROR("ProtagonistEcologyRuntime: failed to open protagonist behaviors output file");
        return 1;
    }
    behavior_csv << "generation,episodes,total_protagonists,survived_protagonists,deposits_total,deposits_stick,deposits_stone,"
                 << "worksite_material_deposits_total,worksite_material_deposits_stick,worksite_material_deposits_stone,"
                 << "storage_material_deposits_total,storage_material_deposits_stick,storage_material_deposits_stone,"
                 << "storage_retrievals_total,storage_retrievals_stick,storage_retrievals_stone,"
                 << "storage_forwarded_deposits_total,storage_forwarded_deposits_stick,storage_forwarded_deposits_stone,"
                 << "cooperative_teams_formed_total,cooperative_worksite_deliveries_total,cooperative_delivery_participations_total,cooperative_team_seconds,"
                 << "cooperative_closest_worksite_distance,cooperative_target_inside_seconds,cooperative_blocked_inside_seconds,cooperative_no_valid_target_seconds,"
                 << "cooperative_transport_progress_distance,cooperative_transport_progress_events,"
                 << "cooperative_initial_worksite_distance_mean,cooperative_net_progress_distance,cooperative_net_progress_teams,cooperative_alignment_mean,"
                 << "completed_worksites,worksite_completion_events,active_fires,chop_attempts,chop_successes,"
                 << "craft_attempts,craft_successes,throw_attempts,throw_hits,hunt_attempts,hunt_successes,"
                 << "drank_water_events,signal_emits,signal_response_events,signal_co_attendance,cooperative_co_presence_seconds,"
                 << "reward_survival,reward_food,reward_intrinsic,reward_approach,reward_goal_completion,reward_drive,"
                 << "reward_combat,reward_construction,reward_communication,reward_social,reward_hunt_credit,"
                 << "dnc_usage_mean_avg,dnc_write_peak_avg,dnc_read_peak_avg,dnc_precedence_peak_avg,dnc_samples\n";

    std::ofstream species_csv(run_dir / "species_metrics.csv", std::ios::out | std::ios::trunc);
    if (!species_csv.is_open()) {
        LOG_ERROR("ProtagonistEcologyRuntime: failed to open species metrics output file");
        return 1;
    }
    species_csv << "generation,species,population,avg_fitness,best_fitness,min_fitness,avg_complexity\n";

    std::ofstream species_spatial_csv(run_dir / "species_spatial_metrics.csv", std::ios::out | std::ios::trunc);
    if (!species_spatial_csv.is_open()) {
        LOG_ERROR("ProtagonistEcologyRuntime: failed to open species spatial metrics output file");
        return 1;
    }
    species_spatial_csv << "generation,species,samples,centroid_x,centroid_y,spatial_spread,occupancy_entropy,max_cell_fraction,corner_fraction\n";

    // L6 R3 stage 3 commit H: per-generation borderland pool metrics.
    // One row per (generation, archetype) once the triple-world pipeline
    // is active. Lets analysis scripts watch borderland evolve — pool
    // size growth, mean fitness drift, eval-count progression toward
    // borderland_min_continuity_gens, and per-period promoteBorderlandToMain
    // events. Empty pool rows are skipped to avoid noise in archetypes
    // that haven't been promoted yet. File is created unconditionally
    // (just stays empty when TripleWorld is off).
    std::ofstream borderland_csv(run_dir / "borderland_metrics.csv", std::ios::out | std::ios::trunc);
    borderland_csv << "generation,archetype,pool_size,mean_fitness,max_fitness,"
                   << "borderland_eval_count,promoted_to_main,culled,"
                   << "node_count_avg,connection_count_avg\n";

    LOG_INFO("ProtagonistEcologyRuntime: training with {} background species: {}",
             species_contexts.size(),
             [&]() {
                 std::string s;
                 for (const auto& ctx : species_contexts) {
                     if (!s.empty()) s += ", ";
                     s += std::string(speciesArchetypeName(ctx.archetype)) + ":" + std::to_string(ctx.population.size());
                 }
                 return s;
             }());

    // L2.6 v12 (ACCEL): rolling per-template regret EMA. regret_score[i]
    // is updated each generation from (best_in_episodes - avg_in_episodes)
    // for episodes that ran under template i. High regret = "agent
    // almost solves it" -> upweighted in the next generation's sampling.
    std::vector<float> template_regret_score(route.task_templates.size(), 0.0f);

    // L6 R2 stage 2: in-process TripleWorldRuntime. Owns the borderland
    // and main_world NEAT pool slots; the sandbox slot is left empty
    // because the live sandbox state is the runtime's own `population`
    // and `species_contexts[i].population`. At end of every generation
    // we top-K promote from those into triple_world.borderland(); every
    // borderland_to_main_period_gens we top-K promote from borderland
    // into triple_world.mainWorld() using the stashed fitnesses. No
    // disk persistence yet (deferred to stage 3).
    TripleWorldRuntime triple_world;
    const auto& tw_cfg = route.triple_world;

    // L6 R3 stage 4 (LAYER6_THREE_WORLDS_SPEC § 1.3 + § 2.5,
    // PRODUCTION_WORLD_LIFECYCLE_SPEC invariant #1): persistent
    // main-world host. Built lazily so that legacy training configs
    // (main_world_continuous_tick_enabled=false, the default) pay
    // zero cost. When enabled, the host owns one World2D that is
    // NEVER destroyed across generations; the loop below ticks it
    // by main_world_ticks_per_generation * main_world_tick_dt_seconds
    // of simulated time at the end of every sandbox generation,
    // accumulating physics state forever in memory.
    //
    // Disk serialization of the host's World2D state is explicitly
    // out of scope (spec § 6 priority 3, deferred). The existing
    // MainWorldPersistence path that round-trips genome pools is
    // unaffected.
    std::unique_ptr<MainWorldHost> main_world_host;
    if (tw_cfg.main_world_continuous_tick_enabled) {
        main_world_host = std::make_unique<MainWorldHost>(route);
        spdlog::info("MainWorldHost: enabled (ticks_per_gen={}, dt_seconds={:.3f})",
                     tw_cfg.main_world_ticks_per_generation,
                     tw_cfg.main_world_tick_dt_seconds);
    }

    // Stone Bootstrap commit 2: per-archetype curriculum unlock state
    // carried across episodes. Slot 0 = protagonist (only one we
    // currently care about); slots 1-8 reserved for background
    // archetypes if we ever extend NurseryProgressionLayer to them.
    // Default-constructed all false; toml gate decides whether the
    // runtime actually injects/merges (default off = legacy behavior).
    std::array<ArchetypeProgressionState, 9> archetype_progression{};
    const bool curriculum_persist = route.curriculum.archetype_progression_persistence_enabled;
    if (curriculum_persist) {
        spdlog::info("Curriculum: archetype_progression_persistence enabled (5 monotonic unlocks per archetype carried across episodes)");
    }
    if (tw_cfg.enabled) {
        spdlog::info("TripleWorldRuntime: enabled (top_k_protag/gen={}, top_k_bg/gen={}, "
                     "border->main every {} gen)",
                     tw_cfg.top_k_protagonist_per_gen,
                     tw_cfg.top_k_background_per_gen,
                     tw_cfg.borderland_to_main_period_gens);

        // L6 R2 stage 3 commit 2: pool-only snapshot resume. If
        // persist_dir is set and contains a manifest, load borderland +
        // main_world pools before the training loop starts so they
        // accumulate ACROSS runs.
        if (!tw_cfg.persist_dir.empty()) {
            MainWorldSnapshotMetadata loaded_meta;
            if (MainWorldPersistence::load(
                    std::filesystem::path(tw_cfg.persist_dir),
                    triple_world, &loaded_meta)) {
                std::size_t border_total = 0;
                for (const auto& p : triple_world.borderland().pools_by_archetype) {
                    border_total += p.genomes.size();
                }
                std::size_t main_total = 0;
                for (const auto& p : triple_world.mainWorld().pools_by_archetype) {
                    main_total += p.genomes.size();
                }
                spdlog::info("TripleWorldRuntime: loaded snapshot from {} (border={} main={} "
                             "scenario='{}' snapshot_id={} gens_elapsed={})",
                             tw_cfg.persist_dir, border_total, main_total,
                             loaded_meta.scenario_name, loaded_meta.snapshot_id,
                             loaded_meta.generations_elapsed);
                // Stone Bootstrap commit 3: restore archetype curriculum
                // unlock state from the snapshot metadata if present.
                // Only does anything when the curriculum gate is on AND
                // the snapshot was written by a build that included the
                // progression field (legacy snapshots have empty arrays).
                if (curriculum_persist && !loaded_meta.archetype_progression.empty()) {
                    const std::size_t n = std::min(loaded_meta.archetype_progression.size(),
                                                   archetype_progression.size());
                    for (std::size_t a = 0; a < n; ++a) {
                        // OR-merge so any existing in-memory progress
                        // (default-false at startup, but still defensive)
                        // doesn't get clobbered by a stale-false snapshot.
                        const auto& s = loaded_meta.archetype_progression[a];
                        archetype_progression[a].first_fire_ignited   = archetype_progression[a].first_fire_ignited   || s.first_fire_ignited;
                        archetype_progression[a].worksite_unlocked    = archetype_progression[a].worksite_unlocked    || s.worksite_unlocked;
                        archetype_progression[a].stone_unlocked       = archetype_progression[a].stone_unlocked       || s.stone_unlocked;
                        archetype_progression[a].heavy_unlocked       = archetype_progression[a].heavy_unlocked       || s.heavy_unlocked;
                        archetype_progression[a].second_fire_ignited  = archetype_progression[a].second_fire_ignited  || s.second_fire_ignited;
                    }
                    spdlog::info("Curriculum: loaded {} archetype progression states from snapshot", n);
                }
            } else {
                spdlog::info("TripleWorldRuntime: persist_dir='{}' has no manifest "
                             "(or it is unparseable) - starting fresh",
                             tw_cfg.persist_dir);
            }
        }

        // Full-resume: if we resumed from a training checkpoint that
        // carries a triple_world snapshot, restore the borderland +
        // main_world pools (and curriculum unlock state) from it so the
        // resumed run reproduces the evolved triple-world state bit for
        // bit instead of re-seeding from an empty pool. This is
        // independent of persist_dir (the optional cross-run
        // accumulator); the checkpoint snapshot is the authoritative
        // per-generation state for resume.
        if (!resume_triple_world_dir.empty()
            && std::filesystem::exists(resume_triple_world_dir / "main_world_manifest.json")) {
            MainWorldSnapshotMetadata ckpt_meta;
            if (MainWorldPersistence::load(resume_triple_world_dir, triple_world, &ckpt_meta)) {
                std::size_t border_total = 0;
                for (const auto& p : triple_world.borderland().pools_by_archetype) {
                    border_total += p.genomes.size();
                }
                std::size_t main_total = 0;
                for (const auto& p : triple_world.mainWorld().pools_by_archetype) {
                    main_total += p.genomes.size();
                }
                spdlog::info("TripleWorldRuntime: resumed triple_world snapshot from checkpoint {} (border={} main={})",
                             resume_triple_world_dir.string(), border_total, main_total);
                // L6 R3 follow-up (KNOWN LIMITATION): restoring the
                // borderland/main pools + curriculum gets a resumed
                // triple_world run *close* to the original, but it is NOT yet
                // bit-identical. The per-generation borderland eval / promote /
                // cull / extinction-rescue path plus in-world background
                // reproduction consume runtime-level state that is not captured
                // in evolution.exportState() (a hidden runtime RNG / counter is
                // the prime suspect), so a resumed gen N+1 diverges from a
                // straight run's gen N+1. The authoritative determinism
                // guarantee for triple_world runs therefore remains
                // deterministic replay (adt=1, fixed seed) from gen0 -- a
                // resumed run is a fast warm-start, not a bit-exact continuation.
                spdlog::warn("TripleWorldRuntime: triple_world resume restores pools+curriculum but is NOT "
                             "bit-identical to a straight run (per-gen borderland/rescue + in-world reproduction "
                             "carry un-checkpointed runtime state). For exact reproducibility rely on deterministic "
                             "replay (adt=1, fixed seed) from gen0; treat this resume as a warm-start.");
                if (curriculum_persist && !ckpt_meta.archetype_progression.empty()) {
                    const std::size_t n = std::min(ckpt_meta.archetype_progression.size(),
                                                   archetype_progression.size());
                    for (std::size_t a = 0; a < n; ++a) {
                        const auto& s = ckpt_meta.archetype_progression[a];
                        archetype_progression[a].first_fire_ignited  = archetype_progression[a].first_fire_ignited  || s.first_fire_ignited;
                        archetype_progression[a].worksite_unlocked   = archetype_progression[a].worksite_unlocked   || s.worksite_unlocked;
                        archetype_progression[a].stone_unlocked      = archetype_progression[a].stone_unlocked      || s.stone_unlocked;
                        archetype_progression[a].heavy_unlocked      = archetype_progression[a].heavy_unlocked      || s.heavy_unlocked;
                        archetype_progression[a].second_fire_ignited = archetype_progression[a].second_fire_ignited || s.second_fire_ignited;
                    }
                    spdlog::info("Curriculum: restored {} archetype progression states from checkpoint snapshot", n);
                }
            } else {
                spdlog::warn("TripleWorldRuntime: checkpoint triple_world snapshot at {} failed to load; "
                             "resuming with fresh triple_world (resume will NOT be bit-identical)",
                             resume_triple_world_dir.string());
            }
        } else if (!resume_triple_world_dir.empty()) {
            spdlog::warn("TripleWorldRuntime: resumed checkpoint has no triple_world snapshot at {}; "
                         "borderland/main pools start empty (pre-snapshot checkpoint; resume will NOT "
                         "be bit-identical for triple_world runs)",
                         resume_triple_world_dir.string());
        }
    }

    if (route.allow_append_only_input_extension) {
        const std::size_t locked_input_dim = protagonistSensoryDim(route);
        auto grow_input_pool = [locked_input_dim, &route](WorldSlot& slot) {
            std::size_t grown = 0;
            for (auto& pool : slot.pools_by_archetype) {
                for (auto& genome : pool.genomes) {
                    auto* pg = dynamic_cast<ProtagonistGenome*>(genome.get());
                    if (pg != nullptr && pg->inputDim() < locked_input_dim) {
                        const bool input_was_extended = pg->extendInputDim(locked_input_dim);
                        seedExtendedActionFeedbackWeights(route, *pg, input_was_extended);
                        if (input_was_extended) {
                            ++grown;
                        }
                    }
                }
            }
            return grown;
        };
        const std::size_t grown_border = grow_input_pool(triple_world.borderland());
        const std::size_t grown_main = grow_input_pool(triple_world.mainWorld());
        if (grown_border + grown_main > 0) {
            spdlog::info("Append-only warmstart: extended {} borderland + {} main_world "
                         "protagonist pool genomes to input_dim={}",
                         grown_border, grown_main, locked_input_dim);
        }
    }

    // One-pot warmstart: grow resumed triple_world protagonist pool genomes to
    // the locked action_dim. Archetype 0 holds ProtagonistGenome (background
    // archetypes are NeatGenome and fail the dynamic_cast), so only protagonist
    // brains widen -- matching the main-population extend on load above, so that
    // every protagonist genome (main population, borderland, main_world, and
    // their future offspring) shares one action output width. New action columns
    // are zero-filled, leaving behavior identical; idempotent when a genome is
    // already at the target width. Without this, pool genomes resumed at the old
    // width build narrower brains than the capability stack expects and spam
    // "capability output slice overflow" at apply time.
    if (route.protagonist_unified_encoding_enabled) {
        const std::size_t locked_action_dim = route.protagonist.action_dim;
        auto grow_protagonist_pool = [locked_action_dim](WorldSlot& slot) {
            std::size_t grown = 0;
            for (auto& pool : slot.pools_by_archetype) {
                for (auto& genome : pool.genomes) {
                    auto* pg = dynamic_cast<ProtagonistGenome*>(genome.get());
                    if (pg != nullptr && pg->actionDim() < locked_action_dim
                        && pg->extendActionDim(locked_action_dim)) {
                        ++grown;
                    }
                }
            }
            return grown;
        };
        const std::size_t grown_border = grow_protagonist_pool(triple_world.borderland());
        const std::size_t grown_main = grow_protagonist_pool(triple_world.mainWorld());
        if (grown_border + grown_main > 0) {
            spdlog::info("One-pot warmstart: extended {} borderland + {} main_world "
                         "protagonist pool genomes to action_dim={}",
                         grown_border, grown_main, locked_action_dim);
        }
    }

    QualityDiversityArchive me_archive(route.me_neat_chops_bin_size,
                                       route.me_neat_workcraft_bin_size,
                                       route.me_neat_max_bins,
                                       route.me_neat_hunt_bin_size,
                                       route.me_neat_hunt_max_bins);
    std::map<QualityDiversityArchive::CellKey, std::unique_ptr<ProtagonistGenome>> me_archive_genomes;

    // P0 fix: try restoring ME archive from checkpoint first (preserves CVT
    // centroids + accumulated cell elites across warm-resume). Falls back to
    // fresh initCvt if no checkpoint archive is found.
    bool me_archive_restored = false;
    if (route.me_neat_enabled && !checkpoint_path.empty()) {
        const auto ckpt_archive_path = std::filesystem::path(checkpoint_path) / "me_archive.bin";
        // Hard gate: resuming without a serialized archive silently rebuilds an
        // empty archive under the *current* config geometry, which historically
        // destroyed accumulated coverage (me_cov 39/96 -> 3..8 within a few
        // gens). Refuse to start unless explicitly overridden.
        if (!std::filesystem::exists(ckpt_archive_path)) {
            const char* allow = std::getenv("PE_ALLOW_ARCHIVE_REBUILD");
            if (allow == nullptr || std::string(allow) != "1") {
                spdlog::error("FATAL: resume checkpoint '{}' has no me_archive.bin. "
                              "Resuming would rebuild an EMPTY archive with the current "
                              "config geometry and discard all accumulated coverage. "
                              "Set PE_ALLOW_ARCHIVE_REBUILD=1 to override deliberately.",
                              checkpoint_path);
                throw std::runtime_error("resume refused: me_archive.bin missing in checkpoint");
            }
            spdlog::warn("PE_ALLOW_ARCHIVE_REBUILD=1: resuming '{}' without me_archive.bin; "
                         "archive will be rebuilt empty.", checkpoint_path);
        }
        if (std::filesystem::exists(ckpt_archive_path) && !me_archive.loadFromFile(ckpt_archive_path)) {
            spdlog::error("FATAL: me_archive.bin exists in checkpoint '{}' but failed to load "
                          "(corrupt or incompatible format). Refusing to resume with an empty archive.",
                          checkpoint_path);
            throw std::runtime_error("resume refused: me_archive.bin load failed");
        }
        if (std::filesystem::exists(ckpt_archive_path)) {
            me_archive_restored = true;
            LOG_INFO("ME archive restored from checkpoint: coverage={}/{} qd={:.1f}",
                     me_archive.coverage(), me_archive.maxCells(), me_archive.qdScore());
            if (route.me_neat_lifetime_archive_enabled) {
                const auto me_genomes_dir = std::filesystem::path(checkpoint_path) / "me_archive_genomes";
                if (std::filesystem::exists(me_genomes_dir) && std::filesystem::is_directory(me_genomes_dir)) {
                    std::size_t loaded_me_genomes = 0;
                    for (const auto& entry : std::filesystem::directory_iterator(me_genomes_dir)) {
                        if (!entry.is_regular_file()) continue;
                        const auto fn = entry.path().filename().string();
                        if (fn.substr(0, 8) != "me_cell_" || fn.size() < 12) continue;
                        const auto dot = fn.rfind('.');
                        if (dot == std::string::npos) continue;
                        const auto key_str = fn.substr(8, dot - 8);
                        try {
                            const int cell_key = std::stoi(key_str);
                            auto genome = ProtagonistGenome::loadFromFile(entry.path());
                            if (genome) {
                                const std::size_t target_input_dim = protagonistSensoryDim(route);
                                if (route.allow_append_only_input_extension && genome->inputDim() < target_input_dim) {
                                    const bool input_was_extended = genome->extendInputDim(target_input_dim);
                                    seedExtendedActionFeedbackWeights(route, *genome, input_was_extended);
                                }
                                if (genome->inputDim() == target_input_dim) {
                                    me_archive_genomes[cell_key] = std::make_unique<ProtagonistGenome>(*genome);
                                    ++loaded_me_genomes;
                                } else {
                                    spdlog::warn("Skipping ME archive genome {} with incompatible input_dim {} != {}",
                                                 entry.path().string(), genome->inputDim(), target_input_dim);
                                }
                            }
                        } catch (...) {}
                    }
                    LOG_INFO("ME archive genomes restored: {} cell genomes loaded", loaded_me_genomes);
                }
            }
        }
    }
    if (!me_archive_restored && route.me_neat_enabled && route.me_neat_cvt_enabled) {
        me_archive.initCvt(route.me_neat_cvt_num_centroids,
                           route.me_neat_cvt_samples_per_centroid,
                           route.me_neat_cvt_kmeans_iters,
                           static_cast<std::uint32_t>(route.random_seed + 0x1A2B));
    }

    for (std::size_t generation = start_generation; generation < params.generations; ++generation) {
        if (stop_requested_.load()) {
            break;
        }

        // L2 GPU-decision profile: reset per-phase microsecond counters at the
        // start of each generation, then log the breakdown at the end of the
        // generation. See docx/STATUS.md s 4.5 and SPECIES_DIFFERENTIATION_SPEC.md
        // for context. Overhead is negligible (atomic add per scope).
        TrainingProfiler::instance().resetGeneration();
        const auto profile_gen_start = std::chrono::high_resolution_clock::now();

        // L2.6 v12: compute effective per-template weights for this generation
        // (combines base weight, ACCEL regret EMA, and SMT hard-tasks-first
        // difficulty boost). Empty when route.task_templates is empty.
        const auto effective_template_weights = computeEffectiveTemplateWeights(
            route.task_templates,
            template_regret_score,
            generation,
            route.task_template_dynamic_weight,
            route.task_template_hard_first_generations);

        std::unordered_map<GenomeId, double> fitness_sum;
        std::vector<std::unordered_map<GenomeId, double>> species_fitness_sum(species_contexts.size());
        BehaviorAccumulator behavior;

        // Reset capability counters once before all parallel episodes.
        // Counters are atomic, so concurrent increments are safe;
        // total at end represents sum across all episodes (same semantics as before).
        ChopTreeCapability::resetCounters();
        CraftSpearCapability::resetCounters();
        ProtagonistHuntCapability::resetCounters();
        ThrowCarriedObjectCapability::resetCounters();

        // Per-episode results (each worker writes to its own slot, no contention).
        struct EpisodeResult {
            std::unordered_map<GenomeId, double> fitness_sum;
            std::vector<std::unordered_map<GenomeId, double>> species_fitness_sum;
            BehaviorAccumulator behavior;
            // L2.6 v12: which task_template ran in this episode (-1 = none).
            // Used after generation to update template_regret_score.
            int template_idx = -1;
            // L2.8 v14 ME-NEAT: per-genome behavioural descriptor for this
            // episode (chop/build/craft/hunt/signal counts). Merged across
            // episodes into the generation-level archive after waitAll.
            std::unordered_map<GenomeId, BehaviorDescriptor> behavior_per_genome;
            std::unordered_map<GenomeId, std::size_t> worksite_materials_per_genome;
            // L1 #1 in-world reproduction → cross-episode NEAT pool. Drained
            // from this episode's PopulationLayer and grouped by background
            // species slot. Owning entries (genome_clone) are moved into
            // species_contexts[i].population during reproduce-prep so they
            // compete with the rest of the population the very next gen.
            struct EpisodeBorn {
                std::unique_ptr<IGenome> genome;
                double fitness = 0.0;
            };
            std::vector<std::vector<EpisodeBorn>> born_per_species;
        };
        std::vector<EpisodeResult> episode_results(episodes_per_generation);
        for (auto& r : episode_results) {
            r.species_fitness_sum.resize(species_contexts.size());
            r.born_per_species.resize(species_contexts.size());
        }

        // Submit each episode to the thread pool.
        for (std::size_t episode = 0; episode < episodes_per_generation; ++episode) {
            evaluation_pool.enqueue([&, episode]() {
                if (stop_requested_.load()) return;

                auto generation_route = route;
                // One-pot Phase C annealer: stamp the current evolution
                // generation onto the per-episode config so createProtagonist can
                // compute the annealed view-cone (difficulty = f(generation)).
                generation_route.current_generation = generation;
                generation_route.random_seed = route.random_seed
                    + static_cast<std::uint32_t>(generation * 9973 + 17)
                    + static_cast<std::uint32_t>(episode * 131);
                // L2.4 v2: per-episode task template selection. When
                // [[evolution.task_templates]] is non-empty in the toml,
                // each episode picks one (weighted) and applies its
                // overrides to a copy of route + params.
                // L2.6 v11 stable curriculum: when stable_within_generation
                // is true (default), all episodes within one generation
                // see the SAME template. Cross-generation NEAT selection
                // still cycles through templates over time, but the
                // neural net sees a stable env across the 6 episodes
                // it's evaluated on, so emergent behaviour (build/hunt/
                // co-presence) has time to crystallise. Setting it
                // false restores v10 per-episode resampling.
                TrainingParams episode_params = params;
                const std::size_t template_episode_idx =
                    route.task_template_stable_within_generation ? 0 : episode;
                std::size_t selected_idx = 0;
                if (const auto* tpl = selectTaskTemplateDynamic(route.task_templates,
                                                                effective_template_weights,
                                                                generation,
                                                                template_episode_idx,
                                                                route.random_seed,
                                                                &selected_idx)) {
                    applyTaskTemplate(generation_route, episode_params, *tpl);
                    episode_results[episode].template_idx = static_cast<int>(selected_idx);
                }
                auto world = createBootstrapWorld(generation_route);

                // Stone Bootstrap commit 2: pre-seed this episode's
                // NurseryProgressionLayer from the runtime-level
                // archetype state so already-unlocked flags don't have
                // to be re-earned. Only protagonist (slot 0) currently
                // has a NurseryProgressionLayer attached.
                if (curriculum_persist) {
                    if (auto* progression_layer = world->getLayer<NurseryProgressionLayer>()) {
                        progression_layer->seedFromProgressionState(archetype_progression[0]);
                    }
                }

                // L2.6 v12 (PEARL/RL² context-conditioned policy): stamp
                // the selected template index onto every protagonist
                // so TaskContextPerception can expose it to the brain
                // as the 8-onehot input. Background agents don't have
                // TaskContextPerception so the stamp is harmless.
                if (episode_results[episode].template_idx >= 0) {
                    if (auto* agent_layer = world->getLayer<AgentLayer>()) {
                        for (auto* a : agent_layer->agents()) {
                            if (auto* concrete = dynamic_cast<Agent*>(a); concrete != nullptr) {
                                concrete->setTaskTemplateIndex(episode_results[episode].template_idx);
                            }
                        }
                    }
                }
                std::unique_ptr<ProtagonistBatchedDenseRunner> episode_runner;
                if (generation_route.compute.protagonist_batched_dense_enabled) {
                    const auto backend = generation_route.compute.protagonist_batched_dense_force_cpu
                                            ? ProtagonistBatchedDenseRunner::Backend::kCpu
                                            : ProtagonistBatchedDenseRunner::Backend::kAuto;
                    episode_runner = std::make_unique<ProtagonistBatchedDenseRunner>(backend);
                }
                std::unique_ptr<TraceRecorder> trace_recorder;
                // 2026-05-29 trajectory-analysis pivot: use the
                // tail-aware overload so trace.tail_generations can
                // capture the LAST N gens (e.g. gen 79 for analysis
                // of trained brain behavior) instead of only the
                // first N. Legacy callers without tail_generations
                // set keep their original semantics via the
                // identical max_generations < N branch.
                if (shouldTraceEpisode(trace_config, generation, episode, params.generations)) {
                    const auto trace_dir = run_dir
                        / "trace"
                        / ("generation_" + std::to_string(generation))
                        / ("episode_" + std::to_string(episode));
                    trace_recorder = std::make_unique<TraceRecorder>(
                        *world,
                        trace_dir,
                        generation_route,
                        trace_config,
                        generation,
                        episode);
                }

                world->eventBus().publish(events::Event{
                    events::EventType::GenerationStarted,
                    events::GenerationStarted{static_cast<Generation>(generation)},
                    world->currentTick(),
                    world->currentTimeSeconds()});
                world->eventBus().flush();

                auto background_view = build_species_view();

                std::uint64_t local_next_agent_id = 1;
                seedTrainingPopulation(*world, generation_route, population, background_view, local_next_agent_id);

                if (episode_runner != nullptr) {
                    installBatchedDenseHook(*world, generation_route, *episode_runner);
                }

                EpisodeResult& result = episode_results[episode];
                evaluatePopulation(*world, generation_route, episode_params, population, background_view, result.behavior, stop_requested_, trace_recorder.get(), nullptr, {}, &result.worksite_materials_per_genome);
                if (episode_runner != nullptr) {
                    LOG_INFO("Batched brain runner: dense_batch={} dense_gpu={} cfc_batch={} cfc_gpu={}",
                             episode_runner->lastBatchSize(),
                             episode_runner->lastBatchUsedGpu(),
                             episode_runner->lastCfcBatchSize(),
                             episode_runner->lastCfcBatchUsedGpu());
                }
                accumulateGenomeFitness(*world, population, result.fitness_sum);

                // Stone Bootstrap commit 2: episode-end OR-merge the
                // current NurseryProgressionLayer unlock state back into
                // the runtime-level archetype_progression so the next
                // episode starts with this episode's unlocks already
                // baked in. monotonic: a flag never flips back to false.
                if (curriculum_persist) {
                    if (const auto* progression_layer = world->getLayer<NurseryProgressionLayer>()) {
                        const auto live = progression_layer->progressionState();
                        auto& slot = archetype_progression[0];
                        const ArchetypeProgressionState before = slot;
                        slot.first_fire_ignited   = slot.first_fire_ignited   || live.first_fire_ignited;
                        slot.worksite_unlocked    = slot.worksite_unlocked    || live.worksite_unlocked;
                        slot.stone_unlocked       = slot.stone_unlocked       || live.stone_unlocked;
                        slot.heavy_unlocked       = slot.heavy_unlocked       || live.heavy_unlocked;
                        slot.second_fire_ignited  = slot.second_fire_ignited  || live.second_fire_ignited;
                        if (slot.first_fire_ignited != before.first_fire_ignited
                            || slot.worksite_unlocked != before.worksite_unlocked
                            || slot.stone_unlocked != before.stone_unlocked
                            || slot.heavy_unlocked != before.heavy_unlocked
                            || slot.second_fire_ignited != before.second_fire_ignited) {
                            spdlog::info("Curriculum gen {} ep {} archetype 0: unlock state changed "
                                         "(fire={}->{} worksite={}->{} stone={}->{} heavy={}->{} fire2={}->{})",
                                         generation, episode,
                                         before.first_fire_ignited, slot.first_fire_ignited,
                                         before.worksite_unlocked, slot.worksite_unlocked,
                                         before.stone_unlocked, slot.stone_unlocked,
                                         before.heavy_unlocked, slot.heavy_unlocked,
                                         before.second_fire_ignited, slot.second_fire_ignited);
                        }
                    }
                }
                // L2.8 v14 ME-NEAT: harvest per-genome behavioural descriptor
                // before the world is destroyed. Agent::goalCompletionTotal
                // counters were accumulated by capability success paths
                // throughout the episode (Agent::reset clears them on
                // spawn). Run before world destruction; sums across
                // episodes give a stable BD per genome.
                accumulateGenomeBehavior(*world, population, result.behavior_per_genome);
                for (std::size_t i = 0; i < background_view.size(); ++i) {
                    if (background_view[i].population != nullptr) {
                        accumulateGenomeFitness(*world, *background_view[i].population, result.species_fitness_sum[i]);
                    }
                }

                // L1 #1: drain this episode's PopulationLayer for in-world
                // births and route each child to its background-species
                // slot. Fitness is read from the agent that still lives in
                // this world; if the agent already died, fitness is 0 (life
                // was brief but the lineage gets one shot in the next gen).
                if (auto* pop_layer = world->getLayer<PopulationLayer>()) {
                    auto births = pop_layer->drainBornChildren();
                    if (!births.empty()) {
                        auto* agent_layer_for_births = world->getLayer<AgentLayer>();
                        // Build a quick map: agent_id → fitness.
                        std::unordered_map<std::uint64_t, double> fitness_by_aid;
                        if (agent_layer_for_births != nullptr) {
                            for (const auto* a : agent_layer_for_births->agents()) {
                                if (a == nullptr) continue;
                                const auto* concrete = dynamic_cast<const Agent*>(a);
                                if (concrete == nullptr) continue;
                                fitness_by_aid.emplace(concrete->id().value, concrete->fitness());
                            }
                        }
                        for (auto& bc : births) {
                            if (bc.genome_clone == nullptr) continue;
                            // archetype_tag follows SpeciesArchetype enum (0=Protagonist).
                            // Background species slots in species_contexts are indexed
                            // 0..N-1 in the order they were registered; match by archetype.
                            std::size_t slot = species_contexts.size();
                            for (std::size_t i = 0; i < species_contexts.size(); ++i) {
                                if (static_cast<std::uint8_t>(species_contexts[i].archetype) == bc.archetype_tag) {
                                    slot = i;
                                    break;
                                }
                            }
                            if (slot >= species_contexts.size()) continue;  // unknown archetype
                            const auto fit_it = fitness_by_aid.find(bc.agent_id.value);
                            const double fit = fit_it == fitness_by_aid.end() ? 0.0 : fit_it->second;
                            EpisodeResult::EpisodeBorn eb;
                            eb.genome = std::move(bc.genome_clone);
                            eb.fitness = fit;
                            result.born_per_species[slot].push_back(std::move(eb));
                        }
                    }
                }

                world->eventBus().flush();
            });
        }
        evaluation_pool.waitAll();

        // L2.6 v12 (ACCEL): update template_regret_score from this generation's
        // results. For each template that ran, regret = (best_protag_fit - avg_protag_fit)
        // averaged across episodes that used that template. EMA: 0.7*old + 0.3*new
        // so a single noisy generation doesn't whiplash the curriculum.
        if (route.task_template_dynamic_weight && !route.task_templates.empty()) {
            std::vector<double> tpl_best_sum(route.task_templates.size(), 0.0);
            std::vector<double> tpl_avg_sum(route.task_templates.size(), 0.0);
            std::vector<std::size_t> tpl_count(route.task_templates.size(), 0);
            for (const auto& r : episode_results) {
                if (r.template_idx < 0 || static_cast<std::size_t>(r.template_idx) >= route.task_templates.size()) continue;
                if (r.fitness_sum.empty()) continue;
                double best = -std::numeric_limits<double>::infinity();
                double sum = 0.0;
                std::size_t n = 0;
                for (const auto& [id, fit] : r.fitness_sum) {
                    best = std::max(best, fit);
                    sum += fit;
                    ++n;
                }
                if (n == 0) continue;
                tpl_best_sum[r.template_idx] += best;
                tpl_avg_sum[r.template_idx] += sum / static_cast<double>(n);
                tpl_count[r.template_idx]++;
            }
            for (std::size_t i = 0; i < route.task_templates.size(); ++i) {
                if (tpl_count[i] == 0) continue;
                const double mean_best = tpl_best_sum[i] / static_cast<double>(tpl_count[i]);
                const double mean_avg  = tpl_avg_sum[i]  / static_cast<double>(tpl_count[i]);
                // Normalised regret: (best - avg) / (|avg| + 1) so absolute
                // fitness magnitude doesn't dominate. Clamped to [0, 5] to
                // bound the EMA.
                const double raw = std::max(0.0, mean_best - mean_avg)
                                   / (std::abs(mean_avg) + 1.0);
                const float new_regret = static_cast<float>(std::clamp(raw, 0.0, 5.0));
                template_regret_score[i] = 0.7f * template_regret_score[i] + 0.3f * new_regret;
            }
        }

        // L2.8 v14 ME-NEAT: per-genome BD aggregated across episodes.
        // Built up alongside the existing per-genome fitness_sum, then
        // submitted to the QualityDiversityArchive after evaluated[] is
        // assembled.
        std::unordered_map<GenomeId, BehaviorDescriptor> behavior_per_genome;
        std::unordered_map<GenomeId, std::size_t> worksite_materials_per_genome;

        // Merge per-episode results into the generation's accumulators.
        for (auto& r : episode_results) {
            for (const auto& [id, fit] : r.fitness_sum) {
                fitness_sum[id] += fit;
            }
            for (std::size_t i = 0; i < species_contexts.size(); ++i) {
                for (const auto& [id, fit] : r.species_fitness_sum[i]) {
                    species_fitness_sum[i][id] += fit;
                }
            }
            for (const auto& [id, count] : r.worksite_materials_per_genome) {
                worksite_materials_per_genome[id] += count;
            }
            for (const auto& [id, bd] : r.behavior_per_genome) {
                auto& dst = behavior_per_genome[id];
                dst.chop_count    += bd.chop_count;
                dst.build_count   += bd.build_count;
                dst.craft_count   += bd.craft_count;
                dst.hunt_count    += bd.hunt_count;
                dst.signal_emits  += bd.signal_emits;
                // A1 (v18) expansion axes.
                dst.respond_signals  += bd.respond_signals;
                dst.explore_count    += bd.explore_count;
                dst.find_water_count += bd.find_water_count;
                dst.find_food_count  += bd.find_food_count;
                dst.rest_count       += bd.rest_count;
            }
            // Merge behavior counters.
            behavior.deposits_total += r.behavior.deposits_total;
            behavior.deposits_stick += r.behavior.deposits_stick;
            behavior.deposits_stone += r.behavior.deposits_stone;
            behavior.worksite_material_deposits_total += r.behavior.worksite_material_deposits_total;
            behavior.worksite_material_deposits_stick += r.behavior.worksite_material_deposits_stick;
            behavior.worksite_material_deposits_stone += r.behavior.worksite_material_deposits_stone;
            behavior.storage_material_deposits_total += r.behavior.storage_material_deposits_total;
            behavior.storage_material_deposits_stick += r.behavior.storage_material_deposits_stick;
            behavior.storage_material_deposits_stone += r.behavior.storage_material_deposits_stone;
            behavior.storage_retrievals_total += r.behavior.storage_retrievals_total;
            behavior.storage_retrievals_stick += r.behavior.storage_retrievals_stick;
            behavior.storage_retrievals_stone += r.behavior.storage_retrievals_stone;
            behavior.storage_forwarded_deposits_total += r.behavior.storage_forwarded_deposits_total;
            behavior.cooperative_teams_formed_total += r.behavior.cooperative_teams_formed_total;
            behavior.cooperative_worksite_deliveries_total += r.behavior.cooperative_worksite_deliveries_total;
            behavior.cooperative_delivery_participations_total += r.behavior.cooperative_delivery_participations_total;
            behavior.cooperative_team_seconds += r.behavior.cooperative_team_seconds;
            behavior.cooperative_closest_worksite_distance = std::min(
                behavior.cooperative_closest_worksite_distance,
                r.behavior.cooperative_closest_worksite_distance);
            behavior.cooperative_target_inside_seconds += r.behavior.cooperative_target_inside_seconds;
            behavior.cooperative_blocked_inside_seconds += r.behavior.cooperative_blocked_inside_seconds;
            behavior.cooperative_no_valid_target_seconds += r.behavior.cooperative_no_valid_target_seconds;
            behavior.cooperative_transport_progress_distance += r.behavior.cooperative_transport_progress_distance;
            behavior.cooperative_transport_progress_events += r.behavior.cooperative_transport_progress_events;
            behavior.cooperative_initial_worksite_distance_sum += r.behavior.cooperative_initial_worksite_distance_sum;
            behavior.cooperative_initial_worksite_distance_count += r.behavior.cooperative_initial_worksite_distance_count;
            behavior.cooperative_net_progress_distance += r.behavior.cooperative_net_progress_distance;
            behavior.cooperative_net_progress_teams += r.behavior.cooperative_net_progress_teams;
            behavior.cooperative_alignment_sum += r.behavior.cooperative_alignment_sum;
            behavior.cooperative_alignment_samples += r.behavior.cooperative_alignment_samples;
            behavior.storage_forwarded_deposits_stick += r.behavior.storage_forwarded_deposits_stick;
            behavior.storage_forwarded_deposits_stone += r.behavior.storage_forwarded_deposits_stone;
            behavior.completed_worksites += r.behavior.completed_worksites;
            behavior.worksite_completion_events += r.behavior.worksite_completion_events;
            behavior.active_fires += r.behavior.active_fires;
            behavior.harvested_trees += r.behavior.harvested_trees;
            behavior.signal_emits += r.behavior.signal_emits;
            behavior.signal_co_attendance += r.behavior.signal_co_attendance;
            behavior.cooperative_co_presence_seconds += r.behavior.cooperative_co_presence_seconds;
            behavior.reward_survival_sum += r.behavior.reward_survival_sum;
            behavior.reward_food_sum += r.behavior.reward_food_sum;
            behavior.reward_intrinsic_sum += r.behavior.reward_intrinsic_sum;
            behavior.reward_approach_sum += r.behavior.reward_approach_sum;
            behavior.reward_goal_completion_sum += r.behavior.reward_goal_completion_sum;
            behavior.reward_drive_sum += r.behavior.reward_drive_sum;
            behavior.reward_combat_sum += r.behavior.reward_combat_sum;
            behavior.reward_construction_sum += r.behavior.reward_construction_sum;
            behavior.reward_communication_sum += r.behavior.reward_communication_sum;
            behavior.reward_social_sum += r.behavior.reward_social_sum;
            behavior.reward_hunt_credit_sum += r.behavior.reward_hunt_credit_sum;
            behavior.survived_protagonists += r.behavior.survived_protagonists;
            behavior.total_protagonists += r.behavior.total_protagonists;
            behavior.dnc_usage_mean_sum += r.behavior.dnc_usage_mean_sum;
            behavior.dnc_write_peak_sum += r.behavior.dnc_write_peak_sum;
            behavior.dnc_read_peak_sum += r.behavior.dnc_read_peak_sum;
            behavior.dnc_precedence_peak_sum += r.behavior.dnc_precedence_peak_sum;
            behavior.dnc_samples += r.behavior.dnc_samples;
            for (std::size_t i = 0; i < behavior.species_spatial.size(); ++i) {
                auto& out = behavior.species_spatial[i];
                const auto& in = r.behavior.species_spatial[i];
                out.sum_x += in.sum_x;
                out.sum_y += in.sum_y;
                out.sum_x2 += in.sum_x2;
                out.sum_y2 += in.sum_y2;
                out.samples += in.samples;
                for (std::size_t cell = 0; cell < out.grid5x5.size(); ++cell) {
                    out.grid5x5[cell] += in.grid5x5[cell];
                }
            }
        }
        // Capability counters are global atomics; read once at end (sum across episodes).
        behavior.chop_attempts = ChopTreeCapability::chop_attempts.load();
        behavior.chop_successes = ChopTreeCapability::chop_successes.load();
        behavior.craft_attempts = CraftSpearCapability::craft_attempts.load();
        behavior.craft_successes = CraftSpearCapability::craft_successes.load();
        behavior.throw_attempts = ThrowCarriedObjectCapability::throw_attempts.load();
        behavior.throw_hits = ThrowCarriedObjectCapability::throw_hits.load();
        behavior.hunt_attempts = ProtagonistHuntCapability::hunt_attempts.load();
        behavior.hunt_successes = ProtagonistHuntCapability::hunt_successes.load();

        const auto evaluated = collectEvaluated(population, fitness_sum, episodes_per_generation);
        const auto stats = computeStats(evaluated);

        if (route.me_neat_enabled) {
            if (!route.me_neat_lifetime_archive_enabled) {
                me_archive.clear();
                me_archive_genomes.clear();
            }
            auto find_protagonist = [&](GenomeId id) -> const ProtagonistGenome* {
                for (const auto& genome : population) {
                    if (genome != nullptr && genome->id() == id) {
                        return dynamic_cast<const ProtagonistGenome*>(genome.get());
                    }
                }
                return nullptr;
            };
            for (const auto& ev : evaluated) {
                auto it = behavior_per_genome.find(ev.genome_id);
                if (it == behavior_per_genome.end()) continue;
                const auto cell_key = me_archive.cellKeyFor(it->second);
                me_archive.submit(ev.genome_id, ev.fitness, it->second);
                if (route.me_neat_lifetime_archive_enabled) {
                    const auto cell_it = me_archive.cells().find(cell_key);
                    if (cell_it != me_archive.cells().end() && cell_it->second.elite_id == ev.genome_id) {
                        if (const auto* elite_genome = find_protagonist(ev.genome_id); elite_genome != nullptr) {
                            me_archive_genomes[cell_key] = std::make_unique<ProtagonistGenome>(*elite_genome);
                        }
                    }
                }
            }
        }

        std::vector<std::vector<EvaluatedIndividual>> species_evaluated;
        std::vector<GenerationStats> species_stats;
        species_evaluated.reserve(species_contexts.size());
        species_stats.reserve(species_contexts.size());

        auto avg_complexity = [](const std::vector<std::unique_ptr<IGenome>>& pop) {
            if (pop.empty()) return 0.0;
            double total = 0.0;
            std::size_t n = 0;
            for (const auto& g : pop) {
                if (g != nullptr) {
                    total += static_cast<double>(g->complexity());
                    ++n;
                }
            }
            return n == 0 ? 0.0 : total / static_cast<double>(n);
        };

        // L1 #1: inject in-world born children into each background species'
        // population BEFORE collectEvaluated. Each born child's per-genome
        // fitness is stored in species_fitness_sum[] pre-multiplied by
        // episodes_per_generation so the subsequent /=episodes inside
        // collectEvaluated yields the child's actual single-episode fitness.
        // Children that survived multiple episodes (they're created mid-
        // episode and don't carry across episodes today, so this is always
        // "one episode") have their genomes only inserted in the slot
        // matching their archetype.
        std::size_t injected_total = 0;
        for (std::size_t i = 0; i < species_contexts.size(); ++i) {
            for (auto& r : episode_results) {
                if (i >= r.born_per_species.size()) continue;
                for (auto& eb : r.born_per_species[i]) {
                    if (eb.genome == nullptr) continue;
                    const auto gid = eb.genome->id();
                    species_fitness_sum[i][gid] += eb.fitness * static_cast<double>(episodes_per_generation);
                    species_contexts[i].population.push_back(std::move(eb.genome));
                    ++injected_total;
                }
                r.born_per_species[i].clear();
            }
        }
        if (injected_total > 0) {
            spdlog::info("PopulationLayer→NEAT bridge: injected {} in-world born children into next-gen pools",
                         injected_total);
        }

        for (std::size_t i = 0; i < species_contexts.size(); ++i) {
            auto eval_i = collectEvaluated(species_contexts[i].population, species_fitness_sum[i], episodes_per_generation, true);
            const auto stat_i = computeStats(eval_i);
            species_stats.push_back(stat_i);
            species_evaluated.push_back(std::move(eval_i));
        }

        // L6 R2 stage 2: feed end-of-gen top-K from sandbox into the
        // borderland slot of TripleWorldRuntime, then every
        // borderland_to_main_period_gens promote borderland into
        // main_world. No reset of the source sandbox pool — the live
        // training loop keeps using `population` and
        // `species_contexts[i].population` as before.
        if (tw_cfg.enabled) {
            // Build a {genome_id -> fitness} map once for protagonist.
            std::unordered_map<GenomeId, double> proto_fit_by_id;
            proto_fit_by_id.reserve(evaluated.size());
            for (const auto& ev : evaluated) {
                proto_fit_by_id[ev.genome_id] = ev.fitness;
            }
            // Build a compacted, non-null view of population (cloned
            // once) alongside aligned fitness/lineage. The scheduler
            // will clone the top-K again into the borderland slot —
            // that's twice but with K small (default 4) it's negligible.
            std::vector<double> proto_fitnesses;
            std::vector<std::uint64_t> proto_lineages;
            std::vector<std::unique_ptr<IGenome>> proto_src_compact;
            proto_fitnesses.reserve(population.size());
            proto_lineages.reserve(population.size());
            proto_src_compact.reserve(population.size());
            for (const auto& g : population) {
                if (g == nullptr) continue;
                auto it = proto_fit_by_id.find(g->id());
                proto_fitnesses.push_back(it == proto_fit_by_id.end() ? 0.0 : it->second);
                proto_lineages.push_back(g->id().value);
                proto_src_compact.push_back(g->clone());
            }

            const std::size_t protag_promoted = triple_world.promoteExternalToBorderland(
                /*archetype=*/0,
                proto_src_compact,
                proto_fitnesses,
                proto_lineages,
                tw_cfg.top_k_protagonist_per_gen);

            std::size_t bg_promoted_total = 0;
            for (std::size_t i = 0; i < species_contexts.size(); ++i) {
                std::unordered_map<GenomeId, double> bg_fit_by_id;
                bg_fit_by_id.reserve(species_evaluated[i].size());
                for (const auto& ev : species_evaluated[i]) {
                    bg_fit_by_id[ev.genome_id] = ev.fitness;
                }
                std::vector<double> bg_fitnesses;
                std::vector<std::uint64_t> bg_lineages;
                std::vector<std::unique_ptr<IGenome>> bg_src_compact;
                const auto& bg_pop = species_contexts[i].population;
                bg_fitnesses.reserve(bg_pop.size());
                bg_lineages.reserve(bg_pop.size());
                bg_src_compact.reserve(bg_pop.size());
                for (const auto& g : bg_pop) {
                    if (g == nullptr) continue;
                    auto it = bg_fit_by_id.find(g->id());
                    bg_fitnesses.push_back(it == bg_fit_by_id.end() ? 0.0 : it->second);
                    bg_lineages.push_back(g->id().value);
                    bg_src_compact.push_back(g->clone());
                }
                bg_promoted_total += triple_world.promoteExternalToBorderland(
                    /*archetype=*/i + 1,
                    bg_src_compact,
                    bg_fitnesses,
                    bg_lineages,
                    tw_cfg.top_k_background_per_gen);
            }

            // L6 R3 stage 3 commit B/D/E/F/J: in-place borderland evolution.
            // Every borderland_eval_period_gens generations, optionally
            // mutate the pool (commit J) and then refresh stashed fitness
            // via mini-tick eval (commits D/E/F/G). cull/promote then
            // ranks on the borderland-side selection rather than the
            // sandbox snapshot.
            //
            // BorderlandEvaluator::evaluatePool routes archetype 0
            // through the protagonist mini-tick (commit E), archetype
            // N>=1 through the background mini-tick when
            // bg_archetypes[N-1] is available (commit F), and any
            // unmapped archetype falls back to the commit-D
            // complexity*100 placeholder.
            std::size_t border_evaluated_total = 0;
            std::size_t border_mutated_total = 0;
            if (tw_cfg.borderland_eval_period_gens > 0
                && (generation + 1) % tw_cfg.borderland_eval_period_gens == 0) {
                std::vector<SpeciesArchetype> bg_archetypes;
                bg_archetypes.reserve(species_contexts.size());
                for (const auto& ctx : species_contexts) {
                    bg_archetypes.push_back(ctx.archetype);
                }
                const auto& bp = triple_world.borderland().pools_by_archetype;
                for (std::size_t a = 0; a < bp.size(); ++a) {
                    if (bp[a].genomes.empty()) continue;
                    // Commit J/K: mutate pool BEFORE eval so fresh
                    // fitness measures the perturbed genome. Per-archetype
                    // seed (gen*31 + arch + 1) keeps mutation
                    // reproducible. Perturb/reset rates match the sandbox
                    // NEAT pattern (default 1.0/0.0 = always perturb).
                    if (tw_cfg.borderland_mutate_sigma > 0.0
                        || tw_cfg.borderland_mutate_reset_rate > 0.0) {
                        border_mutated_total += BorderlandEvaluator::mutatePool(
                            triple_world,
                            /*archetype=*/a,
                            /*sigma=*/tw_cfg.borderland_mutate_sigma,
                            /*seed=*/static_cast<std::uint32_t>(generation * 31u + a + 1u),
                            /*perturb_rate=*/tw_cfg.borderland_mutate_perturb_rate,
                            /*reset_rate=*/tw_cfg.borderland_mutate_reset_rate);
                    }
                    // Commit L: structural NEAT mutation (add conn /
                    // add node) for NeatGenomes in this archetype's
                    // pool. Runs AFTER weight perturb so each
                    // generation's evaluatePool sees both the new
                    // weights and any new topology. Per-archetype
                    // seed offset (+13) keeps structural rng
                    // independent of the weight perturb rng so they
                    // don't accidentally co-mutate the same direction.
                    if (tw_cfg.borderland_mutate_add_conn_rate > 0.0
                        || tw_cfg.borderland_mutate_add_node_rate > 0.0) {
                        BorderlandEvaluator::mutateStructuralPool(
                            triple_world,
                            /*archetype=*/a,
                            /*add_conn_rate=*/tw_cfg.borderland_mutate_add_conn_rate,
                            /*add_node_rate=*/tw_cfg.borderland_mutate_add_node_rate,
                            /*seed=*/static_cast<std::uint32_t>(generation * 31u + a + 13u));
                    }
                    border_evaluated_total += BorderlandEvaluator::evaluatePool(
                        triple_world,
                        /*archetype=*/a,
                        /*route=*/route,
                        /*aging_factor=*/tw_cfg.borderland_eval_aging_factor,
                        /*background_archetypes=*/&bg_archetypes);
                }
                if (border_evaluated_total > 0) {
                    spdlog::info("TripleWorld gen {}: borderland mutate+eval updated {} genomes "
                                 "(mutated={}, sigma={:.4f}, aging={:.3f})",
                                 generation, border_evaluated_total,
                                 border_mutated_total,
                                 tw_cfg.borderland_mutate_sigma,
                                 tw_cfg.borderland_eval_aging_factor);
                }
            }

            // L6 R2 stage 3 commit 1: cap borderland pool per archetype so
            // the append-only protocol from above doesn't grow it without
            // bound. Cull happens AFTER promote so newcomers compete with
            // the standing pool.
            std::size_t border_culled_total = 0;
            if (tw_cfg.borderland_max_pool_per_archetype > 0) {
                border_culled_total += triple_world.cullBorderland(
                    /*archetype=*/0, tw_cfg.borderland_max_pool_per_archetype);
                for (std::size_t i = 0; i < species_contexts.size(); ++i) {
                    border_culled_total += triple_world.cullBorderland(
                        /*archetype=*/i + 1, tw_cfg.borderland_max_pool_per_archetype);
                }
            }

            // Accumulated borderland sizes (sum across archetypes).
            std::size_t border_total = 0;
            for (const auto& pool : triple_world.borderland().pools_by_archetype) {
                border_total += pool.genomes.size();
            }
            std::size_t main_total = 0;
            for (const auto& pool : triple_world.mainWorld().pools_by_archetype) {
                main_total += pool.genomes.size();
            }

            // L6 R2 stage 3 commit 3: extinction rescue (spec invariant #4).
            // Sweep every archetype every generation. Triggers only on
            // genuinely empty main_world pools (rescueExtinctSpecies
            // early-returns 0 otherwise), so under normal accumulation
            // this is a no-op after the first borderland->main_world
            // promote fires.
            std::size_t rescued_total = 0;
            if (tw_cfg.extinction_rescue_top_k > 0) {
                rescued_total += triple_world.rescueExtinctSpecies(
                    /*archetype=*/0, tw_cfg.extinction_rescue_top_k);
                for (std::size_t i = 0; i < species_contexts.size(); ++i) {
                    rescued_total += triple_world.rescueExtinctSpecies(
                        /*archetype=*/i + 1, tw_cfg.extinction_rescue_top_k);
                }
                if (rescued_total > 0) {
                    spdlog::info("TripleWorld gen {}: extinction rescue fired (rescued={} genomes)",
                                 generation, rescued_total);
                }
            }

            // Border -> Main on configured period (1-indexed: first promote
            // happens at end of gen `period`, not at gen 0).
            //
            // L6 R3 stage 3 commit C: 50-generation 物种延续 gate. Each
            // archetype's borderland pool must have accumulated at least
            // borderland_min_continuity_gens evaluateBorderland calls
            // before any of its genomes are eligible for promotion to
            // main_world. Archetypes that fail the gate stay in borderland
            // for this promote window (their pool isn't touched, just
            // skipped). Default 0 = disabled = any pool can promote.
            std::size_t b2m_protag_promoted = 0;
            std::size_t b2m_bg_promoted_total = 0;
            std::size_t b2m_gated_total = 0;
            const std::size_t period = tw_cfg.borderland_to_main_period_gens;
            if (period > 0 && (generation + 1) % period == 0) {
                const auto& bp = triple_world.borderland().pools_by_archetype;
                const std::size_t min_cont = tw_cfg.borderland_min_continuity_gens;
                auto isReady = [&](std::size_t a) {
                    if (min_cont == 0) return true;
                    if (a >= bp.size()) return false;
                    return bp[a].borderland_eval_count >= min_cont;
                };
                if (isReady(0)) {
                    b2m_protag_promoted = triple_world.promoteBorderlandToMain(
                        /*archetype=*/0, tw_cfg.borderland_to_main_top_k_protagonist);
                } else {
                    ++b2m_gated_total;
                }
                std::vector<std::size_t> b2m_bg_promoted_per_arch(species_contexts.size(), 0);
                for (std::size_t i = 0; i < species_contexts.size(); ++i) {
                    if (isReady(i + 1)) {
                        b2m_bg_promoted_per_arch[i] = triple_world.promoteBorderlandToMain(
                            /*archetype=*/i + 1, tw_cfg.borderland_to_main_top_k_background);
                        b2m_bg_promoted_total += b2m_bg_promoted_per_arch[i];
                    } else {
                        ++b2m_gated_total;
                    }
                }
                if (b2m_gated_total > 0) {
                    spdlog::info("TripleWorld gen {}: borderland continuity gate "
                                 "blocked {} archetype(s) from main promote (min={} evals required)",
                                 generation, b2m_gated_total, min_cont);
                }
                main_total = 0;
                for (const auto& pool : triple_world.mainWorld().pools_by_archetype) {
                    main_total += pool.genomes.size();
                }

                // L6 R3 stage 4b (LAYER6_THREE_WORLDS_SPEC § 1.3 +
                // PRODUCTION_WORLD_LIFECYCLE_SPEC invariant #1 follow-up):
                // turn freshly-promoted genomes into live agents inside
                // the persistent main_world_host's World2D. Before this
                // commit, main_world_host->tick() advanced physics with
                // zero agents present — the "main world" was a pristine
                // empty room. Now every borderland→main_world promotion
                // also spawns an Agent built from the same BootstrapPopulation
                // helpers the sandbox uses, so the spawned agent has the
                // full perception / capability wiring and persists across
                // generations alongside the never-reset World2D.
                if (main_world_host) {
                    auto seedTail = [&](std::size_t archetype_idx,
                                        SpeciesArchetype species_tag,
                                        std::size_t promoted) -> std::size_t {
                        if (promoted == 0) return 0u;
                        const auto& pools = triple_world.mainWorld().pools_by_archetype;
                        if (archetype_idx >= pools.size()) return 0u;
                        const auto& pool = pools[archetype_idx];
                        if (pool.genomes.size() < promoted) return 0u;
                        const std::size_t start = pool.genomes.size() - promoted;
                        std::size_t seeded = 0;
                        for (std::size_t i = start; i < pool.genomes.size(); ++i) {
                            if (pool.genomes[i] == nullptr) continue;
                            const std::uint64_t lineage_id =
                                (i < pool.lineage_ids.size()) ? pool.lineage_ids[i] : 0u;
                            if (main_world_host->seedAgent(species_tag,
                                                           *pool.genomes[i],
                                                           lineage_id,
                                                           route)) {
                                ++seeded;
                            }
                        }
                        return seeded;
                    };
                    std::size_t mw_seeded_protag = seedTail(
                        0, SpeciesArchetype::Protagonist, b2m_protag_promoted);
                    std::size_t mw_seeded_bg = 0;
                    for (std::size_t i = 0; i < species_contexts.size(); ++i) {
                        const std::size_t promoted = (i < b2m_bg_promoted_per_arch.size())
                            ? b2m_bg_promoted_per_arch[i] : 0u;
                        mw_seeded_bg += seedTail(i + 1,
                                                 species_contexts[i].archetype,
                                                 promoted);
                    }
                    if ((mw_seeded_protag + mw_seeded_bg) > 0) {
                        std::size_t alive_now = 0;
                        if (auto* mw_world = main_world_host->world()) {
                            if (auto* al = mw_world->getLayer<AgentLayer>()) {
                                alive_now = al->livingCount();
                            }
                        }
                        spdlog::info(
                            "MainWorldHost gen {}: seeded {} protag + {} bg agent(s) "
                            "from b2m promote (host_total_seed_count={}, alive_now={})",
                            generation, mw_seeded_protag, mw_seeded_bg,
                            main_world_host->seedCount(), alive_now);
                    }
                }
            }

            spdlog::info(
                "TripleWorld gen {}: sandbox->border protag={} bg={} | "
                "border->main protag={} bg={} | border={} main={} | culled={}",
                generation,
                protag_promoted, bg_promoted_total,
                b2m_protag_promoted, b2m_bg_promoted_total,
                border_total, main_total, border_culled_total);

            // L6 R3 stage 3 commit H: per-archetype borderland metrics row.
            // Emitted once per gen, only for non-empty pools. The promoted
            // count is per-archetype (b2m_protag for archetype 0, the
            // sandbox bg promotion per archetype for 1..N) — caller-side
            // attribution is fine here because the spdlog above already
            // aggregated the global counters.
            {
                const auto& bp = triple_world.borderland().pools_by_archetype;
                for (std::size_t a = 0; a < bp.size(); ++a) {
                    const auto& pool = bp[a];
                    if (pool.genomes.empty()) continue;
                    double sum_fit = 0.0;
                    double max_fit = -std::numeric_limits<double>::infinity();
                    for (std::size_t i = 0; i < pool.fitnesses.size(); ++i) {
                        const double f = pool.fitnesses[i];
                        sum_fit += f;
                        if (f > max_fit) max_fit = f;
                    }
                    const double mean_fit = pool.fitnesses.empty()
                        ? 0.0 : sum_fit / static_cast<double>(pool.fitnesses.size());
                    if (!std::isfinite(max_fit)) max_fit = 0.0;
                    // promoted_this_gen attributes only the b2m promotion;
                    // sandbox->border promotion is tracked separately via
                    // pool.genomes.size() growth.
                    const std::size_t promoted_this_gen =
                        (a == 0) ? b2m_protag_promoted : 0u;
                    // Commit M: structural counters. Average across
                    // NeatGenome members of the pool only — protagonist
                    // pools (ProtagonistGenome dense weights) report 0
                    // since "node count" / "connection count" don't
                    // apply to dense weight blocks. Lets the
                    // borderland_metrics_summary script verify whether
                    // commit L's add-conn / add-node mutations are
                    // actually growing the borderland topology over
                    // generations.
                    std::size_t neat_count = 0;
                    std::size_t node_sum = 0;
                    std::size_t conn_sum = 0;
                    for (const auto& g : pool.genomes) {
                        if (!g) continue;
                        const auto* ng = dynamic_cast<const NeatGenome*>(g.get());
                        if (ng == nullptr) continue;
                        ++neat_count;
                        node_sum += ng->nodes().size();
                        conn_sum += ng->connections().size();
                    }
                    const double node_avg = neat_count == 0 ? 0.0
                        : static_cast<double>(node_sum) / static_cast<double>(neat_count);
                    const double conn_avg = neat_count == 0 ? 0.0
                        : static_cast<double>(conn_sum) / static_cast<double>(neat_count);
                    borderland_csv << generation << ',' << a << ','
                                   << pool.genomes.size() << ','
                                   << mean_fit << ',' << max_fit << ','
                                   << pool.borderland_eval_count << ','
                                   << promoted_this_gen << ','
                                   << border_culled_total << ','
                                   << node_avg << ',' << conn_avg << '\n';
                }
                borderland_csv.flush();
            }
        }

        // ---- write evolution.csv ----
        evolution_metrics << generation << ','
                          << stats.min_fitness << ','
                          << stats.avg_fitness << ','
                          << stats.best_fitness;
        for (std::size_t i = 0; i < species_contexts.size(); ++i) {
            evolution_metrics << ',' << species_stats[i].avg_fitness << ',' << species_stats[i].best_fitness;
        }
        evolution_metrics << '\n';
        evolution_metrics.flush();

        // ---- write fitness.csv ----
        const double me_coverage = me_archive.maxCells() > 0
            ? static_cast<double>(me_archive.coverage()) / static_cast<double>(me_archive.maxCells())
            : 0.0;
        fitness_csv << generation << ','
                    << stats.min_fitness << ','
                    << stats.avg_fitness << ','
                    << stats.best_fitness << ','
                    << me_coverage << ','
                    << me_archive.qdScore() << ','
                    << me_archive.maxFitness() << '\n';
        fitness_csv.flush();

        // ---- write protagonist_behaviors.csv ----
        const double dnc_usage_mean_avg = behavior.dnc_samples > 0
            ? behavior.dnc_usage_mean_sum / static_cast<double>(behavior.dnc_samples)
            : 0.0;
        const double dnc_write_peak_avg = behavior.dnc_samples > 0
            ? behavior.dnc_write_peak_sum / static_cast<double>(behavior.dnc_samples)
            : 0.0;
        const double dnc_read_peak_avg = behavior.dnc_samples > 0
            ? behavior.dnc_read_peak_sum / static_cast<double>(behavior.dnc_samples)
            : 0.0;
        const double dnc_precedence_peak_avg = behavior.dnc_samples > 0
            ? behavior.dnc_precedence_peak_sum / static_cast<double>(behavior.dnc_samples)
            : 0.0;
        behavior_csv << generation << ','
                     << episodes_per_generation << ','
                     << behavior.total_protagonists << ','
                     << behavior.survived_protagonists << ','
                     << behavior.deposits_total << ','
                     << behavior.deposits_stick << ','
                     << behavior.deposits_stone << ','
                     << behavior.worksite_material_deposits_total << ','
                     << behavior.worksite_material_deposits_stick << ','
                     << behavior.worksite_material_deposits_stone << ','
                     << behavior.storage_material_deposits_total << ','
                     << behavior.storage_material_deposits_stick << ','
                     << behavior.storage_material_deposits_stone << ','
                     << behavior.storage_retrievals_total << ','
                     << behavior.storage_retrievals_stick << ','
                     << behavior.storage_retrievals_stone << ','
                     << behavior.storage_forwarded_deposits_total << ','
                     << behavior.storage_forwarded_deposits_stick << ','
                     << behavior.storage_forwarded_deposits_stone << ','
                     << behavior.cooperative_teams_formed_total << ','
                     << behavior.cooperative_worksite_deliveries_total << ','
                     << behavior.cooperative_delivery_participations_total << ','
                     << behavior.cooperative_team_seconds << ','
                     << (std::isfinite(behavior.cooperative_closest_worksite_distance) ? behavior.cooperative_closest_worksite_distance : -1.0) << ','
                     << behavior.cooperative_target_inside_seconds << ','
                     << behavior.cooperative_blocked_inside_seconds << ','
                     << behavior.cooperative_no_valid_target_seconds << ','
                     << behavior.cooperative_transport_progress_distance << ','
                     << behavior.cooperative_transport_progress_events << ','
                     << (behavior.cooperative_initial_worksite_distance_count > 0
                         ? behavior.cooperative_initial_worksite_distance_sum / behavior.cooperative_initial_worksite_distance_count
                         : -1.0) << ','
                     << behavior.cooperative_net_progress_distance << ','
                     << behavior.cooperative_net_progress_teams << ','
                     << (behavior.cooperative_alignment_samples > 0
                         ? behavior.cooperative_alignment_sum / behavior.cooperative_alignment_samples
                         : 0.0) << ','
                     << behavior.completed_worksites << ','
                     << behavior.worksite_completion_events << ','
                     << behavior.active_fires << ','
                     << behavior.chop_attempts << ','
                     << behavior.chop_successes << ','
                     << behavior.craft_attempts << ','
                     << behavior.craft_successes << ','
                     << behavior.throw_attempts << ','
                     << behavior.throw_hits << ','
                     << behavior.hunt_attempts << ','
                     << behavior.hunt_successes << ','
                     << behavior.drank_water_events << ','
                     << behavior.signal_emits << ','
                     << behavior.signal_response_events << ','
                     << behavior.signal_co_attendance << ','
                     << behavior.cooperative_co_presence_seconds << ','
                     << behavior.reward_survival_sum << ','
                     << behavior.reward_food_sum << ','
                     << behavior.reward_intrinsic_sum << ','
                     << behavior.reward_approach_sum << ','
                     << behavior.reward_goal_completion_sum << ','
                     << behavior.reward_drive_sum << ','
                     << behavior.reward_combat_sum << ','
                     << behavior.reward_construction_sum << ','
                     << behavior.reward_communication_sum << ','
                     << behavior.reward_social_sum << ','
                     << behavior.reward_hunt_credit_sum << ','
                     << dnc_usage_mean_avg << ','
                     << dnc_write_peak_avg << ','
                     << dnc_read_peak_avg << ','
                     << dnc_precedence_peak_avg << ','
                     << behavior.dnc_samples << '\n';
        behavior_csv.flush();

        // ---- write species_metrics.csv (one row per species) ----
        for (std::size_t i = 0; i < species_contexts.size(); ++i) {
            const auto cx_i = avg_complexity(species_contexts[i].population);
            species_csv << generation << ','
                        << speciesArchetypeName(species_contexts[i].archetype) << ','
                        << species_contexts[i].population.size() << ','
                        << species_stats[i].avg_fitness << ','
                        << species_stats[i].best_fitness << ','
                        << species_stats[i].min_fitness << ','
                        << cx_i << '\n';
        }
        species_csv.flush();

        for (std::size_t tag = 0; tag < behavior.species_spatial.size(); ++tag) {
            const auto& spatial = behavior.species_spatial[tag];
            if (spatial.samples == 0) continue;
            const double n = static_cast<double>(spatial.samples);
            const double mean_x = spatial.sum_x / n;
            const double mean_y = spatial.sum_y / n;
            const double var_x = std::max(0.0, spatial.sum_x2 / n - mean_x * mean_x);
            const double var_y = std::max(0.0, spatial.sum_y2 / n - mean_y * mean_y);
            const double spread = std::sqrt(var_x + var_y);
            double entropy = 0.0;
            std::size_t max_cell = 0;
            for (const std::size_t count : spatial.grid5x5) {
                max_cell = std::max(max_cell, count);
                if (count == 0) continue;
                const double p = static_cast<double>(count) / n;
                entropy -= p * std::log(p);
            }
            entropy /= std::log(static_cast<double>(spatial.grid5x5.size()));
            const double max_cell_fraction = static_cast<double>(max_cell) / n;
            const double corner_fraction = static_cast<double>(
                spatial.grid5x5[0] + spatial.grid5x5[4] + spatial.grid5x5[20] + spatial.grid5x5[24]) / n;
            const std::string_view species_name = tag <= static_cast<std::size_t>(SpeciesArchetype::Rabbit)
                ? speciesArchetypeName(static_cast<SpeciesArchetype>(tag))
                : std::string_view{"unknown"};
            species_spatial_csv << generation << ','
                                << species_name << ','
                                << spatial.samples << ','
                                << mean_x << ','
                                << mean_y << ','
                                << spread << ','
                                << entropy << ','
                                << max_cell_fraction << ','
                                << corner_fraction << '\n';
        }
        species_spatial_csv.flush();

        // ---- log to stdout ----
        std::string species_log;
        for (std::size_t i = 0; i < species_contexts.size(); ++i) {
            if (!species_log.empty()) species_log += " | ";
            species_log += std::string(speciesArchetypeName(species_contexts[i].archetype))
                         + " avg=" + std::to_string(static_cast<int>(species_stats[i].avg_fitness * 100) / 100.0);
        }
        LOG_INFO("Gen {} | protagonist avg={:.2f} best={:.2f} | {} | builds={} chops={} hunts={} signals={} | me_cov={}/{} qd={:.1f}",
                 generation,
                 stats.avg_fitness,
                 stats.best_fitness,
                 species_log,
                 behavior.completed_worksites,
                 behavior.chop_successes,
                 behavior.hunt_successes,
                 behavior.signal_emits,
                 me_archive.coverage(),
                 me_archive.maxCells(),
                 me_archive.qdScore());

        // L2 GPU-decision profile: per-generation phase breakdown.
        // gen_total = wall clock of this generation (CPU/CPU+GPU combined).
        // brain     = sum of ProtagonistBrain::forward across all agent-ticks
        //             (dense matmul + DNC step + memory ops).
        // world_non_brain = world.tick(dt) total minus brain (the other
        //                   IWorldLayer ticks: ResourceLayer / WaterLayer /
        //                   WorksiteLayer / CampfireLayer / SignalLayer / ...).
        // other     = gen_total - world.tick total. Mainly: protagonist
        //             reward loop + background reward loop + episode/gen
        //             bookkeeping + NEAT genetic operators between gens.
        // Use these % to decide whether batched GPU brain forward is worth
        // refactoring (only worth it if brain% is dominant).
        const auto profile_gen_end = std::chrono::high_resolution_clock::now();
        const std::int64_t profile_gen_total_us = std::chrono::duration_cast<std::chrono::microseconds>(
            profile_gen_end - profile_gen_start).count();
        const std::int64_t profile_brain_us = TrainingProfiler::instance().getMicroseconds(
            TrainingProfiler::Phase::kBrainForward);
        const std::int64_t profile_world_us = TrainingProfiler::instance().getMicroseconds(
            TrainingProfiler::Phase::kWorldTick);
        const std::int64_t profile_world_non_brain_us =
            std::max<std::int64_t>(0, profile_world_us - profile_brain_us);
        const std::int64_t profile_other_us =
            std::max<std::int64_t>(0, profile_gen_total_us - profile_world_us);
        const auto pct = [&](std::int64_t part) {
            return profile_gen_total_us > 0
                       ? 100.0 * static_cast<double>(part)
                             / static_cast<double>(profile_gen_total_us)
                       : 0.0;
        };
        LOG_INFO(
            "Gen {} profile | gen_total={:.2f}s | brain={:.2f}s ({:.0f}%) | "
            "world_non_brain={:.2f}s ({:.0f}%) | reward_and_other={:.2f}s ({:.0f}%)",
            generation,
            profile_gen_total_us / 1e6,
            profile_brain_us / 1e6, pct(profile_brain_us),
            profile_world_non_brain_us / 1e6, pct(profile_world_non_brain_us),
            profile_other_us / 1e6, pct(profile_other_us));

        // ---- save best protagonist genome ----
        if (!evaluated.empty()) {
            const auto constructor_it = std::max_element(
                worksite_materials_per_genome.begin(), worksite_materials_per_genome.end(),
                [](const auto& a, const auto& b) { return a.second < b.second; });
            if (constructor_it != worksite_materials_per_genome.end() && constructor_it->second > 0) {
                for (const auto& genome : population) {
                    if (genome == nullptr || genome->id() != constructor_it->first) continue;
                    if (const auto* protagonist_genome = dynamic_cast<const ProtagonistGenome*>(genome.get()); protagonist_genome != nullptr) {
                        protagonist_genome->saveToFile(run_dir / "best_constructor_latest.bin");
                        if (constructor_it->second > best_constructor_count_seen) {
                            best_constructor_count_seen = constructor_it->second;
                            protagonist_genome->saveToFile(run_dir / "best_constructor_overall.bin");
                        }
                        LOG_INFO("Constructor genome {} delivered {} required worksite materials in gen {}",
                                 constructor_it->first.value, constructor_it->second, generation);
                    }
                    break;
                }
            }
            auto best_it = std::max_element(evaluated.begin(), evaluated.end(),
                [](const EvaluatedIndividual& a, const EvaluatedIndividual& b) {
                    return a.fitness < b.fitness;
                });
            const auto best_id = best_it->genome_id;
            for (const auto& genome : population) {
                if (genome != nullptr && genome->id() == best_id) {
                    if (auto* protagonist_genome = dynamic_cast<const ProtagonistGenome*>(genome.get()); protagonist_genome != nullptr) {
                        // disk-budget cleanup: per-generation snapshot is
                        // opt-in (evolution.save_best_per_generation =
                        // true). The default keeps best_genome_latest.bin
                        // (rolling) + best_genome_overall.bin (best ever
                        // seen) which is enough for resume + final eval.
                        const auto latest_path = run_dir / "best_genome_latest.bin";
                        protagonist_genome->saveToFile(latest_path);
                        if (params.save_best_per_generation) {
                            const auto gen_path = run_dir / ("best_genome_gen" + std::to_string(generation) + ".bin");
                            protagonist_genome->saveToFile(gen_path);
                        }
                        if (best_it->fitness > best_fitness_seen) {
                            best_fitness_seen = best_it->fitness;
                            protagonist_genome->saveToFile(run_dir / "best_genome_overall.bin");
                        }
                    }
                    break;
                }
            }
        }

        const bool checkpoint_due = params.checkpoint_every > 0
            && (generation + 1) % params.checkpoint_every == 0;
        const bool continue_training = generation + 1 < params.generations && !stop_requested_.load();
        const bool need_post_reproduction_state = !stop_requested_.load()
            && (continue_training || checkpoint_due);

        std::vector<std::unique_ptr<IGenome>> next_population;
        std::vector<std::vector<std::unique_ptr<IGenome>>> next_species_populations;
        if (need_post_reproduction_state) {
            auto raw = rawGenomePointers(population);
            // L2.9 v15: if archive_breeding is on, bypass EliteSelection +
            // Tournament entirely and breed by sampling parents uniformly
            // from filled archive cells (standard MAP-Elites). v14's
            // implicit fitness shaping path is retained for backward
            // compat (me_neat_archive_breeding=false).
            auto* protag_evolution = dynamic_cast<ProtagonistEvolution*>(&evolution);
            const bool use_v15_archive_breeding = route.me_neat_enabled
                && route.me_neat_archive_breeding
                && protag_evolution != nullptr;
            if (use_v15_archive_breeding) {
                if (route.me_neat_lifetime_archive_enabled) {
                    std::vector<const ProtagonistGenome*> archive_genomes;
                    archive_genomes.reserve(me_archive.cells().size());
                    for (const auto& [cell_key, cell] : me_archive.cells()) {
                        auto it = me_archive_genomes.find(cell_key);
                        if (it != me_archive_genomes.end() && it->second != nullptr) {
                            archive_genomes.push_back(it->second.get());
                        }
                    }
                    next_population = protag_evolution->reproduceFromArchiveGenomes(
                        archive_genomes,
                        raw,
                        evaluated.size(),
                        generation,
                        route.me_neat_init_generations,
                        route.me_neat_line_sigma,
                        route.me_neat_mutation_boost);
                } else {
                    const auto archive_ids = me_archive.eliteIds();
                    next_population = protag_evolution->reproduceFromArchive(
                        archive_ids,
                        raw,
                        evaluated.size(),
                        generation,
                        route.me_neat_init_generations,
                        route.me_neat_line_sigma,
                        route.me_neat_mutation_boost);
                }
            } else {
                // L2.8 v14 ME-NEAT (implicit fitness-shaped) or v8-v13
                // plain NEAT: suppress non-cell-elite fitness if archive
                // is enabled, then call the standard reproduce path.
                const std::vector<EvaluatedIndividual>* breed_evaluated = &evaluated;
                std::vector<EvaluatedIndividual> evaluated_for_breeding;
                if (route.me_neat_enabled && !me_archive.cells().empty()) {
                    evaluated_for_breeding = evaluated;
                    const auto elite_set = me_archive.eliteIdSet();
                    for (auto& ev : evaluated_for_breeding) {
                        if (!elite_set.contains(ev.genome_id)) {
                            ev.fitness *= route.me_neat_non_elite_weight;
                        }
                    }
                    breed_evaluated = &evaluated_for_breeding;
                }
                next_population = evolution.reproduce(*breed_evaluated, raw, nullptr);
            }
            next_species_populations.reserve(species_contexts.size());
            for (std::size_t i = 0; i < species_contexts.size(); ++i) {
                if (species_contexts[i].population.empty()) {
                    next_species_populations.emplace_back();
                    continue;
                }
                auto raw_i = rawGenomePointers(species_contexts[i].population);
                next_species_populations.push_back(
                    species_contexts[i].evolution->reproduce(species_evaluated[i], raw_i, nullptr));
            }
        }

        if (checkpoint_due && !stop_requested_.load()) {
            const auto checkpoint_dir = run_dir / ("checkpoint_gen" + std::to_string(generation));
            std::error_code ec;
            std::filesystem::create_directories(checkpoint_dir, ec);
            const auto& checkpoint_population = next_population.empty() ? population : next_population;
            std::size_t saved = 0;
            std::vector<std::string> saved_files;
            saved_files.reserve(checkpoint_population.size());
            for (const auto& genome : checkpoint_population) {
                if (genome == nullptr) {
                    continue;
                }
                const auto* protagonist_genome = dynamic_cast<const ProtagonistGenome*>(genome.get());
                if (protagonist_genome == nullptr) {
                    continue;
                }
                const auto filename = std::string("genome_") + std::to_string(genome->id().value) + ".bin";
                const auto path = checkpoint_dir / filename;
                if (protagonist_genome->saveToFile(path)) {
                    ++saved;
                    saved_files.push_back(filename);
                }
            }

            std::vector<TrainingCheckpointBackgroundEntry> background_entries;
            background_entries.reserve(species_contexts.size());
            for (std::size_t i = 0; i < species_contexts.size(); ++i) {
                const auto species_dir_name = std::string("background_species_") + std::to_string(species_contexts[i].slot_index);
                const auto species_dir = checkpoint_dir / species_dir_name;
                const auto& checkpoint_species_population = next_species_populations.empty()
                    ? species_contexts[i].population
                    : next_species_populations[i];
                std::vector<std::string> background_saved_files;
                const auto saved_background = saveNeatCheckpointPopulation(
                    checkpoint_species_population,
                    species_dir,
                    background_saved_files);
                saveBackgroundEvolutionState(
                    species_contexts[i].evolution->exportState(),
                    species_contexts[i].archetype,
                    species_dir,
                    checkpoint_species_population.size());
                background_entries.push_back(TrainingCheckpointBackgroundEntry{
                    species_contexts[i].slot_index,
                    species_contexts[i].archetype,
                    species_dir_name,
                    saved_background,
                });
            }

            saveTrainingCheckpointState(
                checkpoint_dir,
                TrainingCheckpointState{
                    generation,
                    generation + 1,
                    best_fitness_seen,
                    evolution.exportState(),
                    background_entries,
                });
            copyIfExists(run_dir / "best_genome_overall.bin", checkpoint_dir / "best_genome_overall.bin");
            copyIfExists(run_dir / "best_genome_latest.bin", checkpoint_dir / "best_genome_latest.bin");
            copyIfExists(run_dir / "best_constructor_overall.bin", checkpoint_dir / "best_constructor_overall.bin");
            copyIfExists(run_dir / "best_constructor_latest.bin", checkpoint_dir / "best_constructor_latest.bin");

            // L6: persist the TripleWorldRuntime borderland + main_world
            // pools (plus curriculum unlock state) INTO the checkpoint so a
            // full resume reproduces the evolved triple-world state rather
            // than re-seeding from empty. The snapshot reflects the
            // end-of-generation-N state (after this gen's promote / eval /
            // cull / rescue), matching resume_generation = N+1. Additive:
            // older checkpoints simply lack this subdir and resume falls
            // back to a fresh triple_world with a loud warning.
            if (tw_cfg.enabled) {
                MainWorldSnapshotMetadata tw_meta;
                tw_meta.snapshot_id = static_cast<std::uint64_t>(generation + 1);
                tw_meta.generations_elapsed = generation + 1;
                tw_meta.scenario_name = route.scenario_name;
                if (curriculum_persist) {
                    tw_meta.archetype_progression.assign(
                        archetype_progression.begin(), archetype_progression.end());
                }
                if (!MainWorldPersistence::save(triple_world, tw_meta,
                                                checkpoint_dir / "triple_world")) {
                    spdlog::error("ProtagonistEcologyRuntime: failed to write triple_world snapshot into checkpoint {}",
                                  checkpoint_dir.string());
                }
            }

            // P0 fix: persist ME archive (CVT centroids + cell mapping) so
            // warm-resume does not lose diversity coverage.
            if (route.me_neat_enabled) {
                me_archive.saveToFile(checkpoint_dir / "me_archive.bin");
                if (route.me_neat_lifetime_archive_enabled && !me_archive_genomes.empty()) {
                    const auto me_genomes_dir = checkpoint_dir / "me_archive_genomes";
                    std::filesystem::create_directories(me_genomes_dir, ec);
                    for (const auto& [cell_key, genome_ptr] : me_archive_genomes) {
                        if (genome_ptr != nullptr) {
                            const auto fn = std::string("me_cell_") + std::to_string(cell_key) + ".bin";
                            genome_ptr->saveToFile(me_genomes_dir / fn);
                        }
                    }
                }
            }

            std::ofstream manifest(checkpoint_dir / "checkpoint_manifest.json", std::ios::out | std::ios::trunc);
            if (manifest.is_open()) {
                manifest << "{\n"
                         << "  \"schema_version\": 2,\n"
                         << "  \"evaluated_generation\": " << generation << ",\n"
                         << "  \"resume_generation\": " << (generation + 1) << ",\n"
                         << "  \"scenario_name\": \"" << jsonEscape(route.scenario_name) << "\",\n"
                         << "  \"world_role\": \"" << jsonEscape(route.world_role) << "\",\n"
                         << "  \"config_path\": \"" << jsonEscape(config_.path().string()) << "\",\n"
                         << "  \"resume_supported\": \"full_population_state\",\n"
                         << "  \"background_species_resume\": true,\n"
                         << "  \"rng_state_resume\": true,\n"
                         << "  \"innovation_tracker_resume\": true,\n"
                         << "  \"speciation_state_resume\": true,\n"
                         << "  \"generation_index_resume\": true,\n"
                         << "  \"checkpoint_state\": \"checkpoint_state.toml\",\n"
                         << "  \"protagonist_population_count\": " << saved << ",\n"
                         << "  \"protagonist_genomes\": [";
                for (std::size_t i = 0; i < saved_files.size(); ++i) {
                    if (i > 0) manifest << ", ";
                    manifest << "\"" << jsonEscape(saved_files[i]) << "\"";
                }
                manifest << "],\n";
                manifest << "  \"background_species\": [";
                for (std::size_t i = 0; i < background_entries.size(); ++i) {
                    if (i > 0) {
                        manifest << ", ";
                    }
                    manifest << "{"
                             << "\"slot_index\":" << background_entries[i].slot_index << ","
                             << "\"archetype\":\"" << jsonEscape(std::string(speciesArchetypeName(background_entries[i].archetype))) << "\","
                             << "\"directory\":\"" << jsonEscape(background_entries[i].directory) << "\","
                             << "\"population_count\":" << background_entries[i].population_count
                             << "}";
                }
                manifest << "],\n"
                         << "  \"me_archive_resume\": " << (route.me_neat_enabled ? "true" : "false")
                         << "\n}\n";
            }
            LOG_INFO("Protagonist gen {} checkpoint saved protagonist={} background_species={} -> {}",
                     generation,
                     saved,
                     background_entries.size(),
                     checkpoint_dir.string());
        }

        // L6 R3 stage 4: advance the persistent main world by the
        // configured tick budget. This runs AFTER all sandbox bookkeeping
        // (NEAT generation step, triple_world promotions, checkpoint
        // save) so the main world's clock is monotonic vs. generation
        // index. With main_world_ticks_per_generation=0 the host stays
        // constructed but quiescent — useful for diagnostics.
        if (main_world_host && tw_cfg.main_world_ticks_per_generation > 0) {
            const double dt = tw_cfg.main_world_tick_dt_seconds;
            for (std::size_t k = 0; k < tw_cfg.main_world_ticks_per_generation; ++k) {
                main_world_host->tick(dt);
            }
            LOG_INFO("MainWorldHost: gen {} advanced {} ticks (dt={:.3f}s, "
                     "cumulative sim_time={:.3f}s tick_calls={})",
                     generation,
                     tw_cfg.main_world_ticks_per_generation,
                     dt,
                     main_world_host->simTimeSeconds(),
                     main_world_host->tickCallCount());
        }

        if (!continue_training) {
            break;
        }

        population = std::move(next_population);
        for (std::size_t i = 0; i < species_contexts.size(); ++i) {
            if (i < next_species_populations.size()) {
                species_contexts[i].population = std::move(next_species_populations[i]);
            }
        }
    }

    // L6 R3 stage 4: end-of-run summary line for the persistent
    // main-world host (only printed when the gate was on for this
    // run). The host itself is destroyed at function exit and its
    // World2D state is NOT persisted to disk in this commit — that
    // is spec § 6 priority 3, deferred.
    if (main_world_host) {
        LOG_INFO("MainWorldHost end-of-run: cumulative sim_time={:.3f}s "
                 "tick_calls={}",
                 main_world_host->simTimeSeconds(),
                 main_world_host->tickCallCount());

        // L6 R3 stage 4c (end-of-training freeze snapshot, MVP):
        // dump the live AgentLayer contents of the persistent main
        // world to <run_dir>/main_world_agents_snapshot/. This is
        // the "训练后丢进生产世界" data path — the JSON manifest
        // captures every alive agent's identity + position so a
        // future Layer 7 viewer (or follow-up training) can rebuild
        // a plausible main-world state without having to replay the
        // entire 80-gen training.
        const auto agent_snapshot_dir = run_dir / "main_world_agents_snapshot";
        const std::size_t snap_count =
            main_world_host->saveAgentsSnapshot(agent_snapshot_dir);
        LOG_INFO("MainWorldHost stage 4c snapshot: wrote {} alive agents to {} "
                 "(cumulative_seed_count={})",
                 snap_count, agent_snapshot_dir.string(),
                 main_world_host->seedCount());
    }

    // L6 R2 stage 2: end-of-run summary. Always dumps final genome
    // counts per archetype for borderland and main_world to
    // triple_world_summary.json in the run_dir (run-local, never
    // overwritten across runs).
    // L6 R2 stage 3 commit 2: when persist_dir is configured, also
    // writes a full pool-only snapshot (manifest + per-genome blobs)
    // for cross-run resume.
    if (tw_cfg.enabled) {
        const auto& border_pools = triple_world.borderland().pools_by_archetype;
        const auto& main_pools = triple_world.mainWorld().pools_by_archetype;
        std::size_t border_total = 0;
        for (const auto& p : border_pools) border_total += p.genomes.size();
        std::size_t main_total = 0;
        for (const auto& p : main_pools) main_total += p.genomes.size();
        std::ofstream tw_summary(run_dir / "triple_world_summary.json");
        if (tw_summary.is_open()) {
            tw_summary << "{\n  \"borderland\": {\n    \"total\": " << border_total
                       << ",\n    \"per_archetype\": [";
            for (std::size_t i = 0; i < border_pools.size(); ++i) {
                if (i > 0) tw_summary << ',';
                tw_summary << border_pools[i].genomes.size();
            }
            tw_summary << "]\n  },\n  \"main_world\": {\n    \"total\": " << main_total
                       << ",\n    \"per_archetype\": [";
            for (std::size_t i = 0; i < main_pools.size(); ++i) {
                if (i > 0) tw_summary << ',';
                tw_summary << main_pools[i].genomes.size();
            }
            tw_summary << "]\n  }\n}\n";
        }
        LOG_INFO("TripleWorldRuntime end-of-run: borderland={} main_world={}",
                 border_total, main_total);

        if (!tw_cfg.persist_dir.empty()) {
            MainWorldSnapshotMetadata meta;
            meta.snapshot_id = static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count());
            meta.sim_time_seconds = 0.0;
            meta.generations_elapsed = params.generations;
            meta.scenario_name = route.scenario_name;
            // Stone Bootstrap commit 3: serialize archetype curriculum
            // unlock state alongside the pool snapshot. Only writes when
            // the curriculum gate was active during this run; otherwise
            // we leave the array empty so legacy snapshot consumers
            // don't even see the new field.
            if (curriculum_persist) {
                meta.archetype_progression.assign(
                    archetype_progression.begin(),
                    archetype_progression.end());
            }
            const std::filesystem::path persist_path(tw_cfg.persist_dir);
            if (MainWorldPersistence::save(triple_world, meta, persist_path)) {
                LOG_INFO("TripleWorldRuntime snapshot written to {} (border={} main={})",
                         tw_cfg.persist_dir, border_total, main_total);
            } else {
                spdlog::error("TripleWorldRuntime snapshot save to {} FAILED", tw_cfg.persist_dir);
            }
        }
    }

    LOG_INFO("ProtagonistEcologyRuntime: training run complete at {}", run_dir.string());
    return 0;
}

void ProtagonistEcologyRuntime::stop() {
    stop_requested_.store(true);
}

}  // namespace neuro::routes::protagonist
