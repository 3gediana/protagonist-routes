#include "brain/BatchedCfcGpu.h"

#include <cmath>
#include <utility>
#include <vector>

namespace neuro::routes::protagonist {

namespace {
inline float sigmoidStable(float x) {
    if (x >= 0.0f) {
        const float z = std::exp(-x);
        return 1.0f / (1.0f + z);
    }
    const float z = std::exp(x);
    return z / (1.0f + z);
}
inline float activate(float x) { return std::tanh(x); }
}  // namespace

#if defined(NEURAL_ECO_HAS_PROTAGONIST_CUDA)
extern "C" {
struct BatchedCfcGpuCudaHandle;
bool batchedCfcGpuCudaSupported();
BatchedCfcGpuCudaHandle* batchedCfcGpuCudaCreate();
void batchedCfcGpuCudaDestroy(BatchedCfcGpuCudaHandle* handle);
bool batchedCfcGpuCudaUploadCohort(BatchedCfcGpuCudaHandle* handle,
                                   std::size_t batch_size,
                                   std::size_t input_dim,
                                   std::size_t hidden_dim,
                                   std::size_t backbone_dim,
                                   std::size_t action_dim,
                                   const float* backbone_weights,
                                   const float* backbone_bias,
                                   const float* gate_weights,
                                   const float* gate_bias,
                                   const float* action_weights,
                                   const float* action_bias);
bool batchedCfcGpuCudaForwardResident(BatchedCfcGpuCudaHandle* handle,
                                      std::size_t batch_size,
                                      std::size_t input_dim,
                                      std::size_t hidden_dim,
                                      std::size_t backbone_dim,
                                      std::size_t action_dim,
                                      float dt,
                                      const float* inputs,
                                      const float* action_alphas,
                                      float* hidden_io,
                                      float* action_io);
bool batchedCfcGpuCudaForwardResidentDeviceOnly(BatchedCfcGpuCudaHandle* handle,
                                                std::size_t batch_size,
                                                std::size_t input_dim,
                                                std::size_t hidden_dim,
                                                std::size_t backbone_dim,
                                                std::size_t action_dim,
                                                float dt,
                                                std::size_t ticks);
}
#endif

struct BatchedCfcGpu::Impl {
#if defined(NEURAL_ECO_HAS_PROTAGONIST_CUDA)
    BatchedCfcGpuCudaHandle* handle{nullptr};
    Impl() : handle(batchedCfcGpuCudaCreate()) {}
    ~Impl() { if (handle != nullptr) batchedCfcGpuCudaDestroy(handle); }
    bool ready() const { return handle != nullptr; }
#else
    bool ready() const { return false; }
#endif
};

BatchedCfcGpu::BatchedCfcGpu() : impl_(std::make_unique<Impl>()) {}
BatchedCfcGpu::~BatchedCfcGpu() = default;
BatchedCfcGpu::BatchedCfcGpu(BatchedCfcGpu&&) noexcept = default;
BatchedCfcGpu& BatchedCfcGpu::operator=(BatchedCfcGpu&&) noexcept = default;

bool BatchedCfcGpu::supported() {
#if defined(NEURAL_ECO_HAS_PROTAGONIST_CUDA)
    return batchedCfcGpuCudaSupported();
#else
    return false;
#endif
}

bool BatchedCfcGpu::ready() const {
    return impl_ != nullptr && impl_->ready();
}

bool BatchedCfcGpu::uploadCohort(std::size_t batch_size,
                                 std::size_t input_dim,
                                 std::size_t hidden_dim,
                                 std::size_t backbone_dim,
                                 std::size_t action_dim,
                                 std::span<const float> backbone_weights,
                                 std::span<const float> backbone_bias,
                                 std::span<const float> gate_weights,
                                 std::span<const float> gate_bias,
                                 std::span<const float> action_weights,
                                 std::span<const float> action_bias) {
#if defined(NEURAL_ECO_HAS_PROTAGONIST_CUDA)
    if (!ready()) return false;
    return batchedCfcGpuCudaUploadCohort(impl_->handle,
                                         batch_size, input_dim, hidden_dim,
                                         backbone_dim, action_dim,
                                         backbone_weights.data(), backbone_bias.data(),
                                         gate_weights.data(), gate_bias.data(),
                                         action_weights.data(), action_bias.data());
#else
    (void)batch_size; (void)input_dim; (void)hidden_dim; (void)backbone_dim; (void)action_dim;
    (void)backbone_weights; (void)backbone_bias; (void)gate_weights; (void)gate_bias;
    (void)action_weights; (void)action_bias;
    return false;
#endif
}

bool BatchedCfcGpu::forwardResident(std::size_t batch_size,
                                    std::size_t input_dim,
                                    std::size_t hidden_dim,
                                    std::size_t backbone_dim,
                                    std::size_t action_dim,
                                    float dt,
                                    std::span<const float> inputs,
                                    std::span<const float> action_alphas,
                                    std::span<float> hidden_io,
                                    std::span<float> action_io) {
#if defined(NEURAL_ECO_HAS_PROTAGONIST_CUDA)
    if (!ready()) return false;
    return batchedCfcGpuCudaForwardResident(impl_->handle,
                                            batch_size, input_dim, hidden_dim,
                                            backbone_dim, action_dim, dt,
                                            inputs.data(), action_alphas.data(),
                                            hidden_io.data(), action_io.data());
#else
    (void)batch_size; (void)input_dim; (void)hidden_dim; (void)backbone_dim; (void)action_dim;
    (void)dt; (void)inputs; (void)action_alphas; (void)hidden_io; (void)action_io;
    return false;
#endif
}

bool BatchedCfcGpu::forwardResidentDeviceOnly(std::size_t batch_size,
                                              std::size_t input_dim,
                                              std::size_t hidden_dim,
                                              std::size_t backbone_dim,
                                              std::size_t action_dim,
                                              float dt,
                                              std::size_t ticks) {
#if defined(NEURAL_ECO_HAS_PROTAGONIST_CUDA)
    if (!ready()) return false;
    return batchedCfcGpuCudaForwardResidentDeviceOnly(impl_->handle,
                                                      batch_size, input_dim, hidden_dim,
                                                      backbone_dim, action_dim, dt, ticks);
#else
    (void)batch_size; (void)input_dim; (void)hidden_dim; (void)backbone_dim; (void)action_dim;
    (void)dt; (void)ticks;
    return false;
#endif
}

bool BatchedCfcGpu::forward(std::size_t batch_size,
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
                            std::span<float> action_io) {
    if (!uploadCohort(batch_size, input_dim, hidden_dim, backbone_dim, action_dim,
                      backbone_weights, backbone_bias, gate_weights, gate_bias,
                      action_weights, action_bias)) {
        return false;
    }
    return forwardResident(batch_size, input_dim, hidden_dim, backbone_dim, action_dim,
                           dt, inputs, action_alphas, hidden_io, action_io);
}

void BatchedCfcGpu::forwardCpu(std::size_t batch_size,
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
                               std::span<float> action_io) {
    const std::size_t gate_width = 4 * hidden_dim;
    std::vector<float> backbone_state(backbone_dim, 0.0f);
    for (std::size_t a = 0; a < batch_size; ++a) {
        const float* input = inputs.data() + a * input_dim;
        const float* wb = backbone_weights.data() + a * (input_dim + hidden_dim) * backbone_dim;
        const float* bb = backbone_bias.data() + a * backbone_dim;
        const float* wg = gate_weights.data() + a * backbone_dim * gate_width;
        const float* bg = gate_bias.data() + a * gate_width;
        const float* wa = action_weights.data() + a * hidden_dim * action_dim;
        const float* ba = action_bias.data() + a * action_dim;
        float* hidden = hidden_io.data() + a * hidden_dim;
        float* action = action_io.data() + a * action_dim;
        const float action_alpha = action_alphas[a];

        for (std::size_t b = 0; b < backbone_dim; ++b) {
            float sum = bb[b];
            for (std::size_t i = 0; i < input_dim; ++i) {
                sum += input[i] * wb[i * backbone_dim + b];
            }
            const std::size_t hidden_offset = input_dim * backbone_dim;
            for (std::size_t h = 0; h < hidden_dim; ++h) {
                sum += hidden[h] * wb[hidden_offset + h * backbone_dim + b];
            }
            backbone_state[b] = sum * sigmoidStable(sum);
        }

        for (std::size_t h = 0; h < hidden_dim; ++h) {
            float ff1 = bg[h];
            float ff2 = bg[hidden_dim + h];
            float ta = bg[2 * hidden_dim + h];
            float tb = bg[3 * hidden_dim + h];
            for (std::size_t b = 0; b < backbone_dim; ++b) {
                const float backbone = backbone_state[b];
                const std::size_t row = b * gate_width;
                ff1 += backbone * wg[row + h];
                ff2 += backbone * wg[row + hidden_dim + h];
                ta += backbone * wg[row + 2 * hidden_dim + h];
                tb += backbone * wg[row + 3 * hidden_dim + h];
            }
            const float interpolation = sigmoidStable(ta * dt + tb);
            const float candidate = (1.0f - interpolation) * activate(ff1)
                                  + interpolation * activate(ff2);
            hidden[h] += interpolation * (candidate - hidden[h]);
        }

        for (std::size_t o = 0; o < action_dim; ++o) {
            float sum = ba[o];
            for (std::size_t h = 0; h < hidden_dim; ++h) {
                sum += hidden[h] * wa[h * action_dim + o];
            }
            const float target = activate(sum);
            action[o] += action_alpha * (target - action[o]);
        }
    }
}

}  // namespace neuro::routes::protagonist
