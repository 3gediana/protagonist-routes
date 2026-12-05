#pragma once

#include <cstddef>
#include <memory>
#include <span>

namespace neuro::routes::protagonist {

// Slot exposed by a bottleneck-CfC protagonist brain during the batched
// prepare/step/finalize pipeline. Layout is agent-major and genome tensors are
// lifetime-constant.
struct BatchedCfcSlot {
    std::size_t input_dim{0};
    std::size_t hidden_dim{0};
    std::size_t backbone_dim{0};
    std::size_t action_dim{0};
    float action_alpha{0.0f};

    std::span<const float> input;
    std::span<const float> backbone_weights;   // (input+hidden) * backbone
    std::span<const float> backbone_bias;      // backbone
    std::span<const float> gate_weights;       // backbone * 4*hidden
    std::span<const float> gate_bias;          // 4*hidden
    std::span<const float> action_weights;     // hidden * action
    std::span<const float> action_bias;        // action

    std::span<float> hidden_io;
    std::span<float> action_io;
};

// Batched bottleneck-CfC forward for agents sharing one shape. Each agent owns
// its weights, packed into flat agent-major buffers by the runner.
class BatchedCfcGpu final {
public:
    BatchedCfcGpu();
    ~BatchedCfcGpu();

    BatchedCfcGpu(BatchedCfcGpu&& other) noexcept;
    BatchedCfcGpu& operator=(BatchedCfcGpu&& other) noexcept;
    BatchedCfcGpu(const BatchedCfcGpu&) = delete;
    BatchedCfcGpu& operator=(const BatchedCfcGpu&) = delete;

    static bool supported();
    bool ready() const;

    bool uploadCohort(std::size_t batch_size,
                      std::size_t input_dim,
                      std::size_t hidden_dim,
                      std::size_t backbone_dim,
                      std::size_t action_dim,
                      std::span<const float> backbone_weights,
                      std::span<const float> backbone_bias,
                      std::span<const float> gate_weights,
                      std::span<const float> gate_bias,
                      std::span<const float> action_weights,
                      std::span<const float> action_bias);

    bool forwardResident(std::size_t batch_size,
                         std::size_t input_dim,
                         std::size_t hidden_dim,
                         std::size_t backbone_dim,
                         std::size_t action_dim,
                         float dt,
                         std::span<const float> inputs,
                         std::span<const float> action_alphas,
                         std::span<float> hidden_io,
                         std::span<float> action_io);

    bool forwardResidentDeviceOnly(std::size_t batch_size,
                                   std::size_t input_dim,
                                   std::size_t hidden_dim,
                                   std::size_t backbone_dim,
                                   std::size_t action_dim,
                                   float dt,
                                   std::size_t ticks);

    bool forward(std::size_t batch_size,
                 std::size_t input_dim,
                 std::size_t hidden_dim,
                 std::size_t backbone_dim,
                 std::size_t action_dim,
                 float dt,
                 std::span<const float> inputs,
                 std::span<const float> backbone_weights,
                 std::span<const float> backbone_bias,
                 std::span<const float> gate_weights,
                 std::span<const float> gate_bias,
                 std::span<const float> action_weights,
                 std::span<const float> action_bias,
                 std::span<const float> action_alphas,
                 std::span<float> hidden_io,
                 std::span<float> action_io);

    static void forwardCpu(std::size_t batch_size,
                           std::size_t input_dim,
                           std::size_t hidden_dim,
                           std::size_t backbone_dim,
                           std::size_t action_dim,
                           float dt,
                           std::span<const float> inputs,
                           std::span<const float> backbone_weights,
                           std::span<const float> backbone_bias,
                           std::span<const float> gate_weights,
                           std::span<const float> gate_bias,
                           std::span<const float> action_weights,
                           std::span<const float> action_bias,
                           std::span<const float> action_alphas,
                           std::span<float> hidden_io,
                           std::span<float> action_io);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace neuro::routes::protagonist
