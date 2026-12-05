#include <cuda_runtime.h>

#include <cstddef>
#include <cmath>
#include <new>
#include <vector>
#include <cstring>

namespace {

__device__ float sigmoidValue(float x) {
    if (x >= 0.0f) {
        const float z = expf(-x);
        return 1.0f / (1.0f + z);
    }
    const float z = expf(x);
    return z / (1.0f + z);
}

__global__ void cfcBackboneKernel(const float* __restrict__ inputs,
                                  const float* __restrict__ hidden,
                                  const float* __restrict__ weights,
                                  const float* __restrict__ bias,
                                  float* __restrict__ backbone,
                                  int input_dim,
                                  int hidden_dim,
                                  int backbone_dim) {
    const int a = static_cast<int>(blockIdx.y);
    const int b = static_cast<int>(blockIdx.x * blockDim.x + threadIdx.x);

    extern __shared__ float shared_input_hidden[];
    const int input_off = a * input_dim;
    const int hidden_off = a * hidden_dim;
    const int weight_off = a * (input_dim + hidden_dim) * backbone_dim;
    const int bias_off = a * backbone_dim;

    for (int i = static_cast<int>(threadIdx.x); i < input_dim; i += static_cast<int>(blockDim.x)) {
        shared_input_hidden[i] = inputs[input_off + i];
    }
    for (int h = static_cast<int>(threadIdx.x); h < hidden_dim; h += static_cast<int>(blockDim.x)) {
        shared_input_hidden[input_dim + h] = hidden[hidden_off + h];
    }
    __syncthreads();
    if (b >= backbone_dim) return;

    float sum = bias[bias_off + b];
    for (int i = 0; i < input_dim; ++i) {
        sum += shared_input_hidden[i] * weights[weight_off + i * backbone_dim + b];
    }
    const int hidden_weight_off = weight_off + input_dim * backbone_dim;
    for (int h = 0; h < hidden_dim; ++h) {
        sum += shared_input_hidden[input_dim + h] * weights[hidden_weight_off + h * backbone_dim + b];
    }
    backbone[a * backbone_dim + b] = sum * sigmoidValue(sum);
}

__global__ void cfcHiddenKernel(const float* __restrict__ backbone,
                                const float* __restrict__ gate_weights,
                                const float* __restrict__ gate_bias,
                                float* __restrict__ hidden_io,
                                float dt,
                                int hidden_dim,
                                int backbone_dim) {
    const int a = static_cast<int>(blockIdx.y);
    const int h = static_cast<int>(blockIdx.x * blockDim.x + threadIdx.x);

    extern __shared__ float shared_backbone[];
    const int backbone_off = a * backbone_dim;
    for (int b = static_cast<int>(threadIdx.x); b < backbone_dim; b += static_cast<int>(blockDim.x)) {
        shared_backbone[b] = backbone[backbone_off + b];
    }
    __syncthreads();
    if (h >= hidden_dim) return;

    const int gate_width = 4 * hidden_dim;
    const int weight_off = a * backbone_dim * gate_width;
    const int bias_off = a * gate_width;

    float ff1 = gate_bias[bias_off + h];
    float ff2 = gate_bias[bias_off + hidden_dim + h];
    float ta = gate_bias[bias_off + 2 * hidden_dim + h];
    float tb = gate_bias[bias_off + 3 * hidden_dim + h];
    for (int b = 0; b < backbone_dim; ++b) {
        const float backbone_value = shared_backbone[b];
        const int row = weight_off + b * gate_width;
        ff1 += backbone_value * gate_weights[row + h];
        ff2 += backbone_value * gate_weights[row + hidden_dim + h];
        ta += backbone_value * gate_weights[row + 2 * hidden_dim + h];
        tb += backbone_value * gate_weights[row + 3 * hidden_dim + h];
    }
    const float interpolation = sigmoidValue(ta * dt + tb);
    const float candidate = (1.0f - interpolation) * tanhf(ff1)
                          + interpolation * tanhf(ff2);
    hidden_io[a * hidden_dim + h] += interpolation * (candidate - hidden_io[a * hidden_dim + h]);
}

__global__ void cfcActionKernel(const float* __restrict__ hidden,
                                const float* __restrict__ weights,
                                const float* __restrict__ bias,
                                float* __restrict__ action_io,
                                const float* __restrict__ action_alphas,
                                int hidden_dim,
                                int action_dim) {
    const int a = static_cast<int>(blockIdx.y);
    const int o = static_cast<int>(blockIdx.x * blockDim.x + threadIdx.x);

    extern __shared__ float shared_hidden[];
    const int hidden_off = a * hidden_dim;
    for (int h = static_cast<int>(threadIdx.x); h < hidden_dim; h += static_cast<int>(blockDim.x)) {
        shared_hidden[h] = hidden[hidden_off + h];
    }
    __syncthreads();
    if (o >= action_dim) return;

    const int weight_off = a * hidden_dim * action_dim;
    const int bias_off = a * action_dim;
    const int out_off = a * action_dim;

    float sum = bias[bias_off + o];
    for (int h = 0; h < hidden_dim; ++h) {
        sum += shared_hidden[h] * weights[weight_off + h * action_dim + o];
    }
    const float target = tanhf(sum);
    const int idx = out_off + o;
    action_io[idx] += action_alphas[a] * (target - action_io[idx]);
}

bool ensureBuffer(float*& ptr, std::size_t& capacity, std::size_t needed) {
    if (needed <= capacity) return true;
    if (ptr != nullptr) {
        cudaFree(ptr);
        ptr = nullptr;
        capacity = 0;
    }
    if (needed == 0) return true;
    if (cudaMalloc(reinterpret_cast<void**>(&ptr), needed * sizeof(float)) != cudaSuccess) {
        ptr = nullptr;
        capacity = 0;
        return false;
    }
    capacity = needed;
    return true;
}

void freeBuffer(float*& ptr, std::size_t& capacity) {
    if (ptr != nullptr) cudaFree(ptr);
    ptr = nullptr;
    capacity = 0;
}

}  // namespace

struct BatchedCfcGpuCudaHandle {
    cudaStream_t stream{nullptr};

    float* d_inputs{nullptr};           std::size_t cap_inputs{0};
    float* d_backbone{nullptr};         std::size_t cap_backbone{0};
    float* d_hidden{nullptr};           std::size_t cap_hidden{0};
    float* d_action{nullptr};           std::size_t cap_action{0};
    float* d_action_alphas{nullptr};    std::size_t cap_action_alphas{0};

    float* d_backbone_weights{nullptr}; std::size_t cap_backbone_weights{0};
    float* d_backbone_bias{nullptr};    std::size_t cap_backbone_bias{0};
    float* d_gate_weights{nullptr};     std::size_t cap_gate_weights{0};
    float* d_gate_bias{nullptr};        std::size_t cap_gate_bias{0};
    float* d_action_weights{nullptr};   std::size_t cap_action_weights{0};
    float* d_action_bias{nullptr};      std::size_t cap_action_bias{0};

    bool weights_resident{false};
    std::vector<float> hidden_shadow;
    std::vector<float> action_shadow;
    std::vector<float> action_alpha_shadow;
    std::size_t res_batch{0};
    std::size_t res_input_dim{0};
    std::size_t res_hidden_dim{0};
    std::size_t res_backbone_dim{0};
    std::size_t res_action_dim{0};
};

namespace {

bool launchCfcKernels(BatchedCfcGpuCudaHandle* handle,
                      std::size_t batch_size,
                      std::size_t input_dim,
                      std::size_t hidden_dim,
                      std::size_t backbone_dim,
                      std::size_t action_dim,
                      float dt) {
    auto block_size_for = [](std::size_t n) {
        std::size_t size = 32;
        while (size < n && size < 128) size *= 2;
        return static_cast<unsigned int>(size);
    };
    auto blocks = [](std::size_t n, unsigned int block_size) {
        return static_cast<unsigned int>((n + block_size - 1) / block_size);
    };
    const unsigned int backbone_block = block_size_for(backbone_dim);
    const unsigned int hidden_block = block_size_for(hidden_dim);
    const unsigned int action_block = block_size_for(action_dim);
    const dim3 backbone_grid(blocks(backbone_dim, backbone_block), static_cast<unsigned int>(batch_size));
    const dim3 hidden_grid(blocks(hidden_dim, hidden_block), static_cast<unsigned int>(batch_size));
    const dim3 action_grid(blocks(action_dim, action_block), static_cast<unsigned int>(batch_size));
    const std::size_t backbone_shared_bytes = (input_dim + hidden_dim) * sizeof(float);
    const std::size_t hidden_shared_bytes = backbone_dim * sizeof(float);
    const std::size_t action_shared_bytes = hidden_dim * sizeof(float);

    cfcBackboneKernel<<<backbone_grid, backbone_block, backbone_shared_bytes, handle->stream>>>(
        handle->d_inputs, handle->d_hidden, handle->d_backbone_weights,
        handle->d_backbone_bias, handle->d_backbone,
        static_cast<int>(input_dim), static_cast<int>(hidden_dim), static_cast<int>(backbone_dim));
    cfcHiddenKernel<<<hidden_grid, hidden_block, hidden_shared_bytes, handle->stream>>>(
        handle->d_backbone, handle->d_gate_weights, handle->d_gate_bias,
        handle->d_hidden, dt,
        static_cast<int>(hidden_dim), static_cast<int>(backbone_dim));
    cfcActionKernel<<<action_grid, action_block, action_shared_bytes, handle->stream>>>(
        handle->d_hidden, handle->d_action_weights, handle->d_action_bias,
        handle->d_action, handle->d_action_alphas,
        static_cast<int>(hidden_dim), static_cast<int>(action_dim));
    return cudaGetLastError() == cudaSuccess;
}

}  // namespace

extern "C" bool batchedCfcGpuCudaSupported() {
    int device_count = 0;
    return cudaGetDeviceCount(&device_count) == cudaSuccess && device_count > 0;
}

extern "C" BatchedCfcGpuCudaHandle* batchedCfcGpuCudaCreate() {
    if (!batchedCfcGpuCudaSupported()) return nullptr;
    auto* handle = new (std::nothrow) BatchedCfcGpuCudaHandle{};
    if (handle == nullptr) return nullptr;
    if (cudaStreamCreate(&handle->stream) != cudaSuccess) {
        delete handle;
        return nullptr;
    }
    return handle;
}

extern "C" void batchedCfcGpuCudaDestroy(BatchedCfcGpuCudaHandle* handle) {
    if (handle == nullptr) return;
    if (handle->stream != nullptr) cudaStreamDestroy(handle->stream);
    freeBuffer(handle->d_inputs, handle->cap_inputs);
    freeBuffer(handle->d_backbone, handle->cap_backbone);
    freeBuffer(handle->d_hidden, handle->cap_hidden);
    freeBuffer(handle->d_action, handle->cap_action);
    freeBuffer(handle->d_action_alphas, handle->cap_action_alphas);
    freeBuffer(handle->d_backbone_weights, handle->cap_backbone_weights);
    freeBuffer(handle->d_backbone_bias, handle->cap_backbone_bias);
    freeBuffer(handle->d_gate_weights, handle->cap_gate_weights);
    freeBuffer(handle->d_gate_bias, handle->cap_gate_bias);
    freeBuffer(handle->d_action_weights, handle->cap_action_weights);
    freeBuffer(handle->d_action_bias, handle->cap_action_bias);
    delete handle;
}

extern "C" bool batchedCfcGpuCudaUploadCohort(BatchedCfcGpuCudaHandle* handle,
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
                                              const float* action_bias) {
    if (handle == nullptr || batch_size == 0) return false;
    handle->weights_resident = false;
    handle->hidden_shadow.clear();
    handle->action_shadow.clear();
    handle->action_alpha_shadow.clear();

    const std::size_t gate_width = 4 * hidden_dim;
    const std::size_t n_wb = batch_size * (input_dim + hidden_dim) * backbone_dim;
    const std::size_t n_bb = batch_size * backbone_dim;
    const std::size_t n_wg = batch_size * backbone_dim * gate_width;
    const std::size_t n_bg = batch_size * gate_width;
    const std::size_t n_wa = batch_size * hidden_dim * action_dim;
    const std::size_t n_ba = batch_size * action_dim;

    if (!ensureBuffer(handle->d_backbone_weights, handle->cap_backbone_weights, n_wb)
        || !ensureBuffer(handle->d_backbone_bias, handle->cap_backbone_bias, n_bb)
        || !ensureBuffer(handle->d_gate_weights, handle->cap_gate_weights, n_wg)
        || !ensureBuffer(handle->d_gate_bias, handle->cap_gate_bias, n_bg)
        || !ensureBuffer(handle->d_action_weights, handle->cap_action_weights, n_wa)
        || !ensureBuffer(handle->d_action_bias, handle->cap_action_bias, n_ba)) {
        return false;
    }

    auto up = [&](float* dst, const float* src, std::size_t count) -> bool {
        if (count == 0) return true;
        return cudaMemcpyAsync(dst, src, count * sizeof(float), cudaMemcpyHostToDevice, handle->stream) == cudaSuccess;
    };
    if (!up(handle->d_backbone_weights, backbone_weights, n_wb)
        || !up(handle->d_backbone_bias, backbone_bias, n_bb)
        || !up(handle->d_gate_weights, gate_weights, n_wg)
        || !up(handle->d_gate_bias, gate_bias, n_bg)
        || !up(handle->d_action_weights, action_weights, n_wa)
        || !up(handle->d_action_bias, action_bias, n_ba)) {
        return false;
    }
    if (cudaStreamSynchronize(handle->stream) != cudaSuccess) return false;

    handle->weights_resident = true;
    handle->res_batch = batch_size;
    handle->res_input_dim = input_dim;
    handle->res_hidden_dim = hidden_dim;
    handle->res_backbone_dim = backbone_dim;
    handle->res_action_dim = action_dim;
    return true;
}

extern "C" bool batchedCfcGpuCudaForwardResident(BatchedCfcGpuCudaHandle* handle,
                                                 std::size_t batch_size,
                                                 std::size_t input_dim,
                                                 std::size_t hidden_dim,
                                                 std::size_t backbone_dim,
                                                 std::size_t action_dim,
                                                 float dt,
                                                 const float* inputs,
                                                 const float* action_alphas,
                                                 float* hidden_io,
                                                 float* action_io) {
    if (handle == nullptr || batch_size == 0) return false;
    if (!handle->weights_resident
        || handle->res_batch != batch_size
        || handle->res_input_dim != input_dim
        || handle->res_hidden_dim != hidden_dim
        || handle->res_backbone_dim != backbone_dim
        || handle->res_action_dim != action_dim) {
        return false;
    }

    const std::size_t n_inputs = batch_size * input_dim;
    const std::size_t n_backbone = batch_size * backbone_dim;
    const std::size_t n_hidden = batch_size * hidden_dim;
    const std::size_t n_action = batch_size * action_dim;

    if (!ensureBuffer(handle->d_inputs, handle->cap_inputs, n_inputs)
        || !ensureBuffer(handle->d_backbone, handle->cap_backbone, n_backbone)
        || !ensureBuffer(handle->d_hidden, handle->cap_hidden, n_hidden)
        || !ensureBuffer(handle->d_action, handle->cap_action, n_action)
        || !ensureBuffer(handle->d_action_alphas, handle->cap_action_alphas, batch_size)) {
        return false;
    }

    auto up = [&](float* dst, const float* src, std::size_t count) -> bool {
        if (count == 0) return true;
        return cudaMemcpyAsync(dst, src, count * sizeof(float), cudaMemcpyHostToDevice, handle->stream) == cudaSuccess;
    };
    auto down = [&](float* dst, const float* src, std::size_t count) -> bool {
        if (count == 0) return true;
        return cudaMemcpyAsync(dst, src, count * sizeof(float), cudaMemcpyDeviceToHost, handle->stream) == cudaSuccess;
    };

    const bool state_matches =
        handle->hidden_shadow.size() == n_hidden
        && handle->action_shadow.size() == n_action
        && handle->action_alpha_shadow.size() == batch_size
        && (n_hidden == 0 || std::memcmp(handle->hidden_shadow.data(), hidden_io, n_hidden * sizeof(float)) == 0)
        && (n_action == 0 || std::memcmp(handle->action_shadow.data(), action_io, n_action * sizeof(float)) == 0)
        && (batch_size == 0 || std::memcmp(handle->action_alpha_shadow.data(), action_alphas, batch_size * sizeof(float)) == 0);

    if (!up(handle->d_inputs, inputs, n_inputs)) {
        return false;
    }
    if (!state_matches
        && (!up(handle->d_hidden, hidden_io, n_hidden)
            || !up(handle->d_action, action_io, n_action)
            || !up(handle->d_action_alphas, action_alphas, batch_size))) {
        return false;
    }

    handle->hidden_shadow.clear();
    handle->action_shadow.clear();
    handle->action_alpha_shadow.clear();
    if (!launchCfcKernels(handle, batch_size, input_dim, hidden_dim,
                          backbone_dim, action_dim, dt)) {
        return false;
    }

    if (!down(hidden_io, handle->d_hidden, n_hidden)
        || !down(action_io, handle->d_action, n_action)) {
        return false;
    }
    if (cudaStreamSynchronize(handle->stream) != cudaSuccess) return false;

    handle->hidden_shadow.assign(hidden_io, hidden_io + n_hidden);
    handle->action_shadow.assign(action_io, action_io + n_action);
    handle->action_alpha_shadow.assign(action_alphas, action_alphas + batch_size);
    return true;
}

extern "C" bool batchedCfcGpuCudaForwardResidentDeviceOnly(BatchedCfcGpuCudaHandle* handle,
                                                           std::size_t batch_size,
                                                           std::size_t input_dim,
                                                           std::size_t hidden_dim,
                                                           std::size_t backbone_dim,
                                                           std::size_t action_dim,
                                                           float dt,
                                                           std::size_t ticks) {
    if (handle == nullptr || batch_size == 0 || ticks == 0) return false;
    if (!handle->weights_resident
        || handle->res_batch != batch_size
        || handle->res_input_dim != input_dim
        || handle->res_hidden_dim != hidden_dim
        || handle->res_backbone_dim != backbone_dim
        || handle->res_action_dim != action_dim) {
        return false;
    }
    for (std::size_t tick = 0; tick < ticks; ++tick) {
        if (!launchCfcKernels(handle, batch_size, input_dim, hidden_dim,
                              backbone_dim, action_dim, dt)) {
            return false;
        }
    }
    return cudaStreamSynchronize(handle->stream) == cudaSuccess;
}
