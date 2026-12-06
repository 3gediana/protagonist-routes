#include "runtime/ProtagonistBatchedDenseRunner.h"

#include "core/agent/Agent.h"
#include "core/interfaces/IBrain.h"
#include "brain/ProtagonistBrain.h"
#include "runtime/TrainingProfiler.h"

#include <algorithm>
#include <cstring>
#include <span>

namespace neuro::routes::protagonist {

namespace {

// Returns IBatchableBrain* iff the brain advertises batched support; else nullptr.
IBatchableBrain* batchableOf(Agent* agent) {
    if (agent == nullptr) return nullptr;
    return agent->brain().asBatchable();
}

}  // namespace

ProtagonistBatchedDenseRunner::ProtagonistBatchedDenseRunner(Backend backend)
    : backend_choice_(backend), active_backend_(Backend::kCpu), gpu_() {
    if (backend == Backend::kCpu) {
        active_backend_ = Backend::kCpu;
    } else {
        if (gpu_.ready()) {
            active_backend_ = Backend::kGpu;
        } else if (backend == Backend::kGpu) {
            active_backend_ = Backend::kGpu;  // forced GPU but not ready; ops will fail until ready
        } else {
            active_backend_ = Backend::kCpu;
        }
    }
}

ProtagonistBatchedDenseRunner::~ProtagonistBatchedDenseRunner() = default;
ProtagonistBatchedDenseRunner::ProtagonistBatchedDenseRunner(ProtagonistBatchedDenseRunner&&) noexcept = default;
ProtagonistBatchedDenseRunner& ProtagonistBatchedDenseRunner::operator=(ProtagonistBatchedDenseRunner&&) noexcept = default;

bool ProtagonistBatchedDenseRunner::gpuReady() const {
    return gpu_.ready();
}

void ProtagonistBatchedDenseRunner::runCfc(float dt, const std::vector<Agent*>& agents) {
    last_cfc_batch_size_ = 0;
    last_cfc_batch_used_gpu_ = false;

    std::vector<ProtagonistBrain*> brains;
    std::vector<ProtagonistBrain*> fallback_brains;
    brains.reserve(agents.size());
    BatchedCfcSlot probe{};
    bool have_probe = false;

    for (auto* agent : agents) {
        if (agent == nullptr) continue;
        auto* brain = dynamic_cast<ProtagonistBrain*>(&agent->brain());
        if (brain == nullptr || !brain->recurrentCfcEnabled() || brain->asBatchable() == nullptr) continue;
        const auto slot = brain->cfcSlot();
        if (!have_probe) {
            probe = slot;
            have_probe = true;
            brains.push_back(brain);
            continue;
        }
        if (slot.input_dim != probe.input_dim
            || slot.hidden_dim != probe.hidden_dim
            || slot.backbone_dim != probe.backbone_dim
            || slot.action_dim != probe.action_dim) {
            fallback_brains.push_back(brain);
            continue;
        }
        brains.push_back(brain);
    }

    const std::size_t batch = brains.size();
    const std::size_t in_dim = probe.input_dim;
    const std::size_t h_dim = probe.hidden_dim;
    const std::size_t b_dim = probe.backbone_dim;
    const std::size_t a_dim = probe.action_dim;
    const std::size_t gate_width = 4 * h_dim;

    cfc_buf_inputs_.assign(batch * in_dim, 0.0f);
    cfc_buf_action_alphas_.assign(batch, 0.0f);
    cfc_buf_hidden_io_.assign(batch * h_dim, 0.0f);
    cfc_buf_action_io_.assign(batch * a_dim, 0.0f);

    std::vector<const void*> cohort_ptrs(batch);
    unsigned long long fp = 1469598103934665603ULL;
    const auto mix = [&fp](unsigned long long v) { fp ^= v; fp *= 1099511628211ULL; };
    const auto fbits = [](float f) -> unsigned long long {
        unsigned int u = 0; std::memcpy(&u, &f, sizeof(u));
        return static_cast<unsigned long long>(u);
    };
    mix(batch); mix(in_dim); mix(h_dim); mix(b_dim); mix(a_dim);
    bool same_members = cfc_cohort_resident_ && (last_cfc_cohort_ptrs_.size() == batch);

    for (std::size_t a = 0; a < batch; ++a) {
        const auto slot = brains[a]->cfcSlot();
        std::copy(slot.input.begin(), slot.input.end(), cfc_buf_inputs_.begin() + a * in_dim);
        std::copy(slot.hidden_io.begin(), slot.hidden_io.end(), cfc_buf_hidden_io_.begin() + a * h_dim);
        std::copy(slot.action_io.begin(), slot.action_io.end(), cfc_buf_action_io_.begin() + a * a_dim);
        cfc_buf_action_alphas_[a] = slot.action_alpha;

        const void* p = static_cast<const void*>(slot.backbone_weights.data());
        cohort_ptrs[a] = p;
        mix(reinterpret_cast<unsigned long long>(p));
        if (!slot.backbone_weights.empty()) {
            mix(fbits(slot.backbone_weights.front()));
            mix(fbits(slot.backbone_weights[slot.backbone_weights.size() / 2]));
            mix(fbits(slot.backbone_weights.back()));
        }
        if (same_members && last_cfc_cohort_ptrs_[a] != p) same_members = false;
    }
    const bool same_cohort = same_members && (fp == last_cfc_fingerprint_);

    const auto marshalWeights = [&]() {
        cfc_buf_backbone_weights_.assign(batch * (in_dim + h_dim) * b_dim, 0.0f);
        cfc_buf_backbone_bias_.assign(batch * b_dim, 0.0f);
        cfc_buf_gate_weights_.assign(batch * b_dim * gate_width, 0.0f);
        cfc_buf_gate_bias_.assign(batch * gate_width, 0.0f);
        cfc_buf_action_weights_.assign(batch * h_dim * a_dim, 0.0f);
        cfc_buf_action_bias_.assign(batch * a_dim, 0.0f);
        for (std::size_t a = 0; a < batch; ++a) {
            const auto slot = brains[a]->cfcSlot();
            std::copy(slot.backbone_weights.begin(), slot.backbone_weights.end(),
                      cfc_buf_backbone_weights_.begin() + a * (in_dim + h_dim) * b_dim);
            std::copy(slot.backbone_bias.begin(), slot.backbone_bias.end(),
                      cfc_buf_backbone_bias_.begin() + a * b_dim);
            std::copy(slot.gate_weights.begin(), slot.gate_weights.end(),
                      cfc_buf_gate_weights_.begin() + a * b_dim * gate_width);
            std::copy(slot.gate_bias.begin(), slot.gate_bias.end(),
                      cfc_buf_gate_bias_.begin() + a * gate_width);
            std::copy(slot.action_weights.begin(), slot.action_weights.end(),
                      cfc_buf_action_weights_.begin() + a * h_dim * a_dim);
            std::copy(slot.action_bias.begin(), slot.action_bias.end(),
                      cfc_buf_action_bias_.begin() + a * a_dim);
        }
    };

    bool gpu_ok = false;
    const bool prefer_gpu = (active_backend_ == Backend::kGpu)
                            || (backend_choice_ == Backend::kAuto && cfc_gpu_.ready());
    if (prefer_gpu && cfc_gpu_.ready()) {
        if (same_cohort) {
            gpu_ok = cfc_gpu_.forwardResident(batch, in_dim, h_dim, b_dim, a_dim,
                                              dt, cfc_buf_inputs_, cfc_buf_action_alphas_,
                                              cfc_buf_hidden_io_, cfc_buf_action_io_);
        }
        if (!gpu_ok) {
            marshalWeights();
            if (cfc_gpu_.uploadCohort(batch, in_dim, h_dim, b_dim, a_dim,
                                      cfc_buf_backbone_weights_, cfc_buf_backbone_bias_,
                                      cfc_buf_gate_weights_, cfc_buf_gate_bias_,
                                      cfc_buf_action_weights_, cfc_buf_action_bias_)) {
                gpu_ok = cfc_gpu_.forwardResident(batch, in_dim, h_dim, b_dim, a_dim,
                                                  dt, cfc_buf_inputs_, cfc_buf_action_alphas_,
                                                  cfc_buf_hidden_io_, cfc_buf_action_io_);
            }
        }
    }

    if (!gpu_ok) {
        marshalWeights();
        BatchedCfcGpu::forwardCpu(batch, in_dim, h_dim, b_dim, a_dim, dt,
                                  cfc_buf_inputs_, cfc_buf_backbone_weights_, cfc_buf_backbone_bias_,
                                  cfc_buf_gate_weights_, cfc_buf_gate_bias_,
                                  cfc_buf_action_weights_, cfc_buf_action_bias_,
                                  cfc_buf_action_alphas_, cfc_buf_hidden_io_, cfc_buf_action_io_);
    }

    cfc_cohort_resident_ = gpu_ok;
    last_cfc_cohort_ptrs_ = std::move(cohort_ptrs);
    last_cfc_fingerprint_ = fp;

    for (std::size_t a = 0; a < batch; ++a) {
        const auto slot = brains[a]->cfcSlot();
        std::copy(cfc_buf_hidden_io_.begin() + a * h_dim,
                  cfc_buf_hidden_io_.begin() + (a + 1) * h_dim,
                  slot.hidden_io.begin());
        std::copy(cfc_buf_action_io_.begin() + a * a_dim,
                  cfc_buf_action_io_.begin() + (a + 1) * a_dim,
                  slot.action_io.begin());
    }

    last_cfc_batch_size_ = batch;
    last_cfc_batch_used_gpu_ = gpu_ok;

    for (auto* brain : fallback_brains) {
        const auto slot = brain->cfcSlot();
        const float action_alpha = slot.action_alpha;
        BatchedCfcGpu::forwardCpu(1, slot.input_dim, slot.hidden_dim, slot.backbone_dim, slot.action_dim,
                                  dt, slot.input, slot.backbone_weights, slot.backbone_bias,
                                  slot.gate_weights, slot.gate_bias, slot.action_weights, slot.action_bias,
                                  std::span<const float>(&action_alpha, 1), slot.hidden_io, slot.action_io);
        ++last_cfc_batch_size_;
    }
}

void ProtagonistBatchedDenseRunner::operator()(IWorld& world,
                                               float dt,
                                               const std::vector<Agent*>& batched_agents) {
    TrainingProfiler::Scope profile_scope(TrainingProfiler::Phase::kBrainForward);
    (void)world;
    last_batch_size_ = 0;
    last_batch_used_gpu_ = false;

    if (batched_agents.empty()) return;

    runCfc(dt, batched_agents);

    // First pass: discover the dim of the first batchable agent and filter
    // out any agents with mismatched dims.
    std::vector<IBatchableBrain*> brains;
    brains.reserve(batched_agents.size());
    BatchedDenseSlot probe{};
    bool have_probe = false;

    for (auto* agent : batched_agents) {
        auto* batchable = batchableOf(agent);
        if (batchable == nullptr) continue;
        if (auto* protagonist_brain = dynamic_cast<ProtagonistBrain*>(&agent->brain());
            protagonist_brain != nullptr && protagonist_brain->recurrentCfcEnabled()) {
            continue;
        }
        const auto slot = batchable->denseSlot();
        if (!have_probe) {
            probe = slot;
            have_probe = true;
            brains.push_back(batchable);
            continue;
        }
        if (slot.total_input_dim != probe.total_input_dim
            || slot.hidden_dim != probe.hidden_dim
            || slot.action_dim != probe.action_dim
            || slot.interface_dim != probe.interface_dim) {
            continue;  // skip; brain falls back to per-agent forward inline
        }
        brains.push_back(batchable);
    }

    if (brains.empty()) return;

    const std::size_t batch = brains.size();
    const std::size_t in_dim = probe.total_input_dim;
    const std::size_t h_dim = probe.hidden_dim;
    const std::size_t a_dim = probe.action_dim;
    const std::size_t i_dim = probe.interface_dim;

    // ---- per-tick (changing) tensors: always (re)marshalled ----
    buf_inputs_.assign(batch * in_dim, 0.0f);
    buf_hidden_addend_.assign(batch * h_dim, 0.0f);
    buf_hidden_alphas_.assign(batch, 0.0f);
    buf_action_alphas_.assign(batch, 0.0f);
    buf_hidden_io_.assign(batch * h_dim, 0.0f);
    buf_action_io_.assign(batch * a_dim, 0.0f);
    buf_interface_out_.assign(batch * i_dim, 0.0f);

    bool any_addend = false;
    for (std::size_t a = 0; a < batch; ++a) {
        const auto slot = brains[a]->denseSlot();
        std::copy(slot.full_input.begin(), slot.full_input.end(),
                  buf_inputs_.begin() + a * in_dim);
        // Working-memory injection addend (size h_dim). Empty => leave zeros.
        if (!slot.hidden_target_addend.empty()) {
            std::copy(slot.hidden_target_addend.begin(), slot.hidden_target_addend.end(),
                      buf_hidden_addend_.begin() + a * h_dim);
            any_addend = true;
        }
        buf_hidden_alphas_[a] = slot.hidden_alpha;
        buf_action_alphas_[a] = slot.action_alpha;
        std::copy(slot.hidden_io.begin(), slot.hidden_io.end(),
                  buf_hidden_io_.begin() + a * h_dim);
        std::copy(slot.action_io.begin(), slot.action_io.end(),
                  buf_action_io_.begin() + a * a_dim);
    }

    // ---- cohort identity (cheap): same brains + same sampled weights ----
    // Genome weights are lifetime-constant, so a matching cohort lets us reuse
    // GPU-resident weights and skip the (CPU) re-marshal + (PCIe) re-upload.
    std::vector<const void*> cohort_ptrs(batch);
    unsigned long long fp = 1469598103934665603ULL;  // FNV-1a offset basis
    const auto mix = [&fp](unsigned long long v) { fp ^= v; fp *= 1099511628211ULL; };
    const auto fbits = [](float f) -> unsigned long long {
        unsigned int u = 0; std::memcpy(&u, &f, sizeof(u));
        return static_cast<unsigned long long>(u);
    };
    mix(batch); mix(in_dim); mix(h_dim); mix(a_dim); mix(i_dim);
    bool same_members = cohort_resident_ && (last_cohort_ptrs_.size() == batch);
    for (std::size_t a = 0; a < batch; ++a) {
        const auto slot = brains[a]->denseSlot();
        const void* p = static_cast<const void*>(slot.input_hidden_weights.data());
        cohort_ptrs[a] = p;
        mix(reinterpret_cast<unsigned long long>(p));
        const auto& w = slot.input_hidden_weights;
        if (!w.empty()) {
            mix(fbits(w.front()));
            mix(fbits(w[w.size() / 2]));
            mix(fbits(w.back()));
        }
        if (same_members && last_cohort_ptrs_[a] != p) same_members = false;
    }
    const bool same_cohort = same_members && (fp == last_fingerprint_);

    // Marshal the lifetime-constant weight/bias tensors. Only needed on a cohort
    // change (to (re)upload) or for the CPU fallback path.
    const auto marshalWeights = [&]() {
        buf_weights_ih_.assign(batch * in_dim * h_dim, 0.0f);
        buf_bias_h_.assign(batch * h_dim, 0.0f);
        buf_weights_ha_.assign(batch * h_dim * a_dim, 0.0f);
        buf_bias_a_.assign(batch * a_dim, 0.0f);
        buf_weights_hi_.assign(batch * h_dim * i_dim, 0.0f);
        buf_bias_i_.assign(batch * i_dim, 0.0f);
        for (std::size_t a = 0; a < batch; ++a) {
            const auto slot = brains[a]->denseSlot();
            std::copy(slot.input_hidden_weights.begin(), slot.input_hidden_weights.end(),
                      buf_weights_ih_.begin() + a * in_dim * h_dim);
            std::copy(slot.hidden_bias.begin(), slot.hidden_bias.end(),
                      buf_bias_h_.begin() + a * h_dim);
            std::copy(slot.hidden_action_weights.begin(), slot.hidden_action_weights.end(),
                      buf_weights_ha_.begin() + a * h_dim * a_dim);
            std::copy(slot.action_bias.begin(), slot.action_bias.end(),
                      buf_bias_a_.begin() + a * a_dim);
            std::copy(slot.hidden_interface_weights.begin(), slot.hidden_interface_weights.end(),
                      buf_weights_hi_.begin() + a * h_dim * i_dim);
            std::copy(slot.interface_bias.begin(), slot.interface_bias.end(),
                      buf_bias_i_.begin() + a * i_dim);
        }
    };
    const auto addendSpan = [&]() -> std::span<const float> {
        return any_addend ? std::span<const float>(buf_hidden_addend_)
                          : std::span<const float>();
    };

    bool gpu_ok = false;
    bool reused = false;
    const bool prefer_gpu = (active_backend_ == Backend::kGpu)
                            || (backend_choice_ == Backend::kAuto && gpu_.ready());

    if (prefer_gpu && gpu_.ready()) {
        if (same_cohort) {
            // Fast path: weights already resident, push only inputs/state (~0.1MB
            // vs ~14MB), reuse d_weights_* on device.
            gpu_ok = gpu_.forwardResident(batch, in_dim, h_dim, a_dim, i_dim,
                                          buf_inputs_, addendSpan(),
                                          buf_hidden_alphas_, buf_action_alphas_,
                                          buf_hidden_io_, buf_action_io_,
                                          buf_interface_out_);
            reused = gpu_ok;
        }
        if (!gpu_ok) {
            // Cohort changed (or resident path refused): (re)upload weights once,
            // then run resident forward for this tick.
            marshalWeights();
            if (gpu_.uploadCohort(batch, in_dim, h_dim, a_dim, i_dim,
                                  buf_weights_ih_, buf_bias_h_,
                                  buf_weights_ha_, buf_bias_a_,
                                  buf_weights_hi_, buf_bias_i_)) {
                gpu_ok = gpu_.forwardResident(batch, in_dim, h_dim, a_dim, i_dim,
                                              buf_inputs_, addendSpan(),
                                              buf_hidden_alphas_, buf_action_alphas_,
                                              buf_hidden_io_, buf_action_io_,
                                              buf_interface_out_);
            }
        }
    }

    if (!gpu_ok) {
        // CPU fallback needs the full weight buffers marshalled.
        marshalWeights();
        BatchedDenseGpu::forwardCpu(batch, in_dim, h_dim, a_dim, i_dim,
                                    buf_inputs_, buf_weights_ih_, buf_bias_h_,
                                    buf_weights_ha_, buf_bias_a_,
                                    buf_weights_hi_, buf_bias_i_,
                                    addendSpan(),
                                    buf_hidden_alphas_, buf_action_alphas_,
                                    buf_hidden_io_, buf_action_io_, buf_interface_out_);
    }

    // Remember the cohort iff GPU weights are now resident; CPU path drops it.
    cohort_resident_ = gpu_ok;
    last_cohort_ptrs_ = std::move(cohort_ptrs);
    last_fingerprint_ = fp;

    // Write batched outputs back into each agent's dense state. Hidden/action
    // are integrated in-place; interface is overwritten.
    for (std::size_t a = 0; a < batch; ++a) {
        const auto slot = brains[a]->denseSlot();
        std::copy(buf_hidden_io_.begin() + a * h_dim,
                  buf_hidden_io_.begin() + (a + 1) * h_dim,
                  slot.hidden_io.begin());
        std::copy(buf_action_io_.begin() + a * a_dim,
                  buf_action_io_.begin() + (a + 1) * a_dim,
                  slot.action_io.begin());
        std::copy(buf_interface_out_.begin() + a * i_dim,
                  buf_interface_out_.begin() + (a + 1) * i_dim,
                  slot.interface_out.begin());
    }

    last_batch_size_ = batch;
    last_batch_used_gpu_ = gpu_ok;
    last_batch_reused_weights_ = reused;
}

}  // namespace neuro::routes::protagonist
