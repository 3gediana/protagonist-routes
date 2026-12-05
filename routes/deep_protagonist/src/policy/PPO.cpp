#include "policy/PPO.hpp"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <numeric>
#include <random>
#include <stdexcept>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace dp::policy {

namespace {

// Append one activation frame to a [B,D,M] ring trace and drop the oldest
// frame. narrow+cat keeps this as one functional GPU kernel path (no per-neuron
// or per-memory-slot loops, and no CPU synchronisation).
inline torch::Tensor ring_push_ctm(const torch::Tensor& trace,
                                   const torch::Tensor& x) {
    constexpr int D = ActorCriticImpl::CTM_D;
    constexpr int M = ActorCriticImpl::CTM_M;
    TORCH_CHECK(trace.dim() == 3 && trace.size(1) == D && trace.size(2) == M,
                "CTM trace must be [B,D,M]");
    TORCH_CHECK(x.dim() == 2 && x.size(0) == trace.size(0) && x.size(1) == D,
                "CTM activation must be [B,D]");
    return torch::cat({trace.narrow(2, 1, M - 1), x.unsqueeze(2)}, /*dim=*/2);
}

// Rebuild (z,A,Z) from the flattened transition state z|A|Z. `flat` is a batch
// of stale rollout snapshots and therefore an input constant, exactly like the
// old recurrent h_in snapshot: PPO does not backpropagate through time here.
inline CTMStateTuple unflatten_ctm_state(const torch::Tensor& flat) {
    constexpr int D = ActorCriticImpl::CTM_D;
    constexpr int M = ActorCriticImpl::CTM_M;
    constexpr int A0 = ActorCriticImpl::CTM_A_OFFSET;
    constexpr int Z0 = ActorCriticImpl::CTM_ZTRACE_OFFSET;
    const int64_t B = flat.size(0);
    TORCH_CHECK(flat.dim() == 2 && flat.size(1) == ActorCriticImpl::CTM_STATE_DIM,
                "flattened CTM state must be [B,CTM_STATE_DIM]");
    auto z = flat.narrow(1, 0, D);
    auto a = flat.narrow(1, A0, D * M).reshape({B, D, M});
    auto zt = flat.narrow(1, Z0, D * M).reshape({B, D, M});
    return std::make_tuple(z, a, zt);
}

void expect_shape(const torch::Tensor& t,
                  std::initializer_list<int64_t> shape,
                  const char* name) {
    TORCH_CHECK(t.defined(), name, " is undefined");
    TORCH_CHECK(static_cast<size_t>(t.dim()) == shape.size(), name,
                " rank mismatch: got ", t.dim(), " want ", shape.size());
    size_t i = 0;
    for (int64_t want : shape) {
        TORCH_CHECK(t.size(static_cast<int64_t>(i)) == want, name,
                    " dim ", i, " mismatch: got ", t.size(static_cast<int64_t>(i)),
                    " want ", want,
                    ". This checkpoint is not a faithful-CTM checkpoint; GRU-era "
                    "checkpoints are intentionally unsupported after the project restart.");
        ++i;
    }
}

// Project restart: validate the loaded archive as a faithful-CTM network rather
// than silently adopting GRU-era tensor shapes. torch::load otherwise uses
// set_data and can make a module internally inconsistent without raising.
void validate_ctm_architecture(const ActorCritic& module) {
    using A = ActorCriticImpl;
    expect_shape(module->encoder->weight,      {A::CTM_D, A::OBS_DIM},        "encoder.weight");
    expect_shape(module->synapse->weight,      {A::CTM_D, 2 * A::CTM_D},      "synapse.weight");
    expect_shape(module->cont_mean->weight,    {A::CONT_DIM, A::HIDDEN},      "cont_mean.weight");
    expect_shape(module->disc_logits->weight,  {A::DISC_CATS, A::HIDDEN},     "disc_logits.weight");
    expect_shape(module->value->weight,        {1, A::HIDDEN},                "value.weight");
    expect_shape(module->successor->weight,    {A::SF_DIM, A::HIDDEN},        "successor.weight");
    expect_shape(module->disc_trunk->weight,   {A::DISC_HID, A::OBS_DIM},     "disc_trunk.weight");
    expect_shape(module->disc_trunk_mem->weight,
                 {A::DISC_HID, A::OBS_DIM + A::HIDDEN},                       "disc_trunk_mem.weight");
    expect_shape(module->disc_head2->weight,   {A::DISC_CATS, A::DISC_HID},   "disc_head2.weight");
    expect_shape(module->value_tech->weight,   {1, A::HIDDEN},                "value_tech.weight");
    expect_shape(module->nlm_w1, {A::CTM_D, A::CTM_P, A::CTM_M},              "nlm_w1");
    expect_shape(module->nlm_b1, {A::CTM_D, A::CTM_P},                        "nlm_b1");
    expect_shape(module->nlm_w2, {A::CTM_D, A::CTM_P},                        "nlm_w2");
    expect_shape(module->nlm_b2, {A::CTM_D},                                  "nlm_b2");
    expect_shape(module->sync_left,  {A::CTM_K},                              "sync_left");
    expect_shape(module->sync_right, {A::CTM_K},                              "sync_right");
    expect_shape(module->log_std, {A::CONT_DIM},                              "log_std");
}

}  // namespace

// ============================================================================
// Network
// ============================================================================
ActorCriticImpl::ActorCriticImpl() {
    encoder     = register_module("encoder",
                                  torch::nn::Linear(OBS_DIM, CTM_D));
    synapse     = register_module("synapse",
                                  torch::nn::Linear(2 * CTM_D, CTM_D));
    cont_mean   = register_module("cont_mean",
                                  torch::nn::Linear(HIDDEN, CONT_DIM));
    disc_logits = register_module("disc_logits",
                                  torch::nn::Linear(HIDDEN, DISC_CATS));
    value       = register_module("value",
                                  torch::nn::Linear(HIDDEN, 1));
    successor   = register_module("successor",
                                  torch::nn::Linear(HIDDEN, SF_DIM));
    disc_trunk  = register_module("disc_trunk",
                                  torch::nn::Linear(OBS_DIM, DISC_HID));
    disc_trunk_mem = register_module("disc_trunk_mem",
                                  torch::nn::Linear(OBS_DIM + HIDDEN, DISC_HID));
    disc_head2  = register_module("disc_head2",
                                  torch::nn::Linear(DISC_HID, DISC_CATS));
    value_tech  = register_module("value_tech",
                                  torch::nn::Linear(HIDDEN, 1));

    // Per-neuron NLM parameters. Shapes follow the faithful equations exactly:
    // w1[d,p,m] contracts A[b,d,m] into hidden channel p; w2[d,p] contracts the
    // SiLU-activated hidden channel back to z[b,d].
    nlm_w1 = register_parameter("nlm_w1", torch::empty({CTM_D, CTM_P, CTM_M}));
    nlm_b1 = register_parameter("nlm_b1", torch::zeros({CTM_D, CTM_P}));
    nlm_w2 = register_parameter("nlm_w2", torch::empty({CTM_D, CTM_P}));
    nlm_b2 = register_parameter("nlm_b2", torch::zeros({CTM_D}));

    // Fixed random synchronisation pairs. The RNG seed is architecture-fixed
    // (not run-seed-dependent), so every checkpoint and eval process reads the
    // same 32 neuron pairs.
    {
        std::mt19937 pair_rng(0x43544D31u);  // "CTM1"
        std::uniform_int_distribution<int64_t> pick(0, CTM_D - 1);
        std::vector<int64_t> li(CTM_K), ri(CTM_K);
        for (int k = 0; k < CTM_K; ++k) {
            li[k] = pick(pair_rng);
            ri[k] = pick(pair_rng);
        }
        auto opts = torch::TensorOptions().dtype(torch::kLong);
        auto lt = torch::empty({CTM_K}, opts);
        auto rt = torch::empty({CTM_K}, opts);
        std::copy(li.begin(), li.end(), lt.data_ptr<int64_t>());
        std::copy(ri.begin(), ri.end(), rt.data_ptr<int64_t>());
        sync_left  = register_buffer("ctm_sync_left", lt);
        sync_right = register_buffer("ctm_sync_right", rt);
    }

    // log_std initialised to log(0.5) ≈ -0.693 (moderate exploration).
    log_std = register_parameter(
        "log_std",
        torch::full({CONT_DIM}, -0.693f, torch::kFloat32));

    // Orthogonal init for actor heads, smaller for value head (PPO standard).
    auto orthogonal_ = [](torch::nn::Linear& l, float gain) {
        torch::NoGradGuard g;
        torch::nn::init::orthogonal_(l->weight, gain);
        torch::nn::init::zeros_(l->bias);
    };
    orthogonal_(encoder,     std::sqrt(2.0f));
    orthogonal_(synapse,     std::sqrt(2.0f));
    orthogonal_(cont_mean,   0.01f);
    orthogonal_(disc_logits, 0.01f);
    orthogonal_(value,       1.0f);
    orthogonal_(successor,   1.0f);
    orthogonal_(disc_trunk,  std::sqrt(2.0f));
    orthogonal_(disc_trunk_mem, std::sqrt(2.0f));

    {
        torch::NoGradGuard g;
        torch::nn::init::zeros_(disc_head2->weight);
        torch::nn::init::zeros_(disc_head2->bias);
        torch::nn::init::zeros_(value_tech->weight);
        torch::nn::init::zeros_(value_tech->bias);

        // Small-scale NLM init (~1/sqrt(M), per the faithful-port spec). This
        // keeps the first z activations in a sane range while giving every
        // neuron a distinct random temporal filter from step zero.
        const float bound = 1.0f / std::sqrt(static_cast<float>(CTM_M));
        torch::nn::init::uniform_(nlm_w1, -bound, bound);
        torch::nn::init::uniform_(nlm_w2, -bound, bound);
    }
}

CTMForwardResult
ActorCriticImpl::forward_step(const torch::Tensor& obs,
                              const CTMStateTuple& state_in) {
    const auto& z_in = std::get<0>(state_in);
    const auto& a_in = std::get<1>(state_in);
    const auto& zt_in = std::get<2>(state_in);
    TORCH_CHECK(z_in.dim() == 2 && z_in.size(1) == CTM_D,
                "CTM z state must be [B,D]");
    TORCH_CHECK(a_in.dim() == 3 && a_in.size(1) == CTM_D && a_in.size(2) == CTM_M,
                "CTM A trace must be [B,D,M]");
    TORCH_CHECK(zt_in.dim() == 3 && zt_in.size(1) == CTM_D && zt_in.size(2) == CTM_M,
                "CTM Z trace must be [B,D,M]");

    // Observation backbone replacement for attention output o^t (TODO in the
    // header): one ReLU encoder, as in the paper's RL configuration.
    auto o_t = torch::relu(encoder(obs));                         // [B,D]

    // synapse_depth=1: a^t = silu(Linear(cat(z^{t-1}, o^t))).
    auto a_t = torch::silu(synapse(torch::cat({z_in, o_t}, /*dim=*/1))); // [B,D]
    auto a_out = ring_push_ctm(a_in, a_t);                        // [B,D,M]

    // Per-neuron NLM. The first contraction is exactly the required batched
    // einsum 'bdm,dpm->bdp': every neuron's private [P,M] filter bank is applied
    // in one strided-batched-GEMM-style operator, with no 256-iteration neuron
    // loop. The output contraction is likewise one einsum ('bdp,dp->bd').
    auto nlm_pre  = torch::einsum("bdm,dpm->bdp", {a_out, nlm_w1})
                  + nlm_b1.unsqueeze(0);                          // [B,D,P]
    auto nlm_act  = torch::silu(nlm_pre);                         // [B,D,P]
    auto z_t      = torch::einsum("bdp,dp->bd", {nlm_act, nlm_w2})
                  + nlm_b2;                                       // [B,D]
    auto zt_out   = ring_push_ctm(zt_in, z_t);                    // [B,D,M]

    // Synchronisation read-out: fixed random pairs, implemented as
    // index_select + mul + sum over the memory axis. No pairwise DxD matrix is
    // materialised; only the K sampled pairs are read.
    auto zi   = zt_out.index_select(1, sync_left);                // [B,K,M]
    auto zj   = zt_out.index_select(1, sync_right);               // [B,K,M]
    auto sync = (zi * zj).sum(/*dim=*/2);                         // [B,K]

    auto h = torch::cat({z_t, sync}, /*dim=*/1);                  // [B,HIDDEN=288]
    auto cm  = cont_mean(h);                                      // [B,CONT_DIM]
    auto cs  = log_std.expand({obs.size(0), CONT_DIM});           // [B,CONT_DIM]
    // D1: when decoupling, the discrete logits = stop-gradient shared-feature
    // read-out + a dedicated feed-forward trunk on raw obs. D1.5 lets that
    // trunk read cat(obs, h.detach()) so it can use CTM memory without taking
    // gradient back into the movement-dominated core.
    torch::Tensor dl;
    if (decouple_disc) {
        auto disc_feat = disc_mem_ctx
            ? torch::relu(disc_trunk_mem(torch::cat({obs, h.detach()}, 1)))
            : torch::relu(disc_trunk(obs));
        dl = disc_logits(h.detach()) + disc_head2(disc_feat);
    } else {
        dl = disc_logits(h);                                      // [B,DISC_CATS]
    }
    auto v = value(h).squeeze(-1);                                // [B]

    CTMStateTuple state_out(z_t, a_out, zt_out);
    return std::make_tuple(cm, cs, dl, v, h, state_out);
}

// D-123 SF: ψ(s) = linear read-out of the hidden state -> [B, SF_DIM].
// No internal detach: training passes h.detach() so only `successor` learns;
// self-tests may pass a grad-enabled h to exercise the head directly.
torch::Tensor ActorCriticImpl::psi(const torch::Tensor& h) {
    return successor(h);                                // [B, SF_DIM]
}

// ============================================================================
// PPO
// ============================================================================
// D7: discrete category -> AgentAction trigger. Shared by the sampled path
// (below) and the forced-action path in main_train: resets every trigger
// first so a forced application cleanly replaces a sampled one.
void set_disc_trigger(dp::agent::AgentAction& a, int idx) {
    a.eat = false;              a.drink = false;
    a.attack = false;           a.collect = false;
    a.place_shelter = false;    a.craft_spear = false;
    a.sleep = false;            a.craft_grass_dress = false;
    a.craft_fur_cloak = false;  a.wear_clothes = false;
    a.place_blueprint = false;  a.cycle_building_type = false;
    a.deposit_to_site = false;  a.plant_seed = false;
    a.water_plot = false;       a.feed_tame = false;
    a.tend_fire = false;        a.cook = false;
    a.mine = false;             a.craft_axe = false;
    a.craft_pickaxe = false;    a.build_monument = false;
    switch (idx) {
        case  0: a.eat                  = true; break;
        case  1: a.drink                = true; break;
        case  2: a.attack               = true; break;
        case  3: a.collect              = true; break;
        case  4: a.place_shelter        = true; break;
        case  5: a.craft_spear          = true; break;
        case  6: a.sleep                = true; break;
        case  7: a.craft_grass_dress    = true; break;
        case  8: a.craft_fur_cloak      = true; break;
        case  9: a.wear_clothes         = true; break;
        case 10: a.place_blueprint      = true; break;
        case 11: a.cycle_building_type  = true; break;
        case 12: a.deposit_to_site      = true; break;
        case 13: a.plant_seed           = true; break;
        case 14: a.water_plot           = true; break;
        case 15: a.feed_tame            = true; break;
        case 17: a.tend_fire            = true; break;  // D-112 fire (TEND_FIRE_IDX)
        case 18: a.cook                 = true; break;  // D-122 tech-tree (COOK_IDX)
        case 19: a.mine                 = true; break;  // D-122 tech-tree (MINE_IDX)
        case 20: a.craft_axe            = true; break;  // D-122 tech-tree (CRAFT_AXE_IDX)
        case 21: a.craft_pickaxe        = true; break;  // D-122 tech-tree (CRAFT_PICKAXE_IDX)
        case 22: a.build_monument       = true; break;  // D-122 tech-tree (BUILD_MONUMENT_IDX)
        default: /* NOOP (16) */ break;
    }
}

PPO::PPO(const PPOConfig& cfg)
    : cfg_(cfg),
      device_((cfg.use_cuda && torch::cuda::is_available())
              ? torch::Device(torch::kCUDA, 0)
              : torch::Device(torch::kCPU)),
      net_(ActorCritic())
{
    torch::manual_seed(cfg.seed);
    net_->decouple_disc = cfg.decouple_disc;
    net_->disc_mem_ctx  = cfg.disc_mem_ctx;
    net_->to(device_);

    opt_ = std::make_shared<torch::optim::Adam>(
        net_->parameters(),
        torch::optim::AdamOptions(cfg.lr));

    const auto state_opts = torch::TensorOptions().dtype(torch::kFloat32)
                                                  .device(device_);
    hidden_      = torch::zeros({cfg.n_envs, ActorCriticImpl::HIDDEN}, state_opts);
    ctm_z_       = torch::zeros({cfg.n_envs, ActorCriticImpl::CTM_D}, state_opts);
    ctm_a_trace_ = torch::zeros({cfg.n_envs, ActorCriticImpl::CTM_D,
                                 ActorCriticImpl::CTM_M}, state_opts);
    ctm_z_trace_ = torch::zeros({cfg.n_envs, ActorCriticImpl::CTM_D,
                                 ActorCriticImpl::CTM_M}, state_opts);
    spdlog::info("faithful CTM core: D={} M={} P={} K={} iterations=1, "
                 "repr_width={}, state_floats={}",
                 ActorCriticImpl::CTM_D, ActorCriticImpl::CTM_M,
                 ActorCriticImpl::CTM_P, ActorCriticImpl::CTM_K,
                 ActorCriticImpl::HIDDEN, ActorCriticImpl::CTM_STATE_DIM);

    // decision_round_17 / decision_blueprint_nutrition: action masking.
    //   mask_atk_fire  -> mask BOTH idx2(attack) and idx17(fire)  (old world)
    //   mask_fire_only -> mask ONLY idx17(fire); attack stays open (hunting)
    // mask_atk_fire takes precedence if both are set. apply_disc_mask() builds
    // the actual additive mask each call via functional ops (the round_17
    // CUDA-safe path); disc_mask_ is kept only as a static reference tensor.
    if (cfg_.mask_atk_fire || cfg_.mask_fire_only) {
        mask_enabled_ = true;
        mask_attack_  = cfg_.mask_atk_fire;  // fire-only => don't mask attack
        spdlog::info("action mask ON ({})",
                     mask_attack_ ? "idx2 attack + idx17 fire -> -inf"
                                  : "idx17 fire only (attack UNMASKED for hunting)");
    }

    // D-122 one-pot: lock every reserved tech-tree class whose curriculum gate
    // is OFF. These columns are masked to -inf each step (apply_disc_mask) so a
    // warm-started champion (whose new logit rows are also zero-init) is
    // behaviourally identical until the stage that teaches the action opens.
    if (!cfg_.allow_cook)       locked_cats_.push_back(ActorCriticImpl::COOK_IDX);
    if (!cfg_.allow_mine)       locked_cats_.push_back(ActorCriticImpl::MINE_IDX);
    if (!cfg_.allow_craft_axe)  locked_cats_.push_back(ActorCriticImpl::CRAFT_AXE_IDX);
    if (!cfg_.allow_craft_pick) locked_cats_.push_back(ActorCriticImpl::CRAFT_PICKAXE_IDX);
    if (!cfg_.allow_monument)   locked_cats_.push_back(ActorCriticImpl::BUILD_MONUMENT_IDX);
    if (!locked_cats_.empty())
        spdlog::info("D-122 one-pot: {} reserved tech-tree class(es) masked "
                     "(locked until stage unlock)", locked_cats_.size());

    if (cfg_.decouple_disc)
        spdlog::info("D1 discrete-head decoupling ON: discrete policy uses a "
                     "dedicated obs trunk (width {}) + stop-gradient shared "
                     "feature read-out; the movement trunk no longer carries "
                     "the discrete-policy gradient", ActorCriticImpl::DISC_HID);
    if (cfg_.decouple_disc && cfg_.disc_mem_ctx)
        spdlog::info("D1.5 disc-mem-ctx ON: dedicated discrete trunk reads "
                     "cat(obs, h.detach()) (input {}+{}={}) so its nonlinear "
                     "path uses the shared CTM memory (stop-grad preserved)",
                     ActorCriticImpl::OBS_DIM, ActorCriticImpl::HIDDEN,
                     ActorCriticImpl::OBS_DIM + ActorCriticImpl::HIDDEN);

    survive_first_mask_   = cfg_.survive_first_mask;
    survive_first_thresh_ = cfg_.survive_first_thresh;
    if (survive_first_mask_)
        spdlog::info("survive-first action mask ON: non-eat/drink discrete "
                     "actions masked when hunger or thirst < {:.2f} (normalised)",
                     survive_first_thresh_);

    afford_mask_ = cfg_.afford_mask;
    if (afford_mask_)
        spdlog::info("D3 affordance mask ON: drink(1) masked unless water within "
                     "~13m (obs[147]<0.22; env drinks <=6m); collect(3) masked "
                     "unless an available resource within ~7m (obs[99,100] dist, "
                     "kind obs[102..104]); movement + other actions unaffected "
                     "(policy still free to navigate to the resource)");

    inject_disc_prob_ = cfg_.inject_disc_prob;
    if (inject_disc_prob_ > 0.0f)
        spdlog::info("D7 random-action injection ON: p={:.3f} per decision "
                     "(uniform over allowed categories; injected steps keep "
                     "their rewards but are EXCLUDED from the policy update)",
                     inject_disc_prob_);

    // D2 critic balancing: cache config + resolve the φ->reward weight vector.
    // The env's RewardSystem is built with the default Weights recipe, so an
    // all-zero PPOConfig::phi_weights falls back to exactly that recipe.
    stream_split_    = cfg_.stream_split;
    tech_adv_weight_ = cfg_.tech_adv_weight;
    vf_tech_coef_    = cfg_.vf_tech_coef;
    if (stream_split_) {
        float sum = 0.0f;
        for (float w : cfg_.phi_weights) sum += w;
        if (sum != 0.0f) phi_w_ = cfg_.phi_weights;
        else             phi_w_ = dp::agent::RewardSystem{}.weight_vector();
        spdlog::info("D2 stream split ON: surv/tech reward streams, per-stream "
                     "advantage norm (tech w={:.2f}), zero-init value_tech head "
                     "(vf_tech_coef={:.2f}, PopArt-std targets)",
                     tech_adv_weight_, vf_tech_coef_);
    }

    spdlog::info("PPO init on device={}, params={}, obs_dim={}",
                 (device_.is_cuda() ? "CUDA" : "CPU"),
                 [&]() {
                     int64_t n = 0;
                     for (auto& p : net_->parameters()) n += p.numel();
                     return n;
                 }(),
                 ActorCriticImpl::OBS_DIM);
}

void PPO::reset_hidden() {
    torch::NoGradGuard ng;
    hidden_.zero_();
    ctm_z_.zero_();
    ctm_a_trace_.zero_();
    ctm_z_trace_.zero_();
}

std::vector<float> PPO::current_hidden() const {
    return current_hidden_at(0);
}

std::vector<std::vector<float>> PPO::current_hiddens() const {
    auto cpu = hidden_.detach().to(torch::kCPU).contiguous();
    const int n = static_cast<int>(cpu.size(0));
    std::vector<std::vector<float>> out(n,
        std::vector<float>(ActorCriticImpl::HIDDEN, 0.0f));
    const float* p = cpu.data_ptr<float>();
    for (int i = 0; i < n; ++i) {
        std::copy_n(p + static_cast<size_t>(i) * ActorCriticImpl::HIDDEN,
                    ActorCriticImpl::HIDDEN, out[i].begin());
    }
    return out;
}

std::vector<float> PPO::current_ctm_state() const {
    return current_ctm_state_at(0);
}

std::vector<float> PPO::current_ctm_state_at(int env_idx) const {
    constexpr int SD = ActorCriticImpl::CTM_STATE_DIM;
    torch::NoGradGuard ng;
    auto z  = ctm_z_.select(0, env_idx).reshape({ActorCriticImpl::CTM_D});
    auto a  = ctm_a_trace_.select(0, env_idx).reshape(
        {ActorCriticImpl::CTM_D * ActorCriticImpl::CTM_M});
    auto zt = ctm_z_trace_.select(0, env_idx).reshape(
        {ActorCriticImpl::CTM_D * ActorCriticImpl::CTM_M});
    auto cpu = torch::cat({z, a, zt}, 0).detach().to(torch::kCPU).contiguous();
    return std::vector<float>(cpu.data_ptr<float>(), cpu.data_ptr<float>() + SD);
}

std::vector<std::vector<float>> PPO::current_ctm_states() const {
    constexpr int SD = ActorCriticImpl::CTM_STATE_DIM;
    torch::NoGradGuard ng;
    // One GPU->CPU transfer for the whole VecEnv batch. The rollout must store
    // these snapshots for update(); batching the copy avoids per-env syncs.
    auto flat = torch::cat({ctm_z_,
                            ctm_a_trace_.flatten(1),
                            ctm_z_trace_.flatten(1)}, 1)
                    .detach().to(torch::kCPU).contiguous();
    const int n = static_cast<int>(flat.size(0));
    std::vector<std::vector<float>> out(n, std::vector<float>(SD, 0.0f));
    const float* p = flat.data_ptr<float>();
    for (int i = 0; i < n; ++i)
        std::copy_n(p + static_cast<size_t>(i) * SD, SD, out[i].begin());
    return out;
}

float PPO::bootstrap_value(const dp::agent::ObservationBuilder::Vector& obs) {
    constexpr int O = ActorCriticImpl::OBS_DIM;
    torch::NoGradGuard ng;
    auto t_obs = torch::from_blob(
        const_cast<float*>(obs.data()), {1, O}, torch::kFloat32)
        .clone().to(device_);
    net_->eval();
    CTMStateTuple state_in(ctm_z_, ctm_a_trace_, ctm_z_trace_);
    auto out = net_->forward_step(t_obs, state_in);
    return std::get<3>(out).item<float>();
}

std::vector<float> PPO::bootstrap_values_batch(
    const std::vector<dp::agent::ObservationBuilder::Vector>& obs_batch) {
    constexpr int O = ActorCriticImpl::OBS_DIM;
    const int n = static_cast<int>(obs_batch.size());
    if (n == 0) return {};
    std::vector<float> flat(static_cast<size_t>(n) * O);
    for (int i = 0; i < n; ++i)
        std::copy(obs_batch[i].begin(), obs_batch[i].end(),
                  flat.data() + static_cast<size_t>(i) * O);
    torch::NoGradGuard ng;
    auto t_obs = torch::from_blob(flat.data(), {n, O}, torch::kFloat32)
                     .clone().to(device_);
    net_->eval();
    CTMStateTuple state_in(ctm_z_, ctm_a_trace_, ctm_z_trace_);
    auto out = net_->forward_step(t_obs, state_in);
    auto vcpu = std::get<3>(out).to(torch::kCPU).contiguous();
    return std::vector<float>(vcpu.data_ptr<float>(), vcpu.data_ptr<float>() + n);
}

dp::agent::AgentAction PPO::sample_action(
    const dp::agent::ObservationBuilder::Vector& obs,
    std::vector<float>& out_cont,
    int&                out_disc_idx,
    float& out_log_prob,
    float& out_value)
{
    constexpr int O = ActorCriticImpl::OBS_DIM;
    constexpr int C = ActorCriticImpl::CONT_DIM;

    torch::NoGradGuard ng;
    auto t_obs = torch::from_blob(
        const_cast<float*>(obs.data()), {1, O}, torch::kFloat32)
        .clone()
        .to(device_);
    net_->eval();
    CTMStateTuple state_in(ctm_z_, ctm_a_trace_, ctm_z_trace_);
    auto [cm, cs, dl, v, h_out, state_out] = net_->forward_step(t_obs, state_in);
    hidden_      = h_out.detach();
    ctm_z_       = std::get<0>(state_out).detach();
    ctm_a_trace_ = std::get<1>(state_out).detach();
    ctm_z_trace_ = std::get<2>(state_out).detach();

    auto std_  = cs.exp();                       // [1, C]
    // D-101: deterministic eval uses the distribution mode (mean cont,
    // argmax disc) so a cloned/finetuned policy is measured without the
    // exploration noise. Training/rollout keeps the stochastic sampling.
    auto eps   = deterministic_ ? torch::zeros_like(cm) : torch::randn_like(cm);
    auto cont  = cm + std_ * eps;                // reparam sample
    auto cont_log_prob =
        (-0.5f * ((cont - cm) / std_).pow(2)
         - cs
         - 0.5f * std::log(2.0f * static_cast<float>(M_PI)))
            .sum(1);                             // [1]

    // Discrete: 17-way categorical (16 triggers + NOOP). Multinomial
    // sample one index, log_prob = log p(a). Replaces independent
    // Bernoulli heads to break the "press every button" collapse.
    auto dlm         = apply_afford_mask(apply_survive_first_mask(apply_disc_mask(dl), t_obs), t_obs);
    auto log_probs_d = torch::log_softmax(dlm, /*dim=*/1);   // [1, DISC_CATS]
    auto probs_d     = log_probs_d.exp();                    // [1, 17]
    auto idx         = deterministic_
                         ? probs_d.argmax(1, /*keepdim=*/true)
                         : probs_d.multinomial(1, /*replacement=*/true);  // [1, 1]
    // D7: read-out of the full categorical log-prob row (lets main_train
    // re-price a FORCED action from this same forward pass, no re-forward).
    {
        auto dlp = log_probs_d.to(torch::kCPU).contiguous();
        last_disc_lp_row_.assign(dlp.data_ptr<float>(),
                                 dlp.data_ptr<float>() + ActorCriticImpl::DISC_CATS);
    }
    // D7: random-action injection — replace the sampled category with a
    // uniform draw over the allowed (mask-respecting) set. Masked columns
    // carry a -50 logit add, so "> -25" separates allowed from masked. All
    // tensors stay on t_obs's device (no CPU/CUDA mixing).
    last_inject_flag_ = false;
    if (inject_disc_prob_ > 0.0f && !deterministic_
        && torch::rand({1}, t_obs.options()).item<float>() < inject_disc_prob_) {
        idx = torch::multinomial((dlm > -25.0f).to(torch::kFloat32), 1, true);
        last_inject_flag_ = true;
    }
    auto disc_log_prob = log_probs_d.gather(1, idx).squeeze(1);       // [1]

    auto log_prob = cont_log_prob + disc_log_prob;

    auto cont_cpu = cont.to(torch::kCPU).contiguous();
    out_cont.assign(cont_cpu.data_ptr<float>(),
                    cont_cpu.data_ptr<float>() + C);
    out_disc_idx = static_cast<int>(idx.to(torch::kCPU).item<int64_t>());
    out_log_prob = log_prob.item<float>();
    out_value    = v.item<float>();

    // Map cont -> AgentAction. move/yaw can be unbounded; CapsuleAgent
    // normalises move and accepts any yaw_rate (we still scale yaw_rate
    // down so a freshly-init policy doesn't spin like a top).
    dp::agent::AgentAction a{};
    a.move_x   = std::tanh(out_cont[0]);
    a.move_y   = std::tanh(out_cont[1]);
    a.yaw_rate = std::tanh(out_cont[2]) * 3.0f;    // up to 3 rad/s
    // Categorical fan-out: exactly one trigger is set, or NOOP (idx=16).
    set_disc_trigger(a, out_disc_idx);
    return a;
}

// ============================================================================
// D-078: VecEnv batched sampling.
// Single forward pass on [N, OBS_DIM] -> sample N actions. hidden_ is
// updated row-wise; out vectors are resized to N. Sequential CPU pack
// of N obs into a contiguous buffer keeps allocation cheap. For N=8
// this lifts GPU per-step utilisation since N parallel env steps are
// rolled into one batched policy forward pass.
// ============================================================================
void PPO::sample_actions_batch(
    const std::vector<dp::agent::ObservationBuilder::Vector>& obs_batch,
    std::vector<dp::agent::AgentAction>& actions_out,
    std::vector<std::vector<float>>& cont_acts_out,
    std::vector<int>& disc_idxs_out,
    std::vector<float>& log_probs_out,
    std::vector<float>& values_out)
{
    constexpr int O = ActorCriticImpl::OBS_DIM;
    constexpr int C = ActorCriticImpl::CONT_DIM;
    const int N = static_cast<int>(obs_batch.size());
    if (N == 0) return;

    actions_out.assign(N, dp::agent::AgentAction{});
    cont_acts_out.assign(N, std::vector<float>(C, 0.0f));
    disc_idxs_out.assign(N, 0);
    log_probs_out.assign(N, 0.0f);
    values_out.assign(N, 0.0f);

    // Pack [N, O] flat
    std::vector<float> flat(static_cast<size_t>(N) * O);
    for (int i = 0; i < N; ++i) {
        std::copy(obs_batch[i].begin(), obs_batch[i].end(),
                  flat.data() + static_cast<size_t>(i) * O);
    }
    torch::NoGradGuard ng;
    auto t_obs = torch::from_blob(flat.data(), {N, O}, torch::kFloat32)
                     .clone().to(device_);
    net_->eval();
    CTMStateTuple state_in(ctm_z_, ctm_a_trace_, ctm_z_trace_);
    auto [cm, cs, dl, v, h_out, state_out] = net_->forward_step(t_obs, state_in);
    hidden_      = h_out.detach();
    ctm_z_       = std::get<0>(state_out).detach();
    ctm_a_trace_ = std::get<1>(state_out).detach();
    ctm_z_trace_ = std::get<2>(state_out).detach();

    auto std_ = cs.exp();
    auto eps  = torch::randn_like(cm);
    auto cont = cm + std_ * eps;
    auto cont_log_prob =
        (-0.5f * ((cont - cm) / std_).pow(2)
         - cs
         - 0.5f * std::log(2.0f * static_cast<float>(M_PI)))
            .sum(1);  // [N]
    auto dlm         = apply_afford_mask(apply_survive_first_mask(apply_disc_mask(dl), t_obs), t_obs);
    auto log_probs_d = torch::log_softmax(dlm, /*dim=*/1);  // [N, DISC_CATS]
    auto probs_d     = log_probs_d.exp();
    auto idx         = probs_d.multinomial(1, /*replacement=*/true);  // [N, 1]
    // D7: full per-row categorical log-probs (forced-action re-pricing).
    {
        auto dlp = log_probs_d.to(torch::kCPU).contiguous();
        last_disc_lp_mat_.assign(N, std::vector<float>(ActorCriticImpl::DISC_CATS));
        const float* dp_ = dlp.data_ptr<float>();
        for (int i = 0; i < N; ++i)
            std::copy(dp_ + static_cast<size_t>(i) * ActorCriticImpl::DISC_CATS,
                      dp_ + static_cast<size_t>(i + 1) * ActorCriticImpl::DISC_CATS,
                      last_disc_lp_mat_[i].begin());
    }
    // D7: vectorized random-action injection (see sample_action). Masked
    // columns carry a -50 logit add, so "> -25" = allowed set. Everything
    // stays on dlm's device (mixing CPU condition with CUDA operands aborts).
    last_inject_flags_.assign(N, 0);
    if (inject_disc_prob_ > 0.0f) {
        auto inj = (torch::rand({N}, dlm.options()) < inject_disc_prob_); // [N] bool
        if (inj.any().item<bool>()) {
            auto uni = torch::multinomial((dlm > -25.0f).to(torch::kFloat32),
                                          1, /*replacement=*/true);       // [N,1]
            idx = torch::where(inj.unsqueeze(1), uni, idx);
            auto inj_cpu = inj.to(torch::kCPU).contiguous();
            const bool* ip = inj_cpu.data_ptr<bool>();
            for (int i = 0; i < N; ++i) last_inject_flags_[i] = ip[i] ? 1 : 0;
        }
    }
    auto disc_log_prob = log_probs_d.gather(1, idx).squeeze(1);       // [N]
    auto log_prob = cont_log_prob + disc_log_prob;

    auto cont_cpu = cont.to(torch::kCPU).contiguous();
    auto idx_cpu  = idx.to(torch::kCPU).contiguous();
    auto lp_cpu   = log_prob.to(torch::kCPU).contiguous();
    auto v_cpu    = v.to(torch::kCPU).contiguous();

    const float* cont_p = cont_cpu.data_ptr<float>();
    const int64_t* idx_p = idx_cpu.data_ptr<int64_t>();
    const float* lp_p   = lp_cpu.data_ptr<float>();
    const float* v_p    = v_cpu.data_ptr<float>();

    for (int i = 0; i < N; ++i) {
        for (int j = 0; j < C; ++j) cont_acts_out[i][j] = cont_p[i*C + j];
        disc_idxs_out[i] = static_cast<int>(idx_p[i]);
        log_probs_out[i] = lp_p[i];
        values_out[i]    = v_p[i];

        dp::agent::AgentAction& a = actions_out[i];
        a.move_x   = std::tanh(cont_acts_out[i][0]);
        a.move_y   = std::tanh(cont_acts_out[i][1]);
        a.yaw_rate = std::tanh(cont_acts_out[i][2]) * 3.0f;
        set_disc_trigger(a, disc_idxs_out[i]);
    }
}

std::vector<float> PPO::current_hidden_at(int env_idx) const {
    auto row = hidden_.index({env_idx}).detach().to(torch::kCPU).contiguous();
    return std::vector<float>(row.data_ptr<float>(),
                              row.data_ptr<float>() + ActorCriticImpl::HIDDEN);
}

void PPO::reset_hidden_at(int env_idx) {
    torch::NoGradGuard ng;
    hidden_.select(0, env_idx).zero_();
    ctm_z_.select(0, env_idx).zero_();
    ctm_a_trace_.select(0, env_idx).zero_();
    ctm_z_trace_.select(0, env_idx).zero_();
}

// D-122 early-warning helper. Pure arithmetic so it can be unit-tested without
// a network (see main.cpp --self-test). Mean advantage over the transitions
// that chose action `target`. The sign is the leading "monotone trend" signal:
// PPO's policy gradient moves a chosen action's log-prob in the direction of
// its advantage, so adv_mean(attack)>0 predicts hunting will rise, <0 predicts
// it gets extinguished -- readable long before the behavior itself emerges.
std::pair<float, int> PPO::mean_adv_for_action(
    const std::vector<float>&   adv,
    const std::vector<int64_t>& disc_act,
    int                         target)
{
    const std::size_t n = std::min(adv.size(), disc_act.size());
    double sum = 0.0;
    int    cnt = 0;
    for (std::size_t i = 0; i < n; ++i) {
        if (disc_act[i] == static_cast<int64_t>(target)) {
            sum += adv[i];
            ++cnt;
        }
    }
    if (cnt == 0) return {0.0f, 0};
    return {static_cast<float>(sum / cnt), cnt};
}

PPO::UpdateStats PPO::update(const std::vector<Transition>& rollout,
                             float last_value, bool critic_only,
                             bool sf_warmup)
{
    constexpr int O  = ActorCriticImpl::OBS_DIM;
    constexpr int C  = ActorCriticImpl::CONT_DIM;
    constexpr int SD = ActorCriticImpl::CTM_STATE_DIM;

    const int N = static_cast<int>(rollout.size());
    if (N == 0) return {};

    // ---------- pack rollout into flat host tensors ----------
    // Stale-state PPO (the same off-policy approximation previously used for
    // the recurrent hidden snapshot): each minibatch row restarts the CTM from
    // the z/A/Z snapshot captured before that rollout step, rather than
    // backpropagating through the whole episode.
    std::vector<float>   obs_flat;   obs_flat.reserve(N * O);
    std::vector<float>   cont_flat;  cont_flat.reserve(N * C);
    std::vector<int64_t> disc_idx(N);
    std::vector<float>   ctm_flat;   ctm_flat.reserve(static_cast<size_t>(N) * SD);
    std::vector<float>   rew(N), val(N), lp(N);
    std::vector<float>   done(N);
    for (int i = 0; i < N; ++i) {
        const auto& tr = rollout[i];
        obs_flat.insert(obs_flat.end(), tr.obs.begin(), tr.obs.end());
        cont_flat.insert(cont_flat.end(), tr.cont_act.begin(), tr.cont_act.end());
        disc_idx[i] = static_cast<int64_t>(tr.disc_act);
        if (static_cast<int>(tr.ctm_state.size()) != SD)
            throw std::runtime_error("Transition missing complete CTM state snapshot");
        ctm_flat.insert(ctm_flat.end(), tr.ctm_state.begin(), tr.ctm_state.end());
        rew[i]  = tr.reward;
        val[i]  = tr.value;
        lp[i]   = tr.log_prob;
        done[i] = tr.done ? 1.0f : 0.0f;
    }

    // ---------- D2 stream split (host) ----------
    // tech stream = trainer PBRS pulses (Transition::reward_tech_extra) + the
    // sparse env φ channels (kills=3, shelter-build=8, craft=9, milestone=10)
    // rebuilt through the φ->reward weight vector; surv = reward - tech, so
    // surv+tech == the exact clipped shaped reward the trainer recorded, no
    // matter what mix of knobs (clipping included) produced it.
    std::vector<float> rs(N, 0.0f), rt(N, 0.0f);
    if (stream_split_) {
        for (int i = 0; i < N; ++i) {
            const auto& tr = rollout[i];
            float tech = tr.reward_tech_extra;
            if (static_cast<int>(tr.phi.size()) == ActorCriticImpl::SF_DIM) {
                tech += phi_w_[3]  * tr.phi[3]    // kills
                      + phi_w_[8]  * tr.phi[8]    // built shelter
                      + phi_w_[9]  * tr.phi[9]    // crafted tool
                      + phi_w_[10] * tr.phi[10];  // milestone (incl. prey_blow/explore)
            }
            rt[i] = tech;
            rs[i] = rew[i] - tech;
        }
    }

    // ---------- D2: stale value_tech over the rollout (no-grad) ----------
    // Needed BEFORE the tech GAE. One batched stale-hidden forward (same scheme
    // as the minibatch re-forward); the bootstrap for s_{T+1} uses the last
    // row's h (one step staler than the caller's s_{T+1} surv bootstrap --
    // negligible for a sparse, zero-initialised stream; documented trade-off).
    std::vector<float> vt(N, 0.0f);
    float last_vt_raw = 0.0f;
    if (stream_split_) {
        auto t_obs0 = torch::from_blob(obs_flat.data(), {N, O},
                                       torch::kFloat32).clone().to(device_);
        auto t_ctm0 = torch::from_blob(ctm_flat.data(), {N, SD},
                                       torch::kFloat32).clone().to(device_);
        torch::NoGradGuard ng;
        auto fo2   = net_->forward_step(t_obs0, unflatten_ctm_state(t_ctm0));
        auto vt_n  = net_->value_tech(std::get<4>(fo2))
                         .squeeze(-1).to(torch::kCPU).contiguous();
        const float* vp = vt_n.data_ptr<float>();
        for (int i = 0; i < N; ++i)
            vt[i] = rett_std_ * vp[i] + rett_mean_;
        if (!rollout[N - 1].done) {
            float vt_last_n = net_->value_tech(std::get<4>(fo2).narrow(0, N - 1, 1))
                                  .squeeze(-1).item<float>();
            last_vt_raw = rett_std_ * vt_last_n + rett_mean_;
        }
    }

    // ---------- GAE-λ on host (dual-stream when stream_split_) ----------
    std::vector<float> adv(N, 0.0f), ret(N, 0.0f);
    {
        const std::vector<float>& rew_s = stream_split_ ? rs : rew;
        float gae = 0.0f;
        for (int i = N - 1; i >= 0; --i) {
            float next_v = (i == N - 1) ? last_value : val[i + 1];
            float next_nonterm = (i == N - 1)
                ? (rollout[N - 1].done ? 0.0f : 1.0f)
                : (rollout[i].done     ? 0.0f : 1.0f);
            float delta = rew_s[i] + cfg_.gamma * next_v * next_nonterm - val[i];
            gae   = delta + cfg_.gamma * cfg_.lambda_ * next_nonterm * gae;
            adv[i] = gae;
            ret[i] = adv[i] + val[i];
        }
    }
    std::vector<float> adv_t(N, 0.0f), ret_t(N, 0.0f);
    if (stream_split_) {
        float gae_t = 0.0f;
        for (int i = N - 1; i >= 0; --i) {
            float next_v = (i == N - 1) ? last_vt_raw : vt[i + 1];
            float next_nonterm = (i == N - 1)
                ? (rollout[N - 1].done ? 0.0f : 1.0f)
                : (rollout[i].done     ? 0.0f : 1.0f);
            float delta = rt[i] + cfg_.gamma * next_v * next_nonterm - vt[i];
            gae_t  = delta + cfg_.gamma * cfg_.lambda_ * next_nonterm * gae_t;
            adv_t[i] = gae_t;
            ret_t[i] = adv_t[i] + vt[i];
        }
    }
    // D2: with the split, the policy-relevant RAW quantity is the combined
    // surv + w*tech advantage -- the early-warning panels below keep their
    // "sign => behaviour rises/falls next" meaning against THAT quantity.
    std::vector<float> adv_comb;
    if (stream_split_) {
        adv_comb.resize(N);
        for (int i = 0; i < N; ++i)
            adv_comb[i] = adv[i] + tech_adv_weight_ * adv_t[i];
    }
    const std::vector<float>& ew_src = stream_split_ ? adv_comb : adv;
    // D-122 early-warning: snapshot mean RAW advantage of the hunt(attack,idx2)
    // and cook(idx18) actions BEFORE normalization, so the sign keeps its
    // "is this action better/worse than the value baseline" meaning.
    auto [ew_adv_attack, ew_cnt_attack] = mean_adv_for_action(ew_src, disc_idx, /*attack*/2);
    auto [ew_adv_cook,   ew_cnt_cook]   = mean_adv_for_action(ew_src, disc_idx, /*cook*/18);
    // D-123 FULL-behavior panel: same pre-normalization snapshot, but for every
    // categorical class so a few hundred episodes predict which of ALL behaviors
    // rise vs get extinguished. Pure read-out of the SAME `adv`/`disc_idx`
    // already used above -> zero effect on the gradient/optimizer.
    std::array<float, ActorCriticImpl::DISC_CATS> ew_adv_all{};
    std::array<int,   ActorCriticImpl::DISC_CATS> ew_cnt_all{};
    for (int a = 0; a < ActorCriticImpl::DISC_CATS; ++a) {
        auto [m, c] = mean_adv_for_action(ew_src, disc_idx, a);
        ew_adv_all[a] = m;
        ew_cnt_all[a] = c;
    }
    // D2 tech-stream diagnostics: how many transitions carried a nonzero tech
    // reward, and their mean raw tech advantage (pre-normalisation).
    int   ew_cnt_tech = 0;
    float ew_adv_tech = 0.0f;
    {
        int c = 0; double s = 0.0;
        for (int i = 0; i < N; ++i) {
            if (rt[i] != 0.0f) { s += adv_t[i]; ++c; }
        }
        ew_cnt_tech = c;
        ew_adv_tech = (c > 0) ? static_cast<float>(s / c) : 0.0f;
    }

    // Normalise advantages
    {
        double mean = std::accumulate(adv.begin(), adv.end(), 0.0) / N;
        double sq   = 0.0;
        for (auto a : adv) sq += (a - mean) * (a - mean);
        float std_ = static_cast<float>(std::sqrt(sq / std::max(1, N - 1)) + 1e-8);
        for (auto& a : adv) a = (a - static_cast<float>(mean)) / std_;
        if (stream_split_) {
            // per-stream standardisation: the tech stream's z-scored advantage
            // enters at equal footing (weighted by tech_adv_weight_) instead of
            // being drowned by the survival stream's return scale.
            double mt = std::accumulate(adv_t.begin(), adv_t.end(), 0.0) / N;
            double qt  = 0.0;
            for (auto a : adv_t) qt += (a - mt) * (a - mt);
            float std_t = static_cast<float>(std::sqrt(qt / std::max(1, N - 1)) + 1e-8);
            for (auto& a : adv_t) a = (a - static_cast<float>(mt)) / std_t;
            for (int i = 0; i < N; ++i)
                adv[i] += tech_adv_weight_ * adv_t[i];
        }
    }

    auto t_obs   = torch::from_blob(obs_flat.data(),  {N, O}, torch::kFloat32).clone().to(device_);
    auto t_cont  = torch::from_blob(cont_flat.data(), {N, C}, torch::kFloat32).clone().to(device_);
    auto t_disc  = torch::from_blob(disc_idx.data(),  {N},    torch::kInt64).clone().to(device_);
    auto t_ctm   = torch::from_blob(ctm_flat.data(),  {N, SD}, torch::kFloat32).clone().to(device_);
    auto t_lpold = torch::from_blob(lp.data(),        {N},    torch::kFloat32).clone().to(device_);
    auto t_adv   = torch::from_blob(adv.data(),       {N},    torch::kFloat32).clone().to(device_);
    auto t_ret   = torch::from_blob(ret.data(),       {N},    torch::kFloat32).clone().to(device_);
    // D2: tech value targets, PopArt-standardised with the SAME stats the
    // stale forward and the tech GAE used (one consistent scale per update).
    torch::Tensor t_rett;
    if (stream_split_) {
        std::vector<float> rett_n(N);
        for (int i = 0; i < N; ++i)
            rett_n[i] = (ret_t[i] - rett_mean_) / rett_std_;
        t_rett = torch::from_blob(rett_n.data(), {N},
                                  torch::kFloat32).clone().to(device_);
    }

    // ---------- D-123 SF: ψ TD target (host, fixed within this update) ----------
    // ψ(s) predicts the discounted future accumulation of each reward feature
    // φ. We train it with the vector Bellman target ψ(s_t) <- φ_t + γ(1-done)·
    // ψ(s_{t+1}). Build the bootstrap ψ(s_{i+1}) ONCE from a no-grad forward
    // over the whole rollout (same stale-hidden as the minibatch re-forward),
    // exactly mirroring how the value head uses precomputed returns. Skipped
    // (sf_enabled=false) if the caller never filled Transition.phi -> full
    // back-compat for legacy rollouts.
    constexpr int F = ActorCriticImpl::SF_DIM;
    const bool sf_enabled = (cfg_.sf_coef > 0.0f || sf_warmup)
                            && N > 0
                            && static_cast<int>(rollout[0].phi.size()) == F;
    torch::Tensor t_psiret;   // [N, F]; defined iff sf_enabled
    if (sf_enabled) {
        std::vector<float> phi_flat;
        phi_flat.reserve(static_cast<size_t>(N) * F);
        bool phi_ok = true;
        for (int i = 0; i < N; ++i) {
            if (static_cast<int>(rollout[i].phi.size()) != F) { phi_ok = false; break; }
            phi_flat.insert(phi_flat.end(), rollout[i].phi.begin(), rollout[i].phi.end());
        }
        if (phi_ok) {
            std::vector<float> psi_all(static_cast<size_t>(N) * F, 0.0f);
            {
                torch::NoGradGuard ng;
                auto fo    = net_->forward_step(t_obs, unflatten_ctm_state(t_ctm));
                auto h_all = std::get<4>(fo);
                auto psi   = net_->psi(h_all).to(torch::kCPU).contiguous();  // [N,F]
                std::copy(psi.data_ptr<float>(),
                          psi.data_ptr<float>() + psi_all.size(),
                          psi_all.data());
            }
            std::vector<float> psi_ret(static_cast<size_t>(N) * F, 0.0f);
            for (int i = 0; i < N; ++i) {
                const float nonterm = rollout[i].done ? 0.0f : 1.0f;
                const size_t base   = static_cast<size_t>(i) * F;
                // Bootstrap with next state's ψ; at the rollout boundary there is
                // no next state cached, so self-bootstrap (negligible: 1/N rows).
                const size_t nbase  = (i == N - 1) ? base
                                                   : static_cast<size_t>(i + 1) * F;
                for (int f = 0; f < F; ++f) {
                    psi_ret[base + f] = phi_flat[base + f]
                                      + cfg_.gamma * nonterm * psi_all[nbase + f];
                }
            }
            t_psiret = torch::from_blob(psi_ret.data(), {N, F}, torch::kFloat32)
                           .clone().to(device_);
        }
    }

    // ---------- PPO update ----------
    UpdateStats stats;
    stats.adv_attack = ew_adv_attack;  stats.cnt_attack = ew_cnt_attack;
    stats.adv_cook   = ew_adv_cook;    stats.cnt_cook   = ew_cnt_cook;
    stats.adv_by_action    = ew_adv_all;
    stats.cnt_by_action    = ew_cnt_all;
    stats.total_transitions = N;
    int total_minibatches = 0;
    // D7: randomly-injected steps keep their reward flow (the GAE/value math
    // above runs over the FULL rollout) but are excluded from the policy
    // minibatches — junk exploration must not pollute the policy gradient.
    // With inject_disc_prob == 0 this pool is exactly iota(N): same shuffle,
    // same minibatches, byte-identical to the pre-D7 update.
    std::vector<int> idx;
    idx.reserve(N);
    int injected_cnt = 0;
    for (int i = 0; i < N; ++i) {
        if (rollout[i].injected) { ++injected_cnt; continue; }
        idx.push_back(i);
    }
    if (idx.empty()) { idx.resize(N); std::iota(idx.begin(), idx.end(), 0); }
    stats.injected_excluded = injected_cnt;
    const int M = static_cast<int>(idx.size());
    std::mt19937 rng(static_cast<uint32_t>(cfg_.seed) + N);

    net_->train();
    bool kl_stop = false;
    for (int e = 0; e < cfg_.epochs; ++e) {
        std::shuffle(idx.begin(), idx.end(), rng);
        for (int mb = 0; mb < M; mb += cfg_.minibatch_size) {
            int end = std::min(mb + cfg_.minibatch_size, M);
            std::vector<int64_t> sub(idx.begin() + mb, idx.begin() + end);
            auto t_idx = torch::from_blob(
                sub.data(), {static_cast<int64_t>(sub.size())},
                torch::kInt64).clone().to(device_);

            auto b_obs   = t_obs.index_select(0,   t_idx);
            auto b_cont  = t_cont.index_select(0,  t_idx);
            auto b_disc  = t_disc.index_select(0,  t_idx);
            auto b_ctm   = t_ctm.index_select(0,   t_idx);
            auto b_lpold = t_lpold.index_select(0, t_idx);
            auto b_adv   = t_adv.index_select(0,   t_idx);
            auto b_ret   = t_ret.index_select(0,   t_idx);

            auto [cm, cs, dl0, v, h_out, state_out] =
                net_->forward_step(b_obs, unflatten_ctm_state(b_ctm));
            (void)state_out;  // update uses only this step's heads; input state is the stale snapshot
            auto dl_disc = apply_disc_mask(dl0);
            auto dl   = apply_afford_mask(apply_survive_first_mask(dl_disc, b_obs), b_obs);
            auto std_ = cs.exp();
            auto cont_lp =
                (-0.5f * ((b_cont - cm) / std_).pow(2)
                 - cs
                 - 0.5f * std::log(2.0f * static_cast<float>(M_PI))).sum(1);
            // Categorical log-prob: log_softmax(dl)[chosen_idx]
            auto log_p_d = torch::log_softmax(dl, /*dim=*/1);   // [B, 17]
            auto disc_lp = log_p_d.gather(1, b_disc.unsqueeze(1)).squeeze(1);  // [B]
            auto lp_new  = cont_lp + disc_lp;

            // Continuous Gaussian entropy + Categorical entropy.
            auto cont_ent = (cs + 0.5f
                             * std::log(2.0f * static_cast<float>(M_PI) * static_cast<float>(M_E)))
                            .sum(1);
            auto p_d      = log_p_d.exp();
            auto disc_ent = -(p_d * log_p_d).sum(1);            // [B]
            auto entropy  = (cont_ent + disc_ent).mean();

            auto ratio = (lp_new - b_lpold).exp();
            auto unclipped = ratio * b_adv;
            auto clipped   = ratio.clamp(1.0f - cfg_.clip_eps, 1.0f + cfg_.clip_eps) * b_adv;
            auto policy_loss = -torch::min(unclipped, clipped).mean();
            auto value_loss  = (v - b_ret).pow(2).mean();
            // D2: tech-stream value loss on the dedicated zero-init head.
            // Its gradient flows into the shared trunk (that is the point --
            // the sparse stream must shape the trunk's value features too),
            // scale-balanced by the PopArt-standardised target.
            torch::Tensor value_loss_tech;
            if (stream_split_ && t_rett.defined()) {
                auto b_rett  = t_rett.index_select(0, t_idx);
                auto vt_pred = net_->value_tech(h_out).squeeze(-1);
                value_loss_tech = (vt_pred - b_rett).pow(2).mean();
            }

            // D-123 SF: ψ TD loss on the DETACHED trunk. Because h_out is
            // detached, this gradient updates ONLY the `successor` head -> the
            // policy/value/encoder/CTM receive exactly zero ψ gradient (champion
            // is byte-stable). Target b_psiret is the fixed Bellman target above.
            torch::Tensor sf_loss;
            if (sf_enabled && t_psiret.defined()) {
                auto b_psiret = t_psiret.index_select(0, t_idx);   // [B, F]
                auto psi_pred = net_->psi(h_out.detach());          // [B, F]
                sf_loss = (psi_pred - b_psiret).pow(2).mean();
            }

            // decision_round_17 (S4 PPO C): KL-to-reference (pi || pi_ref=bc_v9)
            // anchor keeps the finetuned policy inside the BC basin so the
            // night PBRS can refine behaviour without the cloned policy drift
            // (round_17: attack 0->spam, nShel collapse). Analytic KL =
            // Gaussian(cont)+Categorical(disc); ref outputs are grad-free
            // constants so the gradient pulls CURRENT toward the reference.
            torch::Tensor kl_ref;
            if (has_ref_ && !critic_only && cfg_.kl_ref_coef > 0.0f) {
                torch::Tensor r_cm, r_cs, r_dl;
                {
                    torch::NoGradGuard g;
                    auto rt = ref_net_->forward_step(b_obs, unflatten_ctm_state(b_ctm));
                    r_cm = std::get<0>(rt);
                    r_cs = std::get<1>(rt);
                    r_dl = apply_afford_mask(apply_survive_first_mask(
                               apply_disc_mask(std::get<2>(rt)), b_obs), b_obs);
                }
                auto kl_cont = ((r_cs - cs)
                    + (torch::exp(2.0f * cs) + (cm - r_cm).pow(2))
                        / (2.0f * torch::exp(2.0f * r_cs))
                    - 0.5f).sum(1);
                auto r_log_p_d = torch::log_softmax(r_dl, /*dim=*/1);
                auto kl_disc = (p_d * (log_p_d - r_log_p_d)).sum(1);
                kl_ref = (kl_cont + kl_disc).mean();
            }

            // D-123 SF ψ-only warmup: freeze policy/value/trunk, train just the
            // ψ head (analogous to D-101 critic_only). If φ was not provided
            // there is nothing to warm up, so skip the minibatch entirely.
            if (sf_warmup) {
                if (!sf_loss.defined()) continue;
                auto loss = cfg_.sf_coef * sf_loss;
                opt_->zero_grad();
                loss.backward();
                torch::nn::utils::clip_grad_norm_(net_->parameters(),
                                                  cfg_.max_grad_norm);
                opt_->step();
                stats.sf_loss += sf_loss.item<float>();
                ++total_minibatches;
                continue;
            }

            // D-101 critic warmup: value-only loss. value_loss does not flow
            // through the policy heads, so the BC policy is frozen exactly
            // while the critic learns V(s) for it.
            auto loss = critic_only
                ? (cfg_.vf_coef * value_loss)
                : (policy_loss + cfg_.vf_coef * value_loss
                   - cfg_.ent_coef * entropy);
            // D2: the tech critic rides along in BOTH paths -- critic warmup
            // should calibrate it too (a cold tech head would poison the tech
            // advantage right after warmup ends).
            if (stream_split_ && value_loss_tech.defined())
                loss = loss + vf_tech_coef_ * value_loss_tech;
            // Dead-action floor: penalize discrete actions whose batch-mean
            // probability has fallen below the floor so collapsed logits keep
            // a recoverable gradient. relu(floor - mean_p) is zero for any
            // healthy action, so this is inert until an action actually dies.
            if (!critic_only && cfg_.dead_action_floor > 0.0f && cfg_.dead_action_coef > 0.0f) {
                auto mean_p = torch::log_softmax(dl_disc, /*dim=*/1)
                                  .exp().mean(0);  // [n_discrete] (pre survive-first mask)
                auto dead_pen = torch::relu(
                    torch::full_like(mean_p, cfg_.dead_action_floor) - mean_p).sum();
                loss = loss + cfg_.dead_action_coef * dead_pen;
            }
            if (kl_ref.defined()) loss = loss + cfg_.kl_ref_coef * kl_ref;
            // ψ TD loss rides along on the detached head (zero policy effect).
            if (sf_loss.defined()) loss = loss + cfg_.sf_coef * sf_loss;

            opt_->zero_grad();
            loss.backward();
            torch::nn::utils::clip_grad_norm_(net_->parameters(),
                                              cfg_.max_grad_norm);
            opt_->step();

            // Guardrail: the continuous log_std is a free, state-independent
            // parameter with NO upper bound. Under a warm-start finetune the
            // entropy bonus inflates it without limit (entropy 2.9 -> 70+),
            // which turns continuous control (move/turn) into pure noise and
            // erodes the cloned navigate/eat/drink behaviors -- the agent then
            // starves (deaths_food) while the bounded discrete head still fires
            // craft/milestone. This was the true cause of the v1/v2/v3 weather
            // warm-start collapses. Clamp to a sane exploration band every
            // step. The S5 champion sits at log(0.5)=-0.693.
            //
            // v6 update: a [-2.3, 0.5] band still let the (small) entropy bonus
            // pin log_std at the +0.5 ceiling (std=1.65) over ~1300 episodes;
            // that ceiling-level movement noise slowly eroded navigation
            // (r_alive 11 -> 7, episodes 6500 -> 4300 from ep ~1318). Cap the
            // ceiling just above the champion's own level (-0.65, std~=0.52) so
            // movement noise can never exceed the proven-healthy band -- it may
            // only get quieter (floor -2.3). The champion's -0.693 sits below
            // the ceiling and is untouched.
            {
                torch::NoGradGuard ng;
                net_->log_std.clamp_(-2.3f, -0.65f);
            }

            stats.policy_loss += policy_loss.item<float>();
            stats.value_loss  += value_loss.item<float>();
            stats.entropy     += entropy.item<float>();
            if (sf_loss.defined()) stats.sf_loss += sf_loss.item<float>();
            if (stream_split_ && value_loss_tech.defined())
                stats.value_loss_tech += value_loss_tech.item<float>();
            stats.approx_kl   += (b_lpold - lp_new).mean().item<float>();
            stats.clip_frac   += ((ratio - 1.0f).abs() > cfg_.clip_eps)
                                   .to(torch::kFloat32)
                                   .mean()
                                   .item<float>();
            ++total_minibatches;
            // decision_round_17: target-KL early stop (CleanRL k3 estimator,
            // always >=0). Second guardrail vs cumulative drift out of basin.
            if (cfg_.target_kl > 0.0f) {
                float kl_mb = ((ratio - 1.0f) - (lp_new - b_lpold))
                                  .mean().item<float>();
                if (kl_mb > cfg_.target_kl) { kl_stop = true; break; }
            }
        }
        if (kl_stop) break;
    }
    if (total_minibatches > 0) {
        stats.policy_loss /= total_minibatches;
        stats.value_loss  /= total_minibatches;
        stats.entropy     /= total_minibatches;
        stats.approx_kl   /= total_minibatches;
        stats.clip_frac   /= total_minibatches;
        stats.sf_loss     /= total_minibatches;
        stats.value_loss_tech /= total_minibatches;
    }
    // D2: PopArt running-stat update for the tech return stream + precise
    // output rescale of value_tech so its RAW predictions are unchanged by the
    // re-standardisation (w' = c*w, b' = c*b + d keeps sigma*out+mu constant).
    // In-place tensor ops are required (the optimizer holds these tensors);
    // parameter in-place ops are the proven-safe path in this build (cf. the
    // log_std clamp above). std floor 0.05 keeps the all-zero-event rollouts
    // from exploding the normalised targets.
    if (stream_split_) {
        double m = std::accumulate(ret_t.begin(), ret_t.end(), 0.0) / N;
        double q = 0.0;
        for (float r : ret_t) q += (r - m) * (r - m);
        float bm = static_cast<float>(m);
        float bv = static_cast<float>(q / std::max(1, N - 1));
        float new_mean, new_std;
        if (!rett_init_) {
            new_mean = bm;
            new_std  = std::sqrt(bv) + 0.05f;
            rett_init_ = true;
        } else {
            const float beta = 0.99f;
            new_mean = beta * rett_mean_ + (1.0f - beta) * bm;
            float new_var = beta * (rett_std_ * rett_std_)
                          + (1.0f - beta) * bv;
            new_std = std::sqrt(new_var) + 0.05f;
        }
        float c = rett_std_ / new_std;
        float d = (rett_mean_ - new_mean) / new_std;
        {
            torch::NoGradGuard ng;
            net_->value_tech->weight.mul_(c);
            net_->value_tech->bias.mul_(c).add_(d);
        }
        rett_mean_ = new_mean;
        rett_std_  = new_std;
        stats.ret_tech_mean = new_mean;
    }
    stats.adv_tech_raw = ew_adv_tech;
    stats.cnt_tech     = ew_cnt_tech;
    return stats;
}

void PPO::save(const std::string& path) const {
    // Two-archive scheme: one file for the module, a sibling file for
    // the optimizer. libtorch's serialize::OutputArchive doesn't easily
    // mix modules + optimizers inside the same archive, and splitting
    // them is what most reference implementations do.
    torch::save(net_, path);
    torch::save(*opt_, path + ".opt");
    spdlog::info("PPO checkpoint saved: {}", path);
}

void PPO::load(const std::string& path) {
    // Project restart: only faithful-CTM checkpoints are valid. There is no
    // GRU-era warm-start surgery by design; validate shapes explicitly because
    // torch::load would otherwise adopt incompatible tensor sizes silently.
    torch::load(net_, path);
    validate_ctm_architecture(net_);
    net_->to(device_);
    std::string opt_path = path + ".opt";
    if (std::filesystem::exists(opt_path)) {
        try {
            torch::load(*opt_, opt_path);
            spdlog::info("PPO checkpoint + optimizer loaded: {}", path);
        } catch (const std::exception& e) {
            opt_ = std::make_shared<torch::optim::Adam>(
                net_->parameters(), torch::optim::AdamOptions(cfg_.lr));
            spdlog::warn("optimizer load from {} failed ({}); using fresh optimizer",
                         opt_path, e.what());
        }
    } else {
        spdlog::info("PPO checkpoint loaded (no optimizer file): {}", path);
    }
}

void PPO::load_reference(const std::string& path) {
    ref_net_ = ActorCritic();
    torch::load(ref_net_, path);
    validate_ctm_architecture(ref_net_);
    ref_net_->to(device_);
    ref_net_->eval();
    for (auto& p : ref_net_->parameters()) p.set_requires_grad(false);
    has_ref_ = true;
    spdlog::info("decision_round_17: KL-reference policy loaded from {}", path);
}

}  // namespace dp::policy
