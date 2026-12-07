#pragma once

#include "core/config/Config.h"
#include "core/types/Aliases.h"
#include "core/types/Vec2.h"
#include "core/world/layers/terrain/TerrainGenerator.h"

#include <cstddef>
#include <cstdint>
#include <array>
#include <string>
#include <vector>

namespace neuro::routes::protagonist {

struct ResourceConfig {
    std::size_t count{80};
    float amount{18.0f};
    SimTimeSeconds respawn_seconds{15.0};
    bool dynamic{true};
    float regen_rate{0.2f};
    bool terrain_adjustment_enabled{true};
    // L2.3 v2 (SPECIES_DIFFERENTIATION_SPEC.md § 3.1): plant cell kind
    // spawn weights. Defaults to grass=1.0 / browse=0 / fruit=0 so old
    // tomls (and v9 training) behave exactly like before. Tomls opting
    // into niche partitioning set the 3 weights explicitly under
    // `[world.resources.plant_weights]`.
    float plant_grass_weight{1.0f};
    float plant_browse_weight{0.0f};
    float plant_fruit_weight{0.0f};
};

// A3.S1 communication ablation knobs. Drives the four probes against
// the signal-response stack:
//   None             - default, no ablation
//   Disabled         - emit events are dropped at the runtime layer (no
//                      AgentEmittedSignal published, controlled emitter
//                      skipped). The strongest probe: should drive every
//                      downstream signal metric to 0.
//   ListenerBlind    - emit events are still published, but listener block
//                      treats last_signal_emit as empty (no dense reward,
//                      no halo entry, no peer_signal_heard episodic, no
//                      mask bits in CommunicationMetrics). Isolates
//                      "signal exists" from "listener uses it".
//   OneChannelOnly   - all emit events are forced onto channel 0 at the
//                      subscriber layer. Probes whether multi-channel
//                      semantics are doing real work.
//   Noise            - emit position is perturbed by gaussian noise with
//                      stddev `noise_position_stddev` before reaching
//                      the listener block. Probes whether listeners
//                      depend on precise position vs coarse direction.
enum class SignalAblation : std::uint8_t {
    None = 0,
    Disabled = 1,
    ListenerBlind = 2,
    OneChannelOnly = 3,
    Noise = 4,
};

struct SignalConfig {
    bool enabled{true};
    bool protagonist_emit_enabled{true};
    std::size_t channels{2};
    // Energy cost per unit signal intensity per second. Continuous loud
    // broadcasting should be costly enough that agents use signals sparingly.
    float emit_energy_cost{0.01f};
    std::size_t grid_resolution{64};
    float decay_rate{0.05f};
    float diffusion_rate{0.08f};
    // Controlled emitter (was hard-coded to memory_ablation_signal_response eval).
    // When enabled, the runtime spawns periodic pulses from a fixed/randomised
    // location and (optionally) drops transient food at the emitter site so
    // an agent that learns to follow the signal gets a real reward signal.
    bool controlled_emitter_enabled{false};
    SimTimeSeconds controlled_emitter_period_seconds{30.0};
    float controlled_emitter_offset_radius{18.0f};        // distance from base.center
    float controlled_emitter_offset_jitter{8.0f};         // random episode-level jitter on offset radius
    bool controlled_emitter_randomize_position{false};    // if true, pick a fresh angle each episode
    float controlled_emitter_food_radius{6.0f};           // food drop scatter radius at emitter
    std::size_t controlled_emitter_food_count{2};
    float controlled_emitter_food_amount{15.0f};
    // A3.S1 ablation.
    SignalAblation ablation{SignalAblation::None};
    float noise_position_stddev{1.5f};  // meters; used only when ablation == Noise
};

struct ObjectWorldConfig {
    bool enabled{true};
    std::size_t count{48};
    float damping{0.9f};
    // Physical action costs for protagonist object logistics. Keep the
    // historical defaults tiny for backward compatibility, but expose them
    // so training can make pick/drop oscillation expensive instead of
    // reward-shaping it into a degenerate loop.
    float pickup_energy_cost{0.012f};
    float drop_energy_cost{0.004f};
    // Minimum time before the same pickup/drop actuator can fire again.
    // Zero preserves the legacy every-decision behavior; positive values
    // make object manipulation a physical action rather than a 10 Hz toggle.
    float action_cooldown_seconds{0.0f};
};

struct BaseZoneConfig {
    bool enabled{true};
    Vec2 center{60.0f, 100.0f};
    float radius{18.0f};
    float stockpile_radius{8.0f};
    float nest_radius{10.0f};
    float stockpile_offset{14.0f};
    float nest_offset{-8.0f};
    // (Removed 2026-05-22) `nest_predator_damage_per_second` was a
    // temporary stand-in that gave the nest a magical "predators die on
    // entry" rule so comm_danger_warning eval could produce non-zero
    // survived deltas before the physical shelter mechanism existed. It
    // is gone now: shelter physics comes from completed worksites
    // (WorksiteLayer::enforcePredatorObstacles), as designed in
    // FINAL_STATE_VISION § 3.7 / § 4.6 (emergent shelter L1).
};

struct NurseryLogisticsConfig {
    bool enabled{true};
    float deposit_energy_bonus{8.0f};
    float deposit_fitness_bonus{3.0f};
    float stockpile_snap_radius{6.0f};
};

struct NurserySupplyConfig {
    bool enabled{true};
    std::size_t min_nearby_sticks{8};
    std::size_t replenish_batch{4};
    float near_radius{16.0f};
    float spawn_radius{10.0f};
    SimTimeSeconds cooldown_seconds{25.0};
};

struct CampfireConfig {
    bool enabled{true};
    std::size_t count{2};
    float spawn_radius{16.0f};
    float warmth_radius{11.0f};
    float danger_radius{3.5f};
    float warmth_energy_bonus{0.05f};
    float danger_damage{0.4f};
};

// Prey-side behavior knobs (G1/G2). Defaults reproduce the historical
// hardcoded behavior exactly: two-stage flee off, LargeHerbivore
// damage threshold 9.
struct PreyConfig {
    // G1 two-stage flee ("被打才逃+喘息窗口"): prey treat protagonist-like
    // hunters as threats only within damage_memory_s of the last hit,
    // then alternate burst-flee / rest windows. Applies to background
    // prey archetypes only (protagonist's own FleeCapability is never
    // given these params).
    bool two_stage_flee{false};
    bool flee_vector_sum{false};
    float flee_burst_seconds{0.4f};
    float flee_rest_seconds{2.5f};
    float flee_damage_memory_seconds{6.0f};
    // G2 cooperative prey: LargeHerbivore kill-burst threshold. 0 keeps
    // the built-in 9.0; raise (e.g. 22) so a single protagonist cannot
    // break it alone and hunters must stack damage together.
    float large_herbivore_damage_threshold{0.0f};
};

struct WaterConfig {
    bool enabled{true};
    std::size_t source_count{2};
    float spawn_radius_min{20.0f};
    float spawn_radius_max{42.0f};
    float source_radius{5.0f};
    float drink_radius{3.0f};
    float drink_rate{24.0f};
    bool direction_requires_visibility{false};
};

struct SurvivalConfig {
    bool enabled{true};
    float max_health{100.0f};
    float max_hydration{100.0f};
    float initial_health_ratio{1.0f};
    float initial_hydration_ratio{0.72f};
    float hydration_decay_per_second{0.055f};
    float dehydration_threshold_ratio{0.3f};
    float dehydration_damage_per_second{0.18f};
    float fire_health_damage_per_second{0.45f};
    float warmth_recovery_per_second{0.06f};
    float nest_recovery_per_second{0.1f};
    float injured_threshold_ratio{0.45f};
    // Realism Phase B (2026-05-30): environmental survival-pressure knobs,
    // previously hardcoded as SurvivalStatusLayer ctor defaults (softened
    // 2026-05-24 into a non-lethal "floor"). Exposed so winter cold / hunger
    // pressure can be tuned per-toml. Defaults reproduce the prior hardcoded
    // values exactly -> zero behavior change unless overridden.
    float hunger_damage_threshold{0.9f};
    float hunger_damage_per_second{0.08f};
    float cold_temp_threshold{25.0f};
    float hot_temp_threshold{45.0f};
    float thermal_damage_per_second{0.15f};
};

struct TreeConfig {
    bool enabled{true};
    std::size_t count{10};
    float spawn_radius_min{18.0f};
    float spawn_radius_max{40.0f};
    float trunk_radius{2.4f};
    float max_integrity{16.0f};
    std::size_t wood_yield{3};
    SimTimeSeconds regrow_seconds{240.0};
};

struct WorksiteConfig {
    bool enabled{true};
    std::size_t count{2};
    float spawn_radius{22.0f};
    float interaction_radius{6.0f};
    std::size_t required_sticks{4};
    std::size_t required_stones{2};
    float assembly_rate{0.08f};
    float shelter_energy_bonus{0.03f};
    bool direction_requires_visibility{false};
    // Optional memory probe: worksite direction is only exposed for this
    // many seconds at episode start; 0 disables the time limit.
    float direction_cue_duration_seconds{0.0f};
    // Strict construction experiments can disable anonymous loose-object
    // absorption so required materials must arrive through attributed carried deposits.
    bool passive_absorption_enabled{true};
    // When true the world factory activates the first dormant worksite at
    // bootstrap regardless of world_role. Used by eval tasks that need a
    // ready-to-build site without flipping the whole role to "live" (which
    // would also re-seed objects with extra stones, ignite a campfire, etc).
    bool preactivate{false};
    // Layer 5 R2: distribution of building types when seeding worksites.
    // Sum should be ~1.0; the factory normalizes anyway. Default = all Wall
    // for backward compatibility with v1-v17 training configs.
    float type_dist_wall{1.0f};
    float type_dist_shelter{0.0f};
    float type_dist_storage{0.0f};
    float type_dist_lookout{0.0f};
};

// Craft (spear) prerequisite knobs. Defaults reproduce the historical
// hardcoded behaviour: craft only inside the base, consumes one stone, and
// stones earmarked for unfinished worksites cannot be spent on spears.
// Loosening these is the curriculum lever for bootstrapping craft behaviour.
struct CraftConfig {
    bool require_in_base{true};
    bool require_stone{true};
    bool respect_worksite_reservation{true};
    float activation_threshold{0.5f};
    float energy_cost{0.025f};
};

struct InterventionConfig {
    bool enabled{true};
    float initial_budget{1.4f};
    float max_budget{3.0f};
    float recharge_per_second{0.025f};
    float stress_decay_per_second{0.01f};
    float max_stress{0.85f};
    SimTimeSeconds cooldown_seconds{18.0};
};

struct DayNightConfig {
    bool enabled{true};
    SimTimeSeconds day_length_seconds{800.0};
    float initial_time{0.0f};
};

struct SeasonConfig {
    bool enabled{true};
    SimTimeSeconds season_length_seconds{2400.0};
    SimTimeSeconds start_time_seconds{0.0};
};

// Layer 2 (FINAL_BLUEPRINT.md §2.3): weather system. 6 weather types
// with stochastic transitions; biased by SeasonLayer when present.
struct WeatherConfig {
    bool enabled{true};
    std::uint32_t seed{0};                            // 0 -> auto
    SimTimeSeconds average_duration_seconds{600.0};   // mean state length
    SimTimeSeconds min_duration_seconds{120.0};
    SimTimeSeconds max_duration_seconds{1200.0};
    // Per-type base probabilities (sum ~ 1.0). FINAL_BLUEPRINT defaults.
    float base_prob_clear{0.70f};
    float base_prob_cloudy{0.15f};
    float base_prob_rain{0.10f};
    float base_prob_storm{0.03f};
    float base_prob_highwind{0.015f};
    float base_prob_typhoon{0.005f};
    // Season biases.
    float summer_storm_mult{3.0f};
    float summer_typhoon_mult{4.0f};
    float winter_typhoon_mult{0.0f};
    float winter_rain_mult{0.5f};
};

struct DiseaseConfig {
    bool enabled{true};
    float infection_radius{4.0f};
    float infection_prob{0.012f};
    float infection_duration{260.0f};
    float death_prob{0.03f};
    float initial_infection_rate{0.04f};
};

// Layer 4 (FINAL_BLUEPRINT.md §4): lifecycle + reproduction + lineage.
// Per-species max age (sim sec) used by PopulationLayer to trigger
// natural death (DeathCause::OldAge). Reproduction radius/energy are
// global; each archetype has its own max_age below.
struct PopulationConfig {
    bool enabled{true};
    SimTimeSeconds reproduction_check_interval{5.0};
    float reproduction_radius{8.0f};
    float reproduction_min_energy{60.0f};
    float reproduction_energy_cost{25.0f};
    float juvenile_initial_energy{30.0f};
    float reproduction_cooldown_sec{90.0f};
    float juvenile_initial_cooldown_sec{200.0f};
    float elder_extra_mortality_per_sec{0.0005f};
    std::size_t max_living_agents{600};
    // Nearby same-archetype prey make predator attacks less effective.
    // radius <= 0 disables the mechanism.
    float group_defense_radius{0.0f};
    float group_defense_per_ally{0.0f};
    float group_defense_max_reduction{0.0f};
    // Pack-hunt pressure on large herbivores: solo damage multiplier on big
    // prey drops to pack_hunt_base_mult; each extra predator near the victim
    // adds pack_hunt_per_predator up to pack_hunt_max_mult. Creates the
    // selection pressure for cooperative hunting. Radius 0 disables.
    // Victim-mediated coordination: prey scream when damaged (passive,
    // zero-output capability, no lineage impact). Predators already
    // perceive signals via SignalPerception, so they can evolve to
    // converge on scream sources. distress_channel < 0 disables.
    float distress_scream_channel{-1.0f};
    // Directional signal hearing for background species: appends gradient
    // direction dims AFTER the existing input layout (append-only, so
    // existing NEAT genomes stay valid and can grow connections into the
    // new inputs through ordinary mutation).
    bool directional_signal_enabled{false};
    // Opt-in guard for checkpoint input padding: padding is only valid when
    // every perception extension since the checkpoint was written is strictly
    // append-only at the end of the input layout. Enabling this flag asserts
    // that contract; otherwise shape mismatches stay loud errors.
    bool allow_checkpoint_input_padding{false};
    float distress_scream_intensity{1.5f};
    float pack_hunt_radius{0.0f};
    float pack_hunt_base_mult{1.0f};
    float pack_hunt_per_predator{0.0f};
    float pack_hunt_max_mult{1.0f};
    std::uint32_t seed{0};
    // L4 perf throttle: max spawns per reproduction tick (default 1).
    std::size_t max_spawns_per_tick{1};

    // Per-archetype max age (sim sec). 0 disables aging. These are
    // tuned so that species with long generation times (apex) live
    // longer than rapid-turnover species (rabbit/forager).
    SimTimeSeconds max_age_protagonist{2400.0};
    SimTimeSeconds max_age_large_herbivore{1800.0};
    SimTimeSeconds max_age_small_forager{900.0};
    SimTimeSeconds max_age_apex_predator{2400.0};
    SimTimeSeconds max_age_pack_hunter{1500.0};
    SimTimeSeconds max_age_ambush_predator{1500.0};
    SimTimeSeconds max_age_scavenger{1200.0};
    SimTimeSeconds max_age_omnivore{1500.0};
    SimTimeSeconds max_age_rabbit{600.0};
};

struct MemoryTrialConfig {
    bool enabled{false};
    bool leak_free_cue_channels{false};
    SimTimeSeconds cue_duration_seconds{2.0};
    float cue_radius{10.0f};
    SimTimeSeconds hold_duration_seconds{0.0};
    SimTimeSeconds choice_deadline_seconds{18.0};
    float target_radius{8.0f};
    float success_fitness_bonus{24.0f};
    float failure_fitness_penalty{6.0f};
};

struct ProgressionConfig {
    bool enabled{true};
    std::size_t first_fire_stick_threshold{4};
    std::size_t worksite_unlock_deposit_threshold{4};
    std::size_t worksite_unlock_stone_threshold{1};
    std::size_t stone_unlock_deposit_threshold{3};
    std::size_t heavy_unlock_deposit_threshold{12};
    std::size_t second_fire_deposit_threshold{16};
    std::size_t heavy_unlock_stone_threshold{2};
    std::size_t second_fire_stone_threshold{3};
    std::size_t stone_unlock_count{10};
    std::size_t heavy_unlock_count{6};
    float unlock_radius_min{24.0f};
    float unlock_radius_max{42.0f};
    SimTimeSeconds event_min_interval_seconds{20.0};
    SimTimeSeconds event_max_interval_seconds{80.0};
};

struct SimulationTimeConfig {
    SimTimeSeconds substep_dt{0.1};
    std::size_t max_substeps_per_advance{16};
    SimTimeSeconds preview_duration_seconds{1.0};
};

struct ComputeConfig {
    bool protagonist_dense_gpu_enabled{true};
    // G1: route protagonist agents through a batched dense forward
    // (single CUDA call, or CPU reference path when CUDA not available).
    // Disabled by default until validated.
    bool protagonist_batched_dense_enabled{false};
    // Force CPU even when CUDA is ready. Used by tests / debugging.
    bool protagonist_batched_dense_force_cpu{false};
    // Opt-in prototype: replace only the dense cognition trunk with a
    // bottleneck-CfC recurrent core. External memory systems remain present
    // for compatibility but are no longer part of the recurrent input path.
    bool protagonist_recurrent_cfc_enabled{false};
    // Ablation: zero the recurrent CfC hidden state before every decision tick.
    // This preserves the same genome/input layout while removing recurrence.
    bool protagonist_recurrent_cfc_reset_each_tick{false};
    std::size_t protagonist_recurrent_cfc_hidden_dim{128};
    std::size_t protagonist_recurrent_cfc_backbone_dim{64};
    // Opt-in CTM-lite prototype: a small recurrent latent state performs
    // several internal micro-ticks per world tick, keeps a short activation
    // trace, and uses fixed-pair synchronization features for the action head.
    bool protagonist_ctm_lite_enabled{false};
    std::size_t protagonist_ctm_lite_hidden_dim{96};
    std::size_t protagonist_ctm_lite_internal_ticks{3};
    std::size_t protagonist_ctm_lite_trace_length{4};
    std::size_t agent_decision_threads{0};
};

struct ProtagonistBrainConfig {
    std::size_t count{32};
    std::size_t hidden_dim{512};
    std::size_t memory_cells{48};
    std::size_t memory_slots{64};
    std::size_t read_heads{4};
    std::size_t action_dim{13};
    bool memory_cognition_enabled{true};
    bool spatial_memory_writes_enabled{true};
    bool episodic_memory_writes_enabled{true};
    bool social_memory_writes_enabled{true};
    bool goal_manager_enabled{true};
    bool goal_action_assist_enabled{false};
    float goal_action_assist_probability{1.0f};
    float goal_action_assist_final_probability{-1.0f};
    std::size_t goal_action_assist_fade_generations{0};
    bool goal_action_assist_episode_split_enabled{false};
    float goal_action_assist_unassisted_fitness_weight{1.0f};
    bool predator_warn_enabled{true};
    bool hunt_enabled{true};
    float hunt_radius{5.0f};
    float hunt_damage{10.0f};
    float hunt_energy_gain{6.0f};
    float hunt_cost{0.02f};
    // Chop curriculum knobs. Defaults reproduce the historical hardcoded
    // values (radius 6, damage 6/s, cost 0.02/s); raising radius/damage is
    // the curriculum lever for bootstrapping chop behaviour, mirroring the
    // world.craft.* knobs for craft.
    float chop_radius{6.0f};
    float chop_damage{6.0f};
    float chop_energy_cost{0.02f};
    // D-136 audit (chop progress PBRS): dense fitness paid per point of
    // tree integrity actually removed (added directly via addFitness by
    // ChopTreeCapability). A full 16-integrity fell trickles in
    // 16 * this as a dense trail toward the one-shot ChopCompleted
    // reward, giving NEAT a selection gradient on PARTIAL chops. Bounded
    // by real integrity damage (trees are finite, regrow slowly), so it
    // cannot be farmed by output-spamming away from trees. 0 = off.
    float chop_progress_reward{0.05f};
    // L5 #6: when true, attaches ChooseBuildingTypeCapability (4 extra
    // outputs) so the protagonist softmax-votes which BuildingType the
    // next dormant worksite becomes. Default off so existing checkpoints
    // and toml configs keep working unchanged. When enabled, the toml
    // must bump action_dim by +4 to match the new capability output.
    bool building_type_choice_enabled{false};
};

struct SpeciesSlotConfig {
    std::string archetype{"large_herbivore"};
    std::size_t count{0};
    std::size_t max_living{0};
};

// L2.4 v2 (SPECIES_DIFFERENTIATION_SPEC.md § 4 autocurriculum). A
// per-episode "scenario" override. Each generation samples a template
// (weighted) and applies its overrides on top of the base toml before
// the episode bootstraps. ACCEL-style regret-based weighting (spec
// § 4.1) is deferred to L2.5 - this v0 uses static weights only.
struct TaskTemplateOverride {
    std::string archetype;
    std::size_t count{0};
};
struct TaskTemplate {
    std::string name{"default"};
    float weight{1.0f};
    // L2.6 v12: declared difficulty (1.0 = easy, 2.0 = hard, etc.).
    // Used by the Hard-Tasks-First scheduler in early generations.
    // No effect on training when task_template_hard_first_generations
    // = 0. Default 1.0 (treat as ordinary task).
    float difficulty{1.0f};
    bool has_protagonist_count{false};
    std::size_t protagonist_count{0};
    bool has_worksite_count{false};
    std::size_t worksite_count{0};
    bool has_tree_count{false};
    std::size_t tree_count{0};
    std::vector<TaskTemplateOverride> background_overrides;  // archetype -> count
    bool has_drive_weight{false};
    double drive_weight{0.0};
    bool has_outcome_weight{false};
    double outcome_weight{1.0};
    bool has_worksite_completion_reward{false};
    float worksite_completion_reward{0.0f};
    bool has_shelter_camp_reward{false};
    float shelter_camp_reward{0.0f};
    bool has_worksite_preactivate{false};
    bool worksite_preactivate{false};
    // L5 #11: optional hard "must build to survive" gate. When enabled,
    // every protagonist that survives the episode WITHOUT contributing
    // to at least one completed worksite during the episode receives a
    // large fitness penalty (or, equivalently, is rewarded only if it
    // built). Encodes the BLUEPRINT scenario "the world goes lethal
    // unless you build a shelter" without needing predator gating.
    bool has_must_build_to_survive{false};
    bool must_build_to_survive{false};
    bool has_must_build_penalty{false};
    float must_build_penalty{200.0f};
};

// L5 #9: per-agent DNC memory option for background species. When
// enabled, every background NEAT brain gets +read_vector_dim sensory
// inputs (read vectors) and +interfaceDim outputs (write/read interface).
// The DNC state lives in the route-level BackgroundMemoryLayer keyed by
// AgentId. Default off so existing checkpoints keep loading.
struct BackgroundMemoryConfig {
    bool enabled{false};
    std::size_t slots{4};
    std::size_t word_size{2};
    std::size_t read_heads{1};
    // When true, only predator archetypes (apex/pack/ambush) carry DNC memory;
    // prey species keep reactive-only brains so their evolved genomes remain
    // checkpoint-compatible. This isolates predator cognition as the sole
    // experimental variable in architecture-variant studies.
    bool predator_only{false};
};

struct BackgroundBrainConfig {
    bool mate_seek_enabled{false};
    bool prey_seek_enabled{false};
    bool forage_seek_enabled{false};
    bool carrion_seek_enabled{false};
    float prey_seek_sense_radius{110.0f};
    float forage_seek_hunger_threshold{0.08f};
    bool cave_perception_enabled{false};
    bool cave_refuge_seek_enabled{false};

    std::size_t forager_count{0};
    std::size_t predator_count{0};
    std::size_t ambient_count{0};
    std::size_t hidden_dim{32};
    std::vector<SpeciesSlotConfig> slots{};
    BackgroundMemoryConfig dnc_memory{};
};

struct ProtagonistEcologyConfig {
    std::uint32_t random_seed{42};
    std::string world_role{"train"};
    std::string scenario_name{"bootstrap"};
    Vec2 world_size{200.0f, 200.0f};
    SimulationTimeConfig sim_time{};
    ComputeConfig compute{};
    bool terrain_enabled{true};
    TerrainParams terrain{};
    // Exposed-border badlands: cells near the hard map edge cost extra energy
    // and can optionally exert inward pressure, reducing the geometric
    // "edge is safer" exploit without rewarding any particular behavior.
    struct EdgeExposureConfig {
        bool enabled{false};
        float margin{20.0f};
        float energy_drain_per_second{0.08f};
        float inward_push_per_second{0.0f};
        bool push_predators{true};
    };
    EdgeExposureConfig edge_exposure{};
    ResourceConfig resources{};
    SignalConfig signal{};
    ObjectWorldConfig objects{};
    BaseZoneConfig base{};
    NurseryLogisticsConfig nursery{};
    NurserySupplyConfig nursery_supply{};
    CampfireConfig campfire{};
    PreyConfig prey{};
    WaterConfig water{};
    SurvivalConfig survival{};
    TreeConfig tree{};
    WorksiteConfig worksite{};
    CraftConfig craft{};
    InterventionConfig intervention{};
    ProgressionConfig progression{};
    DayNightConfig day_night{};
    SeasonConfig season{};
    WeatherConfig weather{};   // Layer 2 (FINAL_BLUEPRINT)
    DiseaseConfig disease{};
    PopulationConfig population{};   // Layer 4 (FINAL_BLUEPRINT)
    // Layer 8 R1 (FINAL_BLUEPRINT.md S8.1): Lamarckian online weight
    // adaptation. When enabled, background NeatBrain.hebbianUpdate is
    // called each tick scaled by per-tick reward sign. Default off.
    struct LamarckianConfig {
        bool enabled{false};
        float learning_rate{0.001f};
        float reward_threshold{0.05f};  // only update when |reward|>threshold
    };
    LamarckianConfig lamarckian{};
    // L6 R2 stage 2: in-process three-world migration. When enabled, the
    // training loop calls TripleWorldRuntime::promoteExternalToBorderland
    // every generation (top-K by fitness, per archetype), and
    // TripleWorldRuntime::promoteBorderlandToMain every
    // borderland_to_main_period_gens. Default off so existing training
    // configs are unaffected.
    struct TripleWorldConfig {
        bool enabled{false};
        std::size_t top_k_protagonist_per_gen{4};
        std::size_t top_k_background_per_gen{2};
        std::size_t borderland_to_main_period_gens{50};
        std::size_t borderland_to_main_top_k_protagonist{8};
        std::size_t borderland_to_main_top_k_background{4};
        // L6 R2 stage 3 commit 1: cap borderland pool size per archetype to
        // prevent the stage-2 append-only protocol from growing the pool
        // unboundedly. Cull happens AFTER each sandbox→borderland promote
        // (so the new entries get to compete with the old). 0 = unbounded
        // (legacy behavior). Default 32 = 8 promote-windows worth of
        // top_k_protagonist_per_gen=4.
        std::size_t borderland_max_pool_per_archetype{0};
        // L6 R2 stage 3 commit 2: pool-only snapshot persistence path.
        // When set, the runtime tries to load borderland+main_world
        // pools from this dir on startup, and writes them back at the
        // end of the run. Empty (default) = no disk persistence.
        std::string persist_dir;
        // L6 R2 stage 3 commit 3: extinction rescue (spec invariant #4).
        // When > 0, every generation the runtime checks each main_world
        // archetype pool; if any is empty, it pulls top-K (by stashed
        // fitness) from the borderland slot of the same archetype to
        // re-seed main_world. 0 = disabled (legacy behavior).
        std::size_t extinction_rescue_top_k{0};
        // L6 R3 stage 3 commit B: in-place borderland evaluation period.
        // Every N generations the runtime calls
        // TripleWorldRuntime::evaluateBorderland for each archetype with
        // a non-empty borderland pool, so the stashed fitness reflects
        // borderland-side selection pressure rather than the sandbox
        // snapshot taken at promotion time. 0 = disabled (legacy
        // behavior). The current eval_fn is a no-op identity (returns
        // the existing stashed fitness) so the pipeline is wired but
        // semantically inert; commit C will plug in a real eval that
        // builds a temporary borderland World2D and ticks N steps.
        std::size_t borderland_eval_period_gens{0};
        // Aging factor applied to the previous stashed fitness BEFORE
        // mixing in the fresh eval. 1.0 = no aging (default), < 1.0 =
        // old high scores erode so a genome that stops performing
        // gradually loses its lead. Recorded fitness is always
        // max(aged_old, fresh).
        double borderland_eval_aging_factor{1.0};
        // L6 R3 stage 3 commit C: 50-generation 物种延续 gate (spec
        // § 1.2). When > 0, an archetype's borderland pool must have
        // accumulated at least this many evaluateBorderland calls
        // before its genomes are eligible for promoteBorderlandToMain.
        // The pool is otherwise valid (top-K still computed), just
        // skipped for that one promote window. Default 0 = disabled =
        // legacy behavior (any borderland pool can promote).
        std::size_t borderland_min_continuity_gens{0};
        // L6 R3 stage 3 commit J: per-weight Gaussian sigma applied to
        // every borderland genome BEFORE each mini-tick eval. Without
        // mutation, evaluateBorderland is pure selection — same genome
        // always scores the same and the pool can't truly evolve.
        // Small values (e.g. 0.005-0.02) match the sandbox NEAT
        // weight_perturb_sigma scale so borderland exploration stays
        // local. 0.0 (default) = no mutation, keeps behavior identical
        // to commit I.
        double borderland_mutate_sigma{0.0};
        // L6 R3 stage 3 commit K: Bernoulli rates matching the
        // sandbox NEAT mutate pattern. Per weight:
        //   reset (mutate_reset_rate)  -> w = N(0, 1)
        //   perturb (mutate_perturb_rate) -> w += N(0, mutate_sigma)
        // Defaults (1.0/0.0) reproduce commit J's "always perturb"
        // for backwards compatibility. To match sandbox NEAT, set
        // perturb_rate=0.8 + reset_rate=0.05.
        double borderland_mutate_perturb_rate{1.0};
        double borderland_mutate_reset_rate{0.0};
        // L6 R3 stage 3 commit L: structural NEAT mutation rates for
        // the borderland pool. Per-genome Bernoulli rates that
        // determine whether a NeatGenome attempts add-connection or
        // add-node this generation. Mirrors sandbox NEAT
        // evolution.neat.add_connection_rate / .add_node_rate (which
        // default to 0.10 / 0.04 there). Defaults here are 0 (off) so
        // existing borderland configs are unchanged; turning these on
        // lets a background-species borderland pool grow new structure
        // without depending on the sandbox NEAT generation step.
        // ProtagonistGenome (dense weight blocks) is silently skipped;
        // only NeatGenome receives structural changes.
        double borderland_mutate_add_conn_rate{0.0};
        double borderland_mutate_add_node_rate{0.0};
        // L6 R3 stage 4 (LAYER6_THREE_WORLDS_SPEC § 1.3 + § 2.5,
        // PRODUCTION_WORLD_LIFECYCLE_SPEC invariant #1): persistent
        // main-world continuous tick. When enabled, the training
        // runtime builds a MainWorldHost (one World2D, never reset)
        // alongside the NEAT pools, and advances it by
        // main_world_ticks_per_generation × main_world_tick_dt_seconds
        // of simulated time at the end of every sandbox generation.
        // This realizes "主世界永不 reset" in memory.
        //
        // Out of scope of this gate (priority 3 / future commits):
        // disk serialization of the main-world physical state,
        // automatic borderland→main_world agent seeding, in-world
        // reproduction. The pool-side promotion still runs whether or
        // not this gate is on.
        //
        // Default off so existing training configs are unaffected.
        bool main_world_continuous_tick_enabled{false};
        // Per-tick simulated dt for the persistent main world. The
        // World2D itself accumulates time; the host clamps each call
        // to >0 (negative/zero is a no-op).
        double main_world_tick_dt_seconds{1.0};
        // How many tick() calls to issue at the end of each sandbox
        // generation. 0 = host is constructed but never ticked (lets
        // callers exercise the construction-only path for diagnostics).
        std::size_t main_world_ticks_per_generation{10};
    };
    TripleWorldConfig triple_world{};
    // Stone Bootstrap commit 2 (STONE_BOOTSTRAP_PERSISTENCE_PROPOSAL.md
    // option D): cross-episode curriculum unlock state persistence.
    // When enabled, the runtime keeps a per-archetype
    // ArchetypeProgressionState across episode boundaries; each new
    // episode's NurseryProgressionLayer is pre-seeded from that state
    // so the protagonist doesn't have to re-earn "stone unlock" from
    // zero every single episode. Default off so existing training
    // configs are unaffected.
    struct CurriculumConfig {
        bool archetype_progression_persistence_enabled{false};
    };
    CurriculumConfig curriculum{};
    MemoryTrialConfig memory_trial{};
    ProtagonistBrainConfig protagonist{};
    BackgroundBrainConfig background{};
    // L2.4 v2: list of task templates for autocurriculum. When empty
    // (default), the training loop uses the toml's base setup
    // unchanged across all episodes. When non-empty, episodes draw
    // from this list.
    std::vector<TaskTemplate> task_templates{};
    // L2.6 v11: when true (default), all episodes WITHIN one generation
    // see the SAME sampled task_template. The neural net thus has time
    // to learn a stable strategy across the 6-episode evaluation. NEAT
    // selection across generations still rotates through templates.
    // Setting this false restores v10 per-episode resampling, which
    // we found shatters emergent build/hunt/co-presence behaviour
    // because the same network is averaged across 6 conflicting envs.
    bool task_template_stable_within_generation{true};
    // L2.6 v12 (PEARL/RL² context-conditioned policy): when true
    // (default), the protagonist brain receives an 8-onehot input
    // encoding the current task_template index, so a single network
    // can learn task-specific behaviour (proactive_build chops vs
    // wave_attack defends vs mixed_ecology survives) without needing
    // to delete templates from the pool. Set false for ablation.
    bool task_context_perception_enabled{true};
    // L2.7 v13 (HRL worker conditioning): when true (default), the
    // protagonist brain receives a 13-onehot of the current GoalType
    // (Explore/FindWater/.../RestNearFire). Lets the network learn
    // goal-conditioned worker policies on top of the rule-based
    // GoalManager. Set false to ablate (network must reverse-engineer
    // goal from the 1-scalar dim 32 of MemoryCognitionPerception).
    bool goal_context_perception_enabled{true};
    // Realism (2026-05-30): when true, protagonists also perceive the
    // ambient environment (time-of-day, season, weather) — mirroring the
    // sensors background species already carry via attachBackgroundCommonSensors.
    // Adds TimeOfDay(2)+Season(2)+Weather(6) input dims, each gated on the
    // corresponding world layer being enabled. This changes the protagonist
    // genome input_dim, so enabling it starts a fresh lineage. Default false
    // keeps existing checkpoints loadable.
    bool protagonist_environment_perception_enabled{false};
    // Candidate-1 (decision_round_9): "sharpen perceptual encoding". Replaces
    // the linear time/season scalars with circular sin/cos phase pairs and adds
    // a body-temperature trend d(core_temp)/dt via ProtagonistRhythmPerception
    // (+5 input dims). Like the environmental toggle this changes the genome
    // input_dim, so enabling it starts a fresh lineage. Default false keeps
    // existing checkpoints loadable.
    bool protagonist_rhythm_perception_enabled{false};
    // Candidate-2 (decision_round_10): homeostatic warmth-drive goal channel.
    // Adds +2 input dims -> fresh lineage. Independent of candidate-1; NOT
    // stacked. Default false keeps existing checkpoints loadable.
    bool protagonist_warmth_drive_enabled{false};
    // Border proprioception (2026-06-10 Devin): normalized position + wall
    // closeness ramps via BorderPerception (+4 input dims). Changes input_dim
    // -> fresh lineage. Default false keeps existing checkpoints loadable.
    bool protagonist_border_perception_enabled{false};
    // Realism (2026-06): cave perception. Adds +4 input dims (in-cave flag,
    // unit direction to nearest cave, normalized distance) so cave-seeking /
    // sheltering is learnable. Changes input_dim -> fresh lineage. Default
    // false keeps existing checkpoints loadable.
    bool protagonist_cave_perception_enabled{false};
    // ── One-pot unified bloodline (2026-06-01) ─────────────────────────────
    // Master switch for the unified A–F bloodline. When true, the protagonist
    // input encoding UNCONDITIONALLY reserves all forward-compatible perception
    // dims (self-heading +2, kin +3, territory +4, world-history +2 = +11),
    // zero-filled while their feature logic is disabled. This locks input_dim
    // ONCE so phases C→F can be switched on later WITHOUT changing the genome
    // dimension (no lineage reset). Default false keeps existing checkpoints
    // loadable; enabling it starts the single unified lineage.
    bool protagonist_unified_encoding_enabled{false};
    // Phase C: limited field-of-view + terrain occlusion gating of the
    // exteroceptive senses (currently DangerPerception/fire). When enabled, a
    // world target outside the view cone or behind terrain is written as
    // not-sensed (zeros), forcing reliance on memory + the internal clock.
    bool protagonist_fov_enabled{false};
    // FOV view-cone half-angle annealing schedule (degrees) as a function of the
    // evolution generation: difficulty = f(generation). Start wide (easy,
    // near-omniscient) and narrow to the target over [start_gen, end_gen], then
    // hold. Set start == end for a fixed (non-annealed) cone.
    double fov_anneal_start_gen{0.0};
    double fov_anneal_end_gen{45.0};
    double fov_start_half_angle_deg{180.0};
    double fov_end_half_angle_deg{70.0};
    // When true, terrain line-of-sight occlusion is applied in addition to the
    // view cone (TerrainLayer::isVisible).
    bool fov_occlusion_enabled{true};
    // Runtime-stamped current generation, set per-generation by the evolution
    // loop before world build (NOT read from toml). Used by createProtagonist to
    // compute the annealed view-cone for this generation. Deterministic.
    std::size_t current_generation{0};
    // L2.7 v13 (HRL sub-rewards): per-goal-type completion reward
    // weights. Index = GoalType int value (0..12). reward delta per
    // tick = goal_completion_rewards[g] * agent.goalCompletionThisTick(g).
    // Default values are set in protagonistEcologyConfigFromConfig and
    // tuned to balance roughly with v12 outcome_weight scale (so e.g.
    // a worksite completion gives ~+20 here in addition to the v9-style
    // worksite_completion_reward * outcome_weight). Toml keys live
    // under [reward.goal_completion] (drink, food, gather_stick, etc.).
    // L6 R3 training audit (2026-05-25): throws went 1700-22000/gen
    // through long_run #10 with 14% accuracy = significant inventory
    // waste (stones/spears that could have been deposited at worksites
    // were thrown instead). Adding slot 13 (ThrowAttempt) lets us pay
    // a per-throw penalty via the existing HRL sub-reward path; slot
    // is OUTSIDE the GoalType enum (Count=13) so it doesn't pollute
    // GoalContextPerception. Slots 14/15 reserved for future audit
    // signals.
    std::array<float, 16> goal_completion_rewards{};
    // L2.6 v12 (ACCEL regret-based curriculum): when true, the static
    // [[evolution.task_templates.weight]] is dynamically multiplied by
    // (1 + regret_score) where regret_score is a rolling estimate of
    // (best_fitness - avg_fitness) gap on that template. High-regret
    // templates ("agent ALMOST solves it") are prioritised, which is
    // the standard ACCEL principle (Parker-Holder 2022).
    bool task_template_dynamic_weight{true};
    // L2.6 v12 (Hard-Tasks-First, SMT ICML 2024): in early generations
    // (gen < this many), templates with declared higher difficulty
    // get an extra weight multiplier so the network is forced to
    // confront hard tasks first. After the warm-up window, templates
    // weight equally. Disable by setting to 0.
    std::size_t task_template_hard_first_generations{20};

    // L2.8 v14 ME-NEAT (MAP-Elites + NEAT). Replaces single-fitness NEAT
    // selection with quality-diversity. When enabled, every generation a
    // QualityDiversityArchive is built keyed on a 2D behaviour descriptor
    // (chops x worksites+crafts). Each cell keeps the highest-fitness
    // genome. For breed selection, evaluated[].fitness is shaped so that
    // archive cell elites keep their fitness while non-elites are
    // suppressed by me_neat_non_elite_weight, biasing EliteSelection +
    // TournamentSelection toward cell elites. Stepping stones in long
    // compositional chains (e.g. "chop a lot + build 1 worksite") are
    // preserved because they hold a unique cell rather than being
    // out-fitnessed by a different cell's specialist.
    bool me_neat_enabled{false};
    int me_neat_chops_bin_size{20};       // x-axis bucket: chops per cell
    int me_neat_workcraft_bin_size{2};    // y-axis bucket: (build+craft) per cell
    int me_neat_max_bins{5};              // grid is N x N (default 5x5 = 25 cells)
    // L2.9 v17: optional 3rd BD axis (hunt count). When hunt_max_bins=1
    // (default) the archive is the legacy 2D N x N grid; when > 1 the
    // archive becomes N x N x hunt_max_bins. Used to prevent ME-NEAT
    // archive from squeezing out hunting genes (v15/v16 hunts regression
    // 0.66x-0.66x baseline). Default disabled for backward-compat.
    int me_neat_hunt_bin_size{0};         // z-axis bucket: hunts per cell (0 = disable)
    int me_neat_hunt_max_bins{1};         // z-axis cell count (1 = 2D)
    // L2.9 v18 CVT-MAP-Elites (Vassiliades 2017 IEEE TEC). Grid mode
    // suffers from curse of dimensionality (Vassiliades 2017 §6.B: "the
    // performance of MAP-Elites deteriorates" beyond 2-6 dim). CVT
    // replaces the fixed N x N x M grid with k Voronoi cells around k
    // centroids placed by Lloyd's k-means, so selective pressure stays
    // constant regardless of BD dimensionality. Default disabled for
    // backward-compat with v14-v17.
    bool me_neat_cvt_enabled{false};
    int me_neat_cvt_num_centroids{64};       // k: number of Voronoi cells
    int me_neat_cvt_samples_per_centroid{100};  // k-means initialisation density
    int me_neat_cvt_kmeans_iters{32};        // Lloyd iterations
    bool me_neat_lifetime_archive_enabled{false};
    // When 0 < w < 1, non-elite genomes have their fitness multiplied
    // by w during reproduce. EliteSelection then naturally lifts cell
    // elites into the survivor set, and tournament samples favour them.
    // 0.05 = strong suppression (close to "only cell elites survive");
    // 1.0 = no suppression (archive only used for metrics).
    double me_neat_non_elite_weight{0.05};

    // L2.9 v15 "real" ME-NEAT (Mouret 2015 Tutorial + Nilsson 2021 PGA-MAP-Elites
    // + Vassiliades 2018 iso+line operator). v14/v14b's implicit fitness
    // shaping kept me_coverage stuck at 4% because EliteSelection +
    // Tournament still selected on the v13 fitness gradient; the archive
    // never drove reproduction. v15 routes breeding through the archive
    // itself when archive_breeding=true:
    //
    //   * me_neat_archive_breeding=true: parents are sampled uniformly
    //     from filled archive cells (not tournament). Each cell elite
    //     is preserved as-is (no fitness suppression dance needed).
    //   * me_neat_init_generations: in the first N gens, *all* new
    //     offspring come from random crossovers regardless of fitness,
    //     to seed the archive (Nilsson 2021 "initialization phase").
    //   * me_neat_line_sigma > 0: switch crossover from uniform pick
    //     (a[i] or b[i]) to iso+line: child[i] = a[i] + alpha*(b[i]-a[i])
    //     with alpha ~ N(0, line_sigma). Empirically extends along the
    //     line between two elites, the "elite hypervolume" of Vassiliades
    //     2018, giving 4x more coverage than uniform crossover.
    //   * me_neat_mutation_boost: multiplier on weight_perturb_sigma
    //     used only on v15 archive-breeding path. Default 1.0 = no
    //     change; 2.0+ adds extra exploration noise to break premature
    //     convergence.
    bool me_neat_archive_breeding{false};
    // Deliberate archive-reset experiments may resume from a checkpoint copy
    // whose me_archive files were removed. Keep the default refusal, but make
    // the experiment explicit in TOML instead of relying on a shell env var.
    bool me_neat_allow_archive_rebuild_on_resume{false};
    std::size_t me_neat_init_generations{10};
    double me_neat_line_sigma{0.0};
    double me_neat_mutation_boost{1.0};

    // Density auto-scaling: when enabled, resource/species counts and
    // spawn radii are automatically scaled relative to a reference world
    // size. TOML values become "base counts at reference size"; the
    // runtime multiplies by (actual_area / reference_area) for counts
    // and sqrt(ratio) for distances. Agent only needs to adjust
    // world.size — density stays consistent automatically.
    bool density_auto_scale{false};
    Vec2 density_reference_size{600.0f, 600.0f};

    bool isTrainRole() const;
    bool isEvalRole() const;
    bool isLiveRole() const;
    bool isBorderlandRole() const;   // L6 R1
    bool isMainWorldRole() const;    // L6 R1

    // Scale resource counts and spawn radii by world area ratio.
    // Called automatically at end of fromConfig when density_auto_scale=true.
    void applyDensityScaling();

    static ProtagonistEcologyConfig fromConfig(const config::Config& config);
};

}  // namespace neuro::routes::protagonist
