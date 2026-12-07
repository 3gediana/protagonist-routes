#pragma once

#include "brain/DNCMemory.h"
#include "core/interfaces/IGenome.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <random>
#include <vector>

namespace neuro::routes::protagonist {

enum class ProtagonistBrainArchitecture : std::uint32_t {
    DenseDnc = 0,
    BottleneckCfc = 1,
    NeuromodulatedRecurrent = 2,
};

class ProtagonistGenome final : public IGenome {
public:
    ProtagonistGenome(GenomeId id,
                      std::size_t input_dim,
                      std::size_t hidden_dim,
                      std::size_t memory_cells,
                      std::size_t memory_slots,
                      std::size_t read_heads,
                      std::size_t action_dim,
                      ProtagonistBrainArchitecture architecture = ProtagonistBrainArchitecture::DenseDnc,
                      std::size_t cfc_backbone_dim = 0,
                      std::size_t neuromod_dim = 0);

    GenomeId id() const override;
    std::unique_ptr<IGenome> clone() const override;
    std::size_t complexity() const override;

    void setId(GenomeId id);

    std::size_t inputDim() const { return input_dim_; }
    std::size_t hiddenDim() const { return hidden_dim_; }
    std::size_t memoryCells() const { return memory_cells_; }
    std::size_t memorySlots() const { return memory_slots_; }
    std::size_t readHeads() const { return read_heads_; }
    std::size_t actionDim() const { return action_dim_; }
    std::size_t interfaceDim() const { return DNCMemory::interfaceDim(memory_cells_, read_heads_); }
    ProtagonistBrainArchitecture architecture() const { return architecture_; }
    std::size_t cfcBackboneDim() const { return cfc_backbone_dim_; }
    std::size_t neuromodDim() const { return neuromod_dim_; }
    std::size_t parameterCount() const;

    const std::vector<float>& inputHiddenWeights() const { return input_hidden_weights_; }
    const std::vector<float>& hiddenBias() const { return hidden_bias_; }
    const std::vector<float>& hiddenActionWeights() const { return hidden_action_weights_; }
    const std::vector<float>& actionBias() const { return action_bias_; }
    const std::vector<float>& hiddenInterfaceWeights() const { return hidden_interface_weights_; }
    const std::vector<float>& interfaceBias() const { return interface_bias_; }

    std::vector<float>& inputHiddenWeights() { return input_hidden_weights_; }
    std::vector<float>& hiddenBias() { return hidden_bias_; }
    std::vector<float>& hiddenActionWeights() { return hidden_action_weights_; }
    std::vector<float>& actionBias() { return action_bias_; }
    std::vector<float>& hiddenInterfaceWeights() { return hidden_interface_weights_; }
    std::vector<float>& interfaceBias() { return interface_bias_; }

    const std::vector<float>& cfcBackboneWeights() const { return cfc_backbone_weights_; }
    const std::vector<float>& cfcBackboneBias() const { return cfc_backbone_bias_; }
    const std::vector<float>& cfcGateWeights() const { return cfc_gate_weights_; }
    const std::vector<float>& cfcGateBias() const { return cfc_gate_bias_; }
    const std::vector<float>& cfcActionWeights() const { return cfc_action_weights_; }
    const std::vector<float>& cfcActionBias() const { return cfc_action_bias_; }
    std::vector<float>& cfcBackboneWeights() { return cfc_backbone_weights_; }
    std::vector<float>& cfcBackboneBias() { return cfc_backbone_bias_; }
    std::vector<float>& cfcGateWeights() { return cfc_gate_weights_; }
    std::vector<float>& cfcGateBias() { return cfc_gate_bias_; }
    std::vector<float>& cfcActionWeights() { return cfc_action_weights_; }
    std::vector<float>& cfcActionBias() { return cfc_action_bias_; }

    const std::vector<float>& nrmRecurrentWeights() const { return nrm_recurrent_weights_; }
    const std::vector<float>& nrmRecurrentBias() const { return nrm_recurrent_bias_; }
    const std::vector<float>& nrmModulatorWeights() const { return nrm_modulator_weights_; }
    const std::vector<float>& nrmModulatorBias() const { return nrm_modulator_bias_; }
    const std::vector<float>& nrmGainWeights() const { return nrm_gain_weights_; }
    const std::vector<float>& nrmTauWeights() const { return nrm_tau_weights_; }
    const std::vector<float>& nrmTauBias() const { return nrm_tau_bias_; }
    const std::vector<float>& nrmActionWeights() const { return nrm_action_weights_; }
    const std::vector<float>& nrmActionBias() const { return nrm_action_bias_; }
    std::vector<float>& nrmRecurrentWeights() { return nrm_recurrent_weights_; }
    std::vector<float>& nrmRecurrentBias() { return nrm_recurrent_bias_; }
    std::vector<float>& nrmModulatorWeights() { return nrm_modulator_weights_; }
    std::vector<float>& nrmModulatorBias() { return nrm_modulator_bias_; }
    std::vector<float>& nrmGainWeights() { return nrm_gain_weights_; }
    std::vector<float>& nrmTauWeights() { return nrm_tau_weights_; }
    std::vector<float>& nrmTauBias() { return nrm_tau_bias_; }
    std::vector<float>& nrmActionWeights() { return nrm_action_weights_; }
    std::vector<float>& nrmActionBias() { return nrm_action_bias_; }

    // P0 self-adaptive mutation: per-genome mutation step-size (sigma) that
    // co-evolves with the weights (Schwefel/Beyer self-adaptive ES). When
    // self-adaptation is enabled in ProtagonistEvolution this replaces the
    // global weight_perturb_sigma / line_sigma / mutation_boost knobs.
    // Ignored (left at its default) when self-adaptation is disabled, so the
    // legacy fixed-sigma path is byte-for-byte unchanged.
    float mutationSigma() const { return mutation_sigma_; }
    void setMutationSigma(float sigma);

    // One-pot checkpoint surgery: grow the action output dimension to
    // new_action_dim, re-striding hidden_action_weights_ (hidden-major,
    // element [h * action_dim + a]) and zero-filling the new action columns
    // and biases. The new outputs are therefore identically 0 on the first
    // step, so behavior is unchanged; evolution grows the new weights from
    // zero. Returns false (no-op) when new_action_dim <= current action_dim.
    bool extendActionDim(std::size_t new_action_dim);

    // One-pot checkpoint surgery: zero the input->hidden weights for the
    // contiguous block of input channels [begin, begin + count). Used when a
    // previously zero-fed perception is activated so the first step stays
    // unperturbed (weight * signal = 0), then evolution grows the weights.
    void zeroInputChannelWeights(std::size_t begin, std::size_t count);

    static std::unique_ptr<ProtagonistGenome> random(GenomeId id,
                                                     std::size_t input_dim,
                                                     std::size_t hidden_dim,
                                                     std::size_t memory_cells,
                                                     std::size_t memory_slots,
                                                     std::size_t read_heads,
                                                     std::size_t action_dim,
                                                     std::mt19937& rng,
                                                     ProtagonistBrainArchitecture architecture = ProtagonistBrainArchitecture::DenseDnc,
                                                     std::size_t cfc_backbone_dim = 0,
                                                     std::size_t neuromod_dim = 0);

    bool saveToFile(const std::filesystem::path& path) const;
    static std::unique_ptr<ProtagonistGenome> loadFromFile(const std::filesystem::path& path);

private:
    GenomeId id_;
    std::size_t input_dim_;
    std::size_t hidden_dim_;
    std::size_t memory_cells_;
    std::size_t memory_slots_;
    std::size_t read_heads_;
    std::size_t action_dim_;
    ProtagonistBrainArchitecture architecture_;
    std::size_t cfc_backbone_dim_;
    std::size_t neuromod_dim_;
    std::vector<float> input_hidden_weights_;
    std::vector<float> hidden_bias_;
    std::vector<float> hidden_action_weights_;
    std::vector<float> action_bias_;
    std::vector<float> hidden_interface_weights_;
    std::vector<float> interface_bias_;
    std::vector<float> cfc_backbone_weights_;
    std::vector<float> cfc_backbone_bias_;
    std::vector<float> cfc_gate_weights_;
    std::vector<float> cfc_gate_bias_;
    std::vector<float> cfc_action_weights_;
    std::vector<float> cfc_action_bias_;
    std::vector<float> nrm_recurrent_weights_;
    std::vector<float> nrm_recurrent_bias_;
    std::vector<float> nrm_modulator_weights_;
    std::vector<float> nrm_modulator_bias_;
    std::vector<float> nrm_gain_weights_;
    std::vector<float> nrm_tau_weights_;
    std::vector<float> nrm_tau_bias_;
    std::vector<float> nrm_action_weights_;
    std::vector<float> nrm_action_bias_;
    float mutation_sigma_ = 0.1f;
};

}  // namespace neuro::routes::protagonist
