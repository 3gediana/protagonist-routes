#pragma once

#include "brain/DNCMemory.h"
#include "brain/BatchedCfcGpu.h"
#include "brain/SpatialMemoryBank.h"
#include "brain/EpisodicMemoryBank.h"
#include "brain/SocialMemoryBank.h"
#include "brain/GoalMemory.h"
#include "brain/ProtagonistBrainV3Components.h"
#include "core/interfaces/IBrain.h"

#include <memory>
#include <span>
#include <vector>

namespace neuro::routes::protagonist {

struct DNCStateSummary {
    float usage_mean{0.0f};
    float usage_max{0.0f};
    float write_peak{0.0f};
    float read_peak{0.0f};
    float read_norm{0.0f};
    float precedence_peak{0.0f};
    float write_focus_slot{0.0f};
    float read_focus_slot{0.0f};
};

struct NRMStateSummary {
    float modulator_mean{0.0f};
    float modulator_std{0.0f};
    float modulator_delta_mean{0.0f};
    float modulator_fast_delta_mean{0.0f};
    float modulator_slow_delta_mean{0.0f};
};

class ProtagonistGenome;
class ProtagonistDenseGpu;

class ProtagonistBrain final : public IBrain, public IBatchableBrain {
public:
    ProtagonistBrain(std::size_t input_dim,
                     std::size_t hidden_dim,
                     std::size_t memory_cells,
                     std::size_t memory_slots,
                     std::size_t read_heads,
                     std::size_t action_dim,
                     std::uint32_t seed,
                     bool enable_gpu_dense = false);
    explicit ProtagonistBrain(const ProtagonistGenome& genome, bool enable_gpu_dense = false);
    ~ProtagonistBrain() override;

    std::size_t inputDim() const override;
    std::size_t outputDim() const override;
    std::span<const float> forward(std::span<const float> inputs, float dt) override;
    void reset() override;
    std::size_t parameterCount() const override;
    IBatchableBrain* asBatchable() override { return (batchable_enabled_ && !neuromodulated_recurrent_enabled_) ? this : nullptr; }
    void setBatchableEnabled(bool enabled) { batchable_enabled_ = enabled; }
    bool batchableEnabled() const { return batchable_enabled_; }

    // IBatchableBrain ---------------------------------------------------------
    void prepareInputs(std::span<const float> external_inputs, float dt) override;
    BatchedDenseSlot denseSlot() override;
    std::span<const float> finalizeOutputs(float dt) override;

    bool recurrentCfcEnabled() const { return recurrent_cfc_enabled_; }
    void setCfcResetEachTick(bool enabled) { cfc_reset_each_tick_ = enabled; }
    void setNrmMultiscaleModulatorEnabled(bool enabled) { nrm_multiscale_modulator_enabled_ = enabled; }
    void setNrmMultiscaleMaxTauSeconds(float seconds) { nrm_multiscale_max_tau_seconds_ = seconds; }
    BatchedCfcSlot cfcSlot();
    // -------------------------------------------------------------------------

    std::size_t hiddenDim() const { return hidden_dim_; }
    std::size_t memoryCells() const { return memory_cells_; }
    std::size_t memorySlots() const { return memory_slots_; }
    std::size_t readHeads() const { return read_heads_; }

    // Kin(D): low-dim genetic fingerprint of this brain, computed once from the
    // input->hidden weight vector via a deterministic sign random projection
    // (Achlioptas JL). Reproduction blends/mutates parent weights, so the
    // cosine similarity of two fingerprints approximates genetic relatedness.
    static constexpr std::size_t kGeneticFingerprintDim = 24;
    std::span<const float> geneticFingerprint() const { return genetic_fingerprint_; }

    DNCStateSummary dncSummary() const;
    NRMStateSummary nrmSummary() const;

    DNCMemory& dncMemory() { return dnc_memory_; }
    const DNCMemory& dncMemory() const { return dnc_memory_; }

    SpatialMemoryBank& spatialMemory() { return spatial_memory_; }
    const SpatialMemoryBank& spatialMemory() const { return spatial_memory_; }

    SocialMemoryBank& socialMemory() { return social_memory_; }
    const SocialMemoryBank& socialMemory() const { return social_memory_; }

    EpisodicMemoryBank& episodicMemory() { return episodic_memory_; }
    const EpisodicMemoryBank& episodicMemory() const { return episodic_memory_; }

    GoalMemory& goalMemory() { return goal_memory_; }
    const GoalMemory& goalMemory() const { return goal_memory_; }

    WorkingMemoryBank& workingMemory() { return working_memory_; }
    const WorkingMemoryBank& workingMemory() const { return working_memory_; }

    BodyStateMemory& bodyStateMemory() { return body_state_memory_; }
    const BodyStateMemory& bodyStateMemory() const { return body_state_memory_; }

private:
    void computeGeneticFingerprint();

    std::size_t external_input_dim_;
    std::size_t total_input_dim_;
    std::size_t hidden_dim_;
    std::size_t memory_cells_;
    std::size_t memory_slots_;
    std::size_t read_heads_;
    std::size_t action_dim_;
    std::vector<float> in_hidden_weights_;
    std::vector<float> hidden_bias_;
    std::vector<float> hidden_action_weights_;
    std::vector<float> action_bias_;
    std::vector<float> hidden_interface_weights_;
    std::vector<float> interface_bias_;

    bool recurrent_cfc_enabled_{false};
    bool cfc_reset_each_tick_{false};
    std::size_t cfc_backbone_dim_{0};
    std::vector<float> cfc_backbone_weights_;
    std::vector<float> cfc_backbone_bias_;
    std::vector<float> cfc_gate_weights_;
    std::vector<float> cfc_gate_bias_;
    std::vector<float> cfc_action_weights_;
    std::vector<float> cfc_action_bias_;
    std::vector<float> cfc_hidden_state_;
    std::vector<float> cfc_backbone_state_;
    std::vector<float> cfc_gate_state_;

    bool neuromodulated_recurrent_enabled_{false};
    bool nrm_multiscale_modulator_enabled_{false};
    float nrm_multiscale_max_tau_seconds_{8.0f};
    std::size_t neuromod_dim_{0};
    std::vector<float> nrm_recurrent_weights_;
    std::vector<float> nrm_recurrent_bias_;
    std::vector<float> nrm_modulator_weights_;
    std::vector<float> nrm_modulator_bias_;
    std::vector<float> nrm_gain_weights_;
    std::vector<float> nrm_tau_weights_;
    std::vector<float> nrm_tau_bias_;
    std::vector<float> nrm_action_weights_;
    std::vector<float> nrm_action_bias_;
    std::vector<float> nrm_hidden_state_;
    std::vector<float> nrm_preactivation_state_;
    std::vector<float> nrm_modulator_state_;
    float nrm_modulator_delta_mean_{0.0f};
    float nrm_modulator_fast_delta_mean_{0.0f};
    float nrm_modulator_slow_delta_mean_{0.0f};

    std::vector<float> genetic_fingerprint_;
    ObservationEncoder observation_encoder_;
    MemoryQueryEncoder memory_query_encoder_;
    BodyStateMemory body_state_memory_;
    WorkingMemoryBank working_memory_;
    BehaviorFusionTrunk behavior_fusion_trunk_;
    MotorCore motor_core_;
    ActionHeads action_heads_;
    InterfaceHead interface_head_;
    std::unique_ptr<ProtagonistDenseGpu> dense_gpu_;
    DNCMemory dnc_memory_;

    SpatialMemoryBank spatial_memory_;
    EpisodicMemoryBank episodic_memory_;
    SocialMemoryBank social_memory_;
    GoalMemory goal_memory_;

    // Batched-forward state (set by prepareInputs(), consumed by finalizeOutputs())
    std::vector<float> pending_full_input_;
    std::vector<float> pending_hidden_addend_;
    float pending_hidden_alpha_{0.0f};
    float pending_action_alpha_{0.0f};
    bool batchable_enabled_{false};
};

}  // namespace neuro::routes::protagonist
