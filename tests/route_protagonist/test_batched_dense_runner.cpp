// G1 numerical-equivalence test: ProtagonistBatchedDenseRunner with the CPU
// reference path must produce bit-exact (to within 1e-5) the same dense state
// as the per-agent ProtagonistBrain::forward() path.
//
// The contract is: when batched_dense_enabled is on, the brain's prepare ->
// runner -> finalize sequence must leave motor_core / action_heads /
// interface_head / DNC state in the same configuration as a single
// brain.forward(inputs, dt) would have produced.
//
// We verify this by:
//   1. constructing two identical sets of brains (cloned weights from the same
//      seed)
//   2. running the legacy forward() path on set A
//   3. running the batched (CPU) runner on set B with the same inputs/dt
//   4. comparing motor_core_.state(), action_heads_.outputs(),
//      interface_head_.output(), and the action span returned by finalize
//      to the action span returned by forward.

#include "brain/ProtagonistBrain.h"
#include "brain/ProtagonistGenome.h"
#include "brain/BatchedCfcGpu.h"
#include "runtime/ProtagonistBatchedDenseRunner.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <random>
#include <vector>

namespace {

using neuro::IBatchableBrain;
using neuro::routes::protagonist::ProtagonistBatchedDenseRunner;
using neuro::routes::protagonist::ProtagonistBrain;
using neuro::routes::protagonist::ProtagonistGenome;

constexpr std::size_t kBatchSize = 6;
constexpr std::size_t kInputDim = 12;
constexpr std::size_t kHiddenDim = 24;
constexpr std::size_t kMemoryCells = 8;
constexpr std::size_t kMemorySlots = 16;
constexpr std::size_t kReadHeads = 2;
constexpr std::size_t kActionDim = 7;
constexpr float kEpsilon = 1.0e-5f;
constexpr float kDt = 0.10f;

std::unique_ptr<ProtagonistBrain> makeBrain(std::uint32_t seed, bool batchable) {
    auto brain = std::make_unique<ProtagonistBrain>(kInputDim, kHiddenDim,
                                                    kMemoryCells, kMemorySlots,
                                                    kReadHeads, kActionDim,
                                                    seed, /*enable_gpu_dense=*/false);
    brain->setBatchableEnabled(batchable);
    return brain;
}

std::vector<float> randomInputs(std::uint32_t seed, std::size_t batch_size) {
    std::mt19937 rng(seed);
    std::normal_distribution<float> dist(0.0f, 1.0f);
    std::vector<float> out(batch_size * kInputDim, 0.0f);
    for (auto& v : out) v = dist(rng);
    return out;
}

}  // namespace

TEST(ProtagonistBatchedDenseRunnerTest, AsBatchableNullWhenDisabled) {
    auto brain = makeBrain(/*seed=*/42, /*batchable=*/false);
    EXPECT_EQ(brain->asBatchable(), nullptr);
}

TEST(ProtagonistBatchedDenseRunnerTest, AsBatchableNonNullWhenEnabled) {
    auto brain = makeBrain(/*seed=*/42, /*batchable=*/true);
    EXPECT_NE(brain->asBatchable(), nullptr);
}

TEST(ProtagonistBatchedDenseRunnerTest, CpuBatchedMatchesPerAgentForward) {
    // Set A: per-agent forward
    std::vector<std::unique_ptr<ProtagonistBrain>> brains_a;
    std::vector<std::unique_ptr<ProtagonistBrain>> brains_b;
    brains_a.reserve(kBatchSize);
    brains_b.reserve(kBatchSize);
    for (std::size_t i = 0; i < kBatchSize; ++i) {
        const auto seed = static_cast<std::uint32_t>(101 + i * 7);
        brains_a.push_back(makeBrain(seed, /*batchable=*/false));
        brains_b.push_back(makeBrain(seed, /*batchable=*/true));
    }

    const auto inputs = randomInputs(/*seed=*/2026, kBatchSize);

    // Path A: brain.forward()
    std::vector<std::vector<float>> outputs_a(kBatchSize);
    for (std::size_t i = 0; i < kBatchSize; ++i) {
        const std::span<const float> in_view(inputs.data() + i * kInputDim, kInputDim);
        const auto out = brains_a[i]->forward(in_view, kDt);
        outputs_a[i].assign(out.begin(), out.end());
    }

    // Path B: prepareInputs -> runner -> finalizeOutputs
    for (std::size_t i = 0; i < kBatchSize; ++i) {
        const std::span<const float> in_view(inputs.data() + i * kInputDim, kInputDim);
        brains_b[i]->prepareInputs(in_view, kDt);
    }

    // Build a dummy hook input: AgentLayer batches Agent*, but we don't have
    // Agents here. The runner exposes operator() for Agent*; we want to call
    // it directly on the IBatchableBrain* list. Reuse the same logic by
    // constructing a "fake" runner test that marshals via denseSlot manually.
    // But that's exactly what runner.operator() does given a batched_agents list,
    // and that list is built from agent->brain().asBatchable() -- so the test
    // would need real Agents. Workaround: replicate the marshalling here using
    // the public CPU forward, since runner is a thin wrapper.
    {
        std::vector<float> buf_inputs(kBatchSize * kInputDim + kBatchSize * kReadHeads * kMemoryCells, 0.0f);
        // total_input_dim = inputDim + memory_cells * read_heads
        const std::size_t total_in_dim = kInputDim + kMemoryCells * kReadHeads;
        std::vector<float> in(kBatchSize * total_in_dim, 0.0f);
        std::vector<float> w_ih(kBatchSize * total_in_dim * kHiddenDim, 0.0f);
        std::vector<float> b_h(kBatchSize * kHiddenDim, 0.0f);
        std::vector<float> w_ha(kBatchSize * kHiddenDim * kActionDim, 0.0f);
        std::vector<float> b_a(kBatchSize * kActionDim, 0.0f);
        const std::size_t iface_dim = brains_b[0]->denseSlot().interface_dim;
        std::vector<float> w_hi(kBatchSize * kHiddenDim * iface_dim, 0.0f);
        std::vector<float> b_i(kBatchSize * iface_dim, 0.0f);
        std::vector<float> h_addend(kBatchSize * kHiddenDim, 0.0f);
        std::vector<float> hidden_alphas(kBatchSize, 0.0f);
        std::vector<float> action_alphas(kBatchSize, 0.0f);
        std::vector<float> hidden_io(kBatchSize * kHiddenDim, 0.0f);
        std::vector<float> action_io(kBatchSize * kActionDim, 0.0f);
        std::vector<float> iface_out(kBatchSize * iface_dim, 0.0f);

        for (std::size_t a = 0; a < kBatchSize; ++a) {
            const auto slot = brains_b[a]->denseSlot();
            ASSERT_EQ(slot.total_input_dim, total_in_dim);
            ASSERT_EQ(slot.hidden_dim, kHiddenDim);
            ASSERT_EQ(slot.action_dim, kActionDim);
            ASSERT_EQ(slot.interface_dim, iface_dim);
            std::copy(slot.full_input.begin(), slot.full_input.end(),
                      in.begin() + a * total_in_dim);
            std::copy(slot.input_hidden_weights.begin(), slot.input_hidden_weights.end(),
                      w_ih.begin() + a * total_in_dim * kHiddenDim);
            std::copy(slot.hidden_bias.begin(), slot.hidden_bias.end(),
                      b_h.begin() + a * kHiddenDim);
            std::copy(slot.hidden_action_weights.begin(), slot.hidden_action_weights.end(),
                      w_ha.begin() + a * kHiddenDim * kActionDim);
            std::copy(slot.action_bias.begin(), slot.action_bias.end(),
                      b_a.begin() + a * kActionDim);
            std::copy(slot.hidden_interface_weights.begin(), slot.hidden_interface_weights.end(),
                      w_hi.begin() + a * kHiddenDim * iface_dim);
            std::copy(slot.interface_bias.begin(), slot.interface_bias.end(),
                      b_i.begin() + a * iface_dim);
            if (!slot.hidden_target_addend.empty()) {
                std::copy(slot.hidden_target_addend.begin(), slot.hidden_target_addend.end(),
                          h_addend.begin() + a * kHiddenDim);
            }
            hidden_alphas[a] = slot.hidden_alpha;
            action_alphas[a] = slot.action_alpha;
            std::copy(slot.hidden_io.begin(), slot.hidden_io.end(),
                      hidden_io.begin() + a * kHiddenDim);
            std::copy(slot.action_io.begin(), slot.action_io.end(),
                      action_io.begin() + a * kActionDim);
        }

        neuro::routes::protagonist::BatchedDenseGpu::forwardCpu(
            kBatchSize, total_in_dim, kHiddenDim, kActionDim, iface_dim,
            in, w_ih, b_h, w_ha, b_a, w_hi, b_i,
            h_addend,
            hidden_alphas, action_alphas,
            hidden_io, action_io, iface_out);

        for (std::size_t a = 0; a < kBatchSize; ++a) {
            const auto slot = brains_b[a]->denseSlot();
            std::copy(hidden_io.begin() + a * kHiddenDim,
                      hidden_io.begin() + (a + 1) * kHiddenDim,
                      slot.hidden_io.begin());
            std::copy(action_io.begin() + a * kActionDim,
                      action_io.begin() + (a + 1) * kActionDim,
                      slot.action_io.begin());
            std::copy(iface_out.begin() + a * iface_dim,
                      iface_out.begin() + (a + 1) * iface_dim,
                      slot.interface_out.begin());
        }
    }

    // Now finalize and compare per-element.
    for (std::size_t i = 0; i < kBatchSize; ++i) {
        const auto out_span = brains_b[i]->finalizeOutputs(kDt);
        std::vector<float> out_b(out_span.begin(), out_span.end());

        ASSERT_EQ(out_b.size(), outputs_a[i].size());
        for (std::size_t k = 0; k < out_b.size(); ++k) {
            EXPECT_NEAR(out_b[k], outputs_a[i][k], kEpsilon)
                << "agent " << i << " action[" << k << "]";
        }
    }
}

// Multi-tick determinism: run K ticks so working-memory accumulates and the
// 0.15 addend becomes non-zero (tick 1 has wm.summary()==0, so the single-tick
// test above never exercises the addend). For batched to be safe to enable in
// the deterministic A/B eval, the batched path must stay BIT-EXACT to the
// per-agent forward() across many ticks -- not merely within 1e-5, because the
// 600-tick chaotic sim amplifies any ULP drift into divergent fitness.
TEST(ProtagonistBatchedDenseRunnerTest, MultiTickBitExactVsPerAgentForward) {
    std::vector<std::unique_ptr<ProtagonistBrain>> brains_a;
    std::vector<std::unique_ptr<ProtagonistBrain>> brains_b;
    brains_a.reserve(kBatchSize);
    brains_b.reserve(kBatchSize);
    for (std::size_t i = 0; i < kBatchSize; ++i) {
        const auto seed = static_cast<std::uint32_t>(101 + i * 7);
        brains_a.push_back(makeBrain(seed, /*batchable=*/false));
        brains_b.push_back(makeBrain(seed, /*batchable=*/true));
    }

    const std::size_t total_in_dim = kInputDim + kMemoryCells * kReadHeads;
    const std::size_t iface_dim = brains_b[0]->denseSlot().interface_dim;

    constexpr std::size_t kTicks = 30;
    double worst = 0.0;
    std::size_t worst_tick = 0;
    std::size_t first_div_tick = 0;
    bool diverged = false;

    for (std::size_t t = 0; t < kTicks; ++t) {
        // Same input for both sets this tick; vary across ticks so working
        // memory (and hence the 0.15 addend) evolves.
        const auto inputs = randomInputs(/*seed=*/2026 + static_cast<std::uint32_t>(t), kBatchSize);

        // Path A: per-agent forward()
        std::vector<std::vector<float>> outputs_a(kBatchSize);
        for (std::size_t i = 0; i < kBatchSize; ++i) {
            const std::span<const float> in_view(inputs.data() + i * kInputDim, kInputDim);
            const auto out = brains_a[i]->forward(in_view, kDt);
            outputs_a[i].assign(out.begin(), out.end());
        }

        // Path B: prepareInputs -> batched forwardCpu -> finalizeOutputs
        for (std::size_t i = 0; i < kBatchSize; ++i) {
            const std::span<const float> in_view(inputs.data() + i * kInputDim, kInputDim);
            brains_b[i]->prepareInputs(in_view, kDt);
        }
        {
            std::vector<float> in(kBatchSize * total_in_dim, 0.0f);
            std::vector<float> w_ih(kBatchSize * total_in_dim * kHiddenDim, 0.0f);
            std::vector<float> b_h(kBatchSize * kHiddenDim, 0.0f);
            std::vector<float> w_ha(kBatchSize * kHiddenDim * kActionDim, 0.0f);
            std::vector<float> b_a(kBatchSize * kActionDim, 0.0f);
            std::vector<float> w_hi(kBatchSize * kHiddenDim * iface_dim, 0.0f);
            std::vector<float> b_i(kBatchSize * iface_dim, 0.0f);
            std::vector<float> h_addend(kBatchSize * kHiddenDim, 0.0f);
            std::vector<float> hidden_alphas(kBatchSize, 0.0f);
            std::vector<float> action_alphas(kBatchSize, 0.0f);
            std::vector<float> hidden_io(kBatchSize * kHiddenDim, 0.0f);
            std::vector<float> action_io(kBatchSize * kActionDim, 0.0f);
            std::vector<float> iface_out(kBatchSize * iface_dim, 0.0f);

            for (std::size_t a = 0; a < kBatchSize; ++a) {
                const auto slot = brains_b[a]->denseSlot();
                std::copy(slot.full_input.begin(), slot.full_input.end(), in.begin() + a * total_in_dim);
                std::copy(slot.input_hidden_weights.begin(), slot.input_hidden_weights.end(),
                          w_ih.begin() + a * total_in_dim * kHiddenDim);
                std::copy(slot.hidden_bias.begin(), slot.hidden_bias.end(), b_h.begin() + a * kHiddenDim);
                std::copy(slot.hidden_action_weights.begin(), slot.hidden_action_weights.end(),
                          w_ha.begin() + a * kHiddenDim * kActionDim);
                std::copy(slot.action_bias.begin(), slot.action_bias.end(), b_a.begin() + a * kActionDim);
                std::copy(slot.hidden_interface_weights.begin(), slot.hidden_interface_weights.end(),
                          w_hi.begin() + a * kHiddenDim * iface_dim);
                std::copy(slot.interface_bias.begin(), slot.interface_bias.end(), b_i.begin() + a * iface_dim);
                if (!slot.hidden_target_addend.empty()) {
                    std::copy(slot.hidden_target_addend.begin(), slot.hidden_target_addend.end(),
                              h_addend.begin() + a * kHiddenDim);
                }
                hidden_alphas[a] = slot.hidden_alpha;
                action_alphas[a] = slot.action_alpha;
                // Seed batched IO with the brain's current (pre-step) dense state,
                // exactly as the real runner does via the mutable spans.
                std::copy(slot.hidden_io.begin(), slot.hidden_io.end(), hidden_io.begin() + a * kHiddenDim);
                std::copy(slot.action_io.begin(), slot.action_io.end(), action_io.begin() + a * kActionDim);
            }

            neuro::routes::protagonist::BatchedDenseGpu::forwardCpu(
                kBatchSize, total_in_dim, kHiddenDim, kActionDim, iface_dim,
                in, w_ih, b_h, w_ha, b_a, w_hi, b_i,
                h_addend, hidden_alphas, action_alphas,
                hidden_io, action_io, iface_out);

            for (std::size_t a = 0; a < kBatchSize; ++a) {
                const auto slot = brains_b[a]->denseSlot();
                std::copy(hidden_io.begin() + a * kHiddenDim, hidden_io.begin() + (a + 1) * kHiddenDim,
                          slot.hidden_io.begin());
                std::copy(action_io.begin() + a * kActionDim, action_io.begin() + (a + 1) * kActionDim,
                          slot.action_io.begin());
                std::copy(iface_out.begin() + a * iface_dim, iface_out.begin() + (a + 1) * iface_dim,
                          slot.interface_out.begin());
            }
        }

        for (std::size_t i = 0; i < kBatchSize; ++i) {
            const auto out_span = brains_b[i]->finalizeOutputs(kDt);
            ASSERT_EQ(out_span.size(), outputs_a[i].size());
            for (std::size_t k = 0; k < out_span.size(); ++k) {
                const double d = std::fabs(static_cast<double>(out_span[k]) -
                                           static_cast<double>(outputs_a[i][k]));
                if (d > worst) { worst = d; worst_tick = t; }
                if (d != 0.0 && !diverged) { diverged = true; first_div_tick = t; }
            }
        }
    }

    std::cerr << "[MultiTick] worst abs diff = " << worst
              << " at tick " << worst_tick
              << "; first non-zero diff at tick "
              << (diverged ? static_cast<long long>(first_div_tick) : -1LL)
              << " over " << kTicks << " ticks\n";

    // Hard gate: batched must be bit-exact to per-agent forward over many ticks.
    EXPECT_EQ(worst, 0.0) << "batched path is NOT bit-exact to per-agent forward; "
                          << "worst abs diff " << worst << " at tick " << worst_tick;
}


TEST(ProtagonistBatchedDenseRunnerTest, CfcCpuBatchedMatchesPerAgentForward) {
    using neuro::routes::protagonist::ProtagonistBrainArchitecture;
    constexpr std::size_t cfc_hidden_dim = 16;
    constexpr std::size_t backbone_dim = 8;
    constexpr std::size_t batch_size = 4;

    std::mt19937 rng(77);
    auto base = ProtagonistGenome::random(neuro::GenomeId{900}, kInputDim, cfc_hidden_dim,
                                          kMemoryCells, kMemorySlots, kReadHeads, kActionDim,
                                          rng, ProtagonistBrainArchitecture::BottleneckCfc,
                                          backbone_dim);

    std::vector<std::unique_ptr<ProtagonistBrain>> serial;
    std::vector<std::unique_ptr<ProtagonistBrain>> batched;
    for (std::size_t i = 0; i < batch_size; ++i) {
        auto copy = std::make_unique<ProtagonistGenome>(*base);
        copy->setId(neuro::GenomeId{static_cast<std::uint32_t>(900 + i)});
        copy->cfcBackboneWeights()[0] += static_cast<float>(i) * 1.0e-3f;
        serial.push_back(std::make_unique<ProtagonistBrain>(*copy, false));
        batched.push_back(std::make_unique<ProtagonistBrain>(*copy, false));
    }

    constexpr std::size_t ticks = 8;
    for (std::size_t tick = 0; tick < ticks; ++tick) {
        const auto inputs = randomInputs(static_cast<std::uint32_t>(4000 + tick), batch_size);
        std::vector<std::vector<float>> expected(batch_size);
        for (std::size_t i = 0; i < batch_size; ++i) {
            const std::span<const float> input(inputs.data() + i * kInputDim, kInputDim);
            const auto output = serial[i]->forward(input, kDt);
            expected[i].assign(output.begin(), output.end());
        }

        for (std::size_t i = 0; i < batch_size; ++i) {
            const std::span<const float> input(inputs.data() + i * kInputDim, kInputDim);
            batched[i]->prepareInputs(input, kDt);
        }

        const std::size_t input_dim = kInputDim;
        const std::size_t hidden_dim = cfc_hidden_dim;
        const std::size_t action_dim = kActionDim;
        const std::size_t gate_width = 4 * hidden_dim;
        std::vector<float> input_batch(batch_size * input_dim, 0.0f);
        std::vector<float> backbone_weights(batch_size * (input_dim + hidden_dim) * backbone_dim, 0.0f);
        std::vector<float> backbone_bias(batch_size * backbone_dim, 0.0f);
        std::vector<float> gate_weights(batch_size * backbone_dim * gate_width, 0.0f);
        std::vector<float> gate_bias(batch_size * gate_width, 0.0f);
        std::vector<float> action_weights(batch_size * hidden_dim * action_dim, 0.0f);
        std::vector<float> action_bias(batch_size * action_dim, 0.0f);
        std::vector<float> action_alphas(batch_size, 0.0f);
        std::vector<float> hidden_io(batch_size * hidden_dim, 0.0f);
        std::vector<float> action_io(batch_size * action_dim, 0.0f);

        for (std::size_t a = 0; a < batch_size; ++a) {
            const auto slot = batched[a]->cfcSlot();
            std::copy(slot.input.begin(), slot.input.end(), input_batch.begin() + a * input_dim);
            std::copy(slot.backbone_weights.begin(), slot.backbone_weights.end(),
                      backbone_weights.begin() + a * (input_dim + hidden_dim) * backbone_dim);
            std::copy(slot.backbone_bias.begin(), slot.backbone_bias.end(),
                      backbone_bias.begin() + a * backbone_dim);
            std::copy(slot.gate_weights.begin(), slot.gate_weights.end(),
                      gate_weights.begin() + a * backbone_dim * gate_width);
            std::copy(slot.gate_bias.begin(), slot.gate_bias.end(),
                      gate_bias.begin() + a * gate_width);
            std::copy(slot.action_weights.begin(), slot.action_weights.end(),
                      action_weights.begin() + a * hidden_dim * action_dim);
            std::copy(slot.action_bias.begin(), slot.action_bias.end(),
                      action_bias.begin() + a * action_dim);
            std::copy(slot.hidden_io.begin(), slot.hidden_io.end(),
                      hidden_io.begin() + a * hidden_dim);
            std::copy(slot.action_io.begin(), slot.action_io.end(),
                      action_io.begin() + a * action_dim);
            action_alphas[a] = slot.action_alpha;
        }

        neuro::routes::protagonist::BatchedCfcGpu::forwardCpu(
            batch_size, input_dim, hidden_dim, backbone_dim, action_dim, kDt,
            input_batch, backbone_weights, backbone_bias, gate_weights, gate_bias,
            action_weights, action_bias, action_alphas, hidden_io, action_io);

        for (std::size_t a = 0; a < batch_size; ++a) {
            const auto slot = batched[a]->cfcSlot();
            std::copy(hidden_io.begin() + a * hidden_dim,
                      hidden_io.begin() + (a + 1) * hidden_dim,
                      slot.hidden_io.begin());
            std::copy(action_io.begin() + a * action_dim,
                      action_io.begin() + (a + 1) * action_dim,
                      slot.action_io.begin());
            const auto output = batched[a]->finalizeOutputs(kDt);
            ASSERT_EQ(output.size(), expected[a].size());
            for (std::size_t k = 0; k < output.size(); ++k) {
                EXPECT_NEAR(output[k], expected[a][k], 1.0e-6f)
                    << "tick " << tick << " agent " << a << " action " << k;
            }
        }
    }
}

TEST(ProtagonistBatchedDenseRunnerTest, CfcActionFeedbackInjectsPreviousActionIntoTrailingInputs) {
    using neuro::routes::protagonist::ProtagonistBrainArchitecture;
    constexpr std::size_t input_dim = 6;
    constexpr std::size_t hidden_dim = 4;
    constexpr std::size_t backbone_dim = 2;
    constexpr std::size_t action_dim = 3;

    std::mt19937 rng(913);
    auto genome = ProtagonistGenome::random(neuro::GenomeId{1200}, input_dim, hidden_dim,
                                            1, 2, 1, action_dim,
                                            rng, ProtagonistBrainArchitecture::BottleneckCfc,
                                            backbone_dim);
    std::fill(genome->cfcActionWeights().begin(), genome->cfcActionWeights().end(), 0.0f);
    std::fill(genome->cfcActionBias().begin(), genome->cfcActionBias().end(), 0.0f);
    genome->cfcActionBias()[0] = 1.0f;

    ProtagonistBrain feedback_brain(*genome, false, true);
    ProtagonistBrain ablated_brain(*genome, false, true, true);
    ProtagonistBrain plain_brain(*genome, false, false);
    const std::vector<float> inputs(input_dim, 0.0f);

    const auto first_output = feedback_brain.forward(inputs, kDt);
    (void)plain_brain.forward(inputs, kDt);
    (void)ablated_brain.forward(inputs, kDt);

    feedback_brain.prepareInputs(inputs, kDt);
    ablated_brain.prepareInputs(inputs, kDt);
    plain_brain.prepareInputs(inputs, kDt);
    const auto feedback_slot = feedback_brain.cfcSlot();
    const auto ablated_slot = ablated_brain.cfcSlot();
    const auto plain_slot = plain_brain.cfcSlot();
    const std::size_t offset = input_dim - action_dim;

    EXPECT_NEAR(feedback_slot.input[offset], first_output[0], 1.0e-6f);
    EXPECT_NEAR(feedback_slot.input[offset + 1], first_output[1], 1.0e-6f);
    EXPECT_NEAR(feedback_slot.input[offset + 2], first_output[2], 1.0e-6f);
    EXPECT_NEAR(ablated_slot.input[offset], 0.0f, 1.0e-6f);
    EXPECT_NEAR(ablated_slot.input[offset + 1], 0.0f, 1.0e-6f);
    EXPECT_NEAR(ablated_slot.input[offset + 2], 0.0f, 1.0e-6f);
    EXPECT_NEAR(plain_slot.input[offset], 0.0f, 1.0e-6f);
    EXPECT_NEAR(plain_slot.input[offset + 1], 0.0f, 1.0e-6f);
    EXPECT_NEAR(plain_slot.input[offset + 2], 0.0f, 1.0e-6f);
}

TEST(ProtagonistBatchedDenseRunnerTest, CfcGpuMatchesCpuReferenceWhenAvailable) {
    neuro::routes::protagonist::BatchedCfcGpu gpu;
    if (!gpu.ready()) {
        GTEST_SKIP() << "CUDA CfC device path unavailable";
    }

    constexpr std::size_t batch_size = 3;
    constexpr std::size_t input_dim = 12;
    constexpr std::size_t hidden_dim = 16;
    constexpr std::size_t backbone_dim = 8;
    constexpr std::size_t action_dim = 7;
    constexpr std::size_t gate_width = 4 * hidden_dim;
    std::mt19937 rng(991);
    std::normal_distribution<float> dist(0.0f, 0.25f);
    const auto random_vector = [&](std::size_t size) {
        std::vector<float> out(size);
        for (auto& value : out) value = dist(rng);
        return out;
    };

    const auto inputs = random_vector(batch_size * input_dim);
    const auto backbone_weights = random_vector(batch_size * (input_dim + hidden_dim) * backbone_dim);
    const auto backbone_bias = random_vector(batch_size * backbone_dim);
    const auto gate_weights = random_vector(batch_size * backbone_dim * gate_width);
    const auto gate_bias = random_vector(batch_size * gate_width);
    const auto action_weights = random_vector(batch_size * hidden_dim * action_dim);
    const auto action_bias = random_vector(batch_size * action_dim);
    const auto action_alphas = random_vector(batch_size);

    std::vector<float> hidden_cpu(batch_size * hidden_dim, 0.0f);
    std::vector<float> action_cpu(batch_size * action_dim, 0.0f);
    std::vector<float> hidden_gpu = hidden_cpu;
    std::vector<float> action_gpu = action_cpu;

    ASSERT_TRUE(gpu.uploadCohort(batch_size, input_dim, hidden_dim, backbone_dim, action_dim,
                                 backbone_weights, backbone_bias, gate_weights, gate_bias,
                                 action_weights, action_bias));

    const auto run_tick = [&] {
        neuro::routes::protagonist::BatchedCfcGpu::forwardCpu(
            batch_size, input_dim, hidden_dim, backbone_dim, action_dim, kDt,
            inputs, backbone_weights, backbone_bias, gate_weights, gate_bias,
            action_weights, action_bias, action_alphas, hidden_cpu, action_cpu);
        ASSERT_TRUE(gpu.forwardResident(batch_size, input_dim, hidden_dim, backbone_dim, action_dim,
                                        kDt, inputs, action_alphas, hidden_gpu, action_gpu));
    };
    const auto expect_matching_state = [&] {
        for (std::size_t i = 0; i < hidden_cpu.size(); ++i) {
            EXPECT_NEAR(hidden_gpu[i], hidden_cpu[i], 5.0e-5f) << "hidden " << i;
        }
        for (std::size_t i = 0; i < action_cpu.size(); ++i) {
            EXPECT_NEAR(action_gpu[i], action_cpu[i], 5.0e-5f) << "action " << i;
        }
    };

    for (int tick = 0; tick < 3; ++tick) run_tick();
    expect_matching_state();

    std::fill(hidden_cpu.begin(), hidden_cpu.end(), 0.0f);
    std::fill(action_cpu.begin(), action_cpu.end(), 0.0f);
    std::fill(hidden_gpu.begin(), hidden_gpu.end(), 0.0f);
    std::fill(action_gpu.begin(), action_gpu.end(), 0.0f);
    for (int tick = 0; tick < 2; ++tick) run_tick();
    expect_matching_state();
}
