#include "brain/BatchedCfcGpu.h"

#include <chrono>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using neuro::routes::protagonist::BatchedCfcGpu;

namespace {

std::vector<float> randomVector(std::size_t size, std::mt19937& rng) {
    std::normal_distribution<float> dist(0.0f, 0.2f);
    std::vector<float> out(size);
    for (auto& value : out) value = dist(rng);
    return out;
}

template <typename Fn>
double timeSeconds(Fn&& fn) {
    const auto start = std::chrono::steady_clock::now();
    fn();
    const auto end = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(end - start).count();
}

}  // namespace

int main(int argc, char** argv) {
    constexpr std::size_t input_dim = 179;
    constexpr std::size_t hidden_dim = 64;
    constexpr std::size_t backbone_dim = 32;
    constexpr std::size_t action_dim = 17;
    constexpr std::size_t gate_width = 4 * hidden_dim;
    constexpr float dt = 0.1f;
    constexpr float action_alpha = 0.8333333f;

    const bool stress = argc > 1 && std::string(argv[1]) == "--stress";

    std::mt19937 rng(20261205);
    BatchedCfcGpu gpu;
    std::cout << "gpu_ready=" << (gpu.ready() ? 1 : 0) << '\n';

    if (stress) {
        if (!gpu.ready()) return 1;
        constexpr std::size_t batch = 1024;
        const auto inputs = randomVector(batch * input_dim, rng);
        const auto backbone_weights = randomVector(batch * (input_dim + hidden_dim) * backbone_dim, rng);
        const auto backbone_bias = randomVector(batch * backbone_dim, rng);
        const auto gate_weights = randomVector(batch * backbone_dim * gate_width, rng);
        const auto gate_bias = randomVector(batch * gate_width, rng);
        const auto action_weights = randomVector(batch * hidden_dim * action_dim, rng);
        const auto action_bias = randomVector(batch * action_dim, rng);
        const std::vector<float> action_alphas(batch, action_alpha);
        std::vector<float> hidden(batch * hidden_dim, 0.0f);
        std::vector<float> action(batch * action_dim, 0.0f);
        if (!gpu.uploadCohort(batch, input_dim, hidden_dim, backbone_dim, action_dim,
                              backbone_weights, backbone_bias, gate_weights, gate_bias,
                              action_weights, action_bias)) {
            return 1;
        }
        if (!gpu.forwardResident(batch, input_dim, hidden_dim, backbone_dim, action_dim,
                                 dt, inputs, action_alphas, hidden, action)) {
            return 1;
        }
        std::cout << "stress_started batch=" << batch << '\n' << std::flush;
        while (true) {
            if (!gpu.forwardResidentDeviceOnly(batch, input_dim, hidden_dim, backbone_dim, action_dim,
                                               dt, 512)) {
                return 1;
            }
        }
    }

    for (const std::size_t batch : {std::size_t{24}, std::size_t{128}, std::size_t{512}}) {
        const auto inputs = randomVector(batch * input_dim, rng);
        const auto backbone_weights = randomVector(batch * (input_dim + hidden_dim) * backbone_dim, rng);
        const auto backbone_bias = randomVector(batch * backbone_dim, rng);
        const auto gate_weights = randomVector(batch * backbone_dim * gate_width, rng);
        const auto gate_bias = randomVector(batch * gate_width, rng);
        const auto action_weights = randomVector(batch * hidden_dim * action_dim, rng);
        const auto action_bias = randomVector(batch * action_dim, rng);
        const std::vector<float> action_alphas(batch, action_alpha);

        const std::size_t gpu_ticks = batch <= 128 ? 400 : 200;
        if (gpu.ready()) {
            std::vector<float> hidden(batch * hidden_dim, 0.0f);
            std::vector<float> action(batch * action_dim, 0.0f);
            if (!gpu.uploadCohort(batch, input_dim, hidden_dim, backbone_dim, action_dim,
                                  backbone_weights, backbone_bias, gate_weights, gate_bias,
                                  action_weights, action_bias)) {
                std::cerr << "upload failed\n";
                return 1;
            }
            gpu.forwardResident(batch, input_dim, hidden_dim, backbone_dim, action_dim,
                                dt, inputs, action_alphas, hidden, action);
            const double seconds = timeSeconds([&] {
                for (std::size_t tick = 0; tick < gpu_ticks; ++tick) {
                    if (!gpu.forwardResident(batch, input_dim, hidden_dim, backbone_dim, action_dim,
                                             dt, inputs, action_alphas, hidden, action)) {
                        std::cerr << "gpu forward failed\n";
                        std::exit(1);
                    }
                }
            });
            const double agent_ticks = static_cast<double>(batch) * gpu_ticks;
            std::cout << "gpu_batch=" << batch
                      << " ticks=" << gpu_ticks
                      << " seconds=" << seconds
                      << " agent_ticks_per_s=" << agent_ticks / seconds << '\n';
        }

        if (batch <= 128) {
            const std::size_t cpu_ticks = batch <= 24 ? 100 : 20;
            std::vector<float> hidden(batch * hidden_dim, 0.0f);
            std::vector<float> action(batch * action_dim, 0.0f);
            const double seconds = timeSeconds([&] {
                for (std::size_t tick = 0; tick < cpu_ticks; ++tick) {
                    BatchedCfcGpu::forwardCpu(batch, input_dim, hidden_dim, backbone_dim, action_dim,
                                              dt, inputs, backbone_weights, backbone_bias,
                                              gate_weights, gate_bias, action_weights, action_bias,
                                              action_alphas, hidden, action);
                }
            });
            const double agent_ticks = static_cast<double>(batch) * cpu_ticks;
            std::cout << "cpu_batch=" << batch
                      << " ticks=" << cpu_ticks
                      << " seconds=" << seconds
                      << " agent_ticks_per_s=" << agent_ticks / seconds << '\n';
        }
    }
    return 0;
}
