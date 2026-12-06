#include "brain/ProtagonistGenome.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <random>

namespace neuro::routes::protagonist {

namespace {

constexpr std::uint32_t kProtagonistGenomeMagic = 0x50474E4D;  // 'PGNM'
// v3 appends the per-genome self-adaptive mutation sigma after the weight
// buffers. v1/v2 files are still accepted (sigma defaults to 0.1f on load).
constexpr std::uint32_t kProtagonistGenomeVersion = 5;

void writeBuffer(std::ofstream& stream, const std::vector<float>& buffer) {
    const std::uint64_t count = buffer.size();
    stream.write(reinterpret_cast<const char*>(&count), sizeof(count));
    if (count > 0) {
        stream.write(reinterpret_cast<const char*>(buffer.data()), static_cast<std::streamsize>(count * sizeof(float)));
    }
}

bool readBuffer(std::ifstream& stream, std::vector<float>& buffer) {
    std::uint64_t count = 0;
    stream.read(reinterpret_cast<char*>(&count), sizeof(count));
    if (!stream) {
        return false;
    }
    if (count != buffer.size()) {
        return false;
    }
    if (count > 0) {
        stream.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(count * sizeof(float)));
    }
    return static_cast<bool>(stream);
}

}  // namespace

namespace {

void fillRandom(std::vector<float>& data, std::mt19937& rng, float scale = 0.35f) {
    std::normal_distribution<float> dist(0.0f, scale);
    for (float& value : data) {
        value = dist(rng);
    }
}

}  // namespace

ProtagonistGenome::ProtagonistGenome(GenomeId id,
                                     std::size_t input_dim,
                                     std::size_t hidden_dim,
                                     std::size_t memory_cells,
                                     std::size_t memory_slots,
                                     std::size_t read_heads,
                                     std::size_t action_dim,
                                     ProtagonistBrainArchitecture architecture,
                                     std::size_t cfc_backbone_dim,
                                     std::size_t neuromod_dim)
    : id_(id),
      input_dim_(input_dim),
      hidden_dim_(hidden_dim),
      memory_cells_(memory_cells),
      memory_slots_(memory_slots),
      read_heads_(read_heads),
      action_dim_(action_dim),
      architecture_(architecture),
      cfc_backbone_dim_(cfc_backbone_dim),
      neuromod_dim_(neuromod_dim) {
    if (architecture_ == ProtagonistBrainArchitecture::BottleneckCfc) {
        if (cfc_backbone_dim_ == 0) {
            throw std::invalid_argument("BottleneckCfc genome requires cfc_backbone_dim > 0");
        }
        cfc_backbone_weights_.assign((input_dim_ + hidden_dim_) * cfc_backbone_dim_, 0.0f);
        cfc_backbone_bias_.assign(cfc_backbone_dim_, 0.0f);
        cfc_gate_weights_.assign(cfc_backbone_dim_ * 4 * hidden_dim_, 0.0f);
        cfc_gate_bias_.assign(4 * hidden_dim_, 0.0f);
        cfc_action_weights_.assign(hidden_dim_ * action_dim_, 0.0f);
        cfc_action_bias_.assign(action_dim_, 0.0f);
        return;
    }
    if (architecture_ == ProtagonistBrainArchitecture::NeuromodulatedRecurrent) {
        if (neuromod_dim_ == 0) {
            throw std::invalid_argument("NeuromodulatedRecurrent genome requires neuromod_dim > 0");
        }
        nrm_recurrent_weights_.assign((input_dim_ + hidden_dim_) * hidden_dim_, 0.0f);
        nrm_recurrent_bias_.assign(hidden_dim_, 0.0f);
        nrm_modulator_weights_.assign((input_dim_ + hidden_dim_) * neuromod_dim_, 0.0f);
        nrm_modulator_bias_.assign(neuromod_dim_, 0.0f);
        nrm_gain_weights_.assign(hidden_dim_ * neuromod_dim_, 0.0f);
        nrm_tau_weights_.assign(hidden_dim_ * neuromod_dim_, 0.0f);
        nrm_tau_bias_.assign(hidden_dim_, 0.0f);
        nrm_action_weights_.assign(hidden_dim_ * action_dim_, 0.0f);
        nrm_action_bias_.assign(action_dim_, 0.0f);
        return;
    }

    input_hidden_weights_.assign((input_dim_ + memory_cells_ * read_heads_) * hidden_dim_, 0.0f);
    hidden_bias_.assign(hidden_dim_, 0.0f);
    hidden_action_weights_.assign(hidden_dim_ * action_dim_, 0.0f);
    action_bias_.assign(action_dim_, 0.0f);
    hidden_interface_weights_.assign(hidden_dim_ * interfaceDim(), 0.0f);
    interface_bias_.assign(interfaceDim(), 0.0f);
}

GenomeId ProtagonistGenome::id() const {
    return id_;
}

std::unique_ptr<IGenome> ProtagonistGenome::clone() const {
    return std::make_unique<ProtagonistGenome>(*this);
}

std::size_t ProtagonistGenome::complexity() const {
    return parameterCount();
}

void ProtagonistGenome::setId(GenomeId id) {
    id_ = id;
}

void ProtagonistGenome::setMutationSigma(float sigma) {
    // Guard against NaN/inf and non-positive sigma; the evolution layer clamps
    // to the configured [sigma_min, sigma_max] band, this is just a floor so a
    // corrupt/zero value can never freeze mutation entirely.
    if (!(sigma > 0.0f)) {
        sigma = 1.0e-4f;
    }
    mutation_sigma_ = sigma;
}

std::size_t ProtagonistGenome::parameterCount() const {
    if (architecture_ == ProtagonistBrainArchitecture::NeuromodulatedRecurrent) {
        return nrm_recurrent_weights_.size()
             + nrm_recurrent_bias_.size()
             + nrm_modulator_weights_.size()
             + nrm_modulator_bias_.size()
             + nrm_gain_weights_.size()
             + nrm_tau_weights_.size()
             + nrm_tau_bias_.size()
             + nrm_action_weights_.size()
             + nrm_action_bias_.size();
    }
    if (architecture_ == ProtagonistBrainArchitecture::BottleneckCfc) {
        return cfc_backbone_weights_.size()
             + cfc_backbone_bias_.size()
             + cfc_gate_weights_.size()
             + cfc_gate_bias_.size()
             + cfc_action_weights_.size()
             + cfc_action_bias_.size();
    }
    return input_hidden_weights_.size()
         + hidden_bias_.size()
         + hidden_action_weights_.size()
         + action_bias_.size()
         + hidden_interface_weights_.size()
         + interface_bias_.size();
}

std::unique_ptr<ProtagonistGenome> ProtagonistGenome::random(GenomeId id,
                                                             std::size_t input_dim,
                                                             std::size_t hidden_dim,
                                                             std::size_t memory_cells,
                                                             std::size_t memory_slots,
                                                             std::size_t read_heads,
                                                             std::size_t action_dim,
                                                             std::mt19937& rng,
                                                             ProtagonistBrainArchitecture architecture,
                                                             std::size_t cfc_backbone_dim,
                                                             std::size_t neuromod_dim) {
    auto genome = std::make_unique<ProtagonistGenome>(id, input_dim, hidden_dim, memory_cells, memory_slots, read_heads, action_dim, architecture, cfc_backbone_dim, neuromod_dim);
    fillRandom(genome->input_hidden_weights_, rng);
    fillRandom(genome->hidden_bias_, rng);
    fillRandom(genome->hidden_action_weights_, rng);
    fillRandom(genome->action_bias_, rng);
    fillRandom(genome->hidden_interface_weights_, rng);
    fillRandom(genome->interface_bias_, rng);
    if (architecture == ProtagonistBrainArchitecture::BottleneckCfc) {
        // Match the benchmarked CfC prototype scale: fan-in-scaled weights and
        // zero biases. The legacy dense path keeps its historical 0.35 init.
        fillRandom(genome->cfc_backbone_weights_, rng, 1.0f / std::sqrt(static_cast<float>(input_dim + hidden_dim)));
        fillRandom(genome->cfc_gate_weights_, rng, 1.0f / std::sqrt(static_cast<float>(cfc_backbone_dim)));
        fillRandom(genome->cfc_action_weights_, rng, 1.0f / std::sqrt(static_cast<float>(hidden_dim)));
    }
    if (architecture == ProtagonistBrainArchitecture::NeuromodulatedRecurrent) {
        const float recurrent_scale = 1.0f / std::sqrt(static_cast<float>(input_dim + hidden_dim));
        const float mod_scale = 0.5f / std::sqrt(static_cast<float>(neuromod_dim));
        fillRandom(genome->nrm_recurrent_weights_, rng, recurrent_scale);
        fillRandom(genome->nrm_modulator_weights_, rng, recurrent_scale);
        fillRandom(genome->nrm_gain_weights_, rng, mod_scale);
        fillRandom(genome->nrm_tau_weights_, rng, mod_scale);
        fillRandom(genome->nrm_action_weights_, rng, 1.0f / std::sqrt(static_cast<float>(hidden_dim)));
    }
    return genome;
}

bool ProtagonistGenome::extendActionDim(std::size_t new_action_dim) {
    if (new_action_dim <= action_dim_) {
        return false;
    }
    const std::size_t old_action_dim = action_dim_;
    // hidden_action_weights_ is hidden-major: element [h * action_dim + a].
    // Growing action_dim changes the per-hidden-row stride, so re-stride into
    // a fresh buffer and leave the new action columns at 0.
    auto& weights = architecture_ == ProtagonistBrainArchitecture::BottleneckCfc
        ? cfc_action_weights_
        : architecture_ == ProtagonistBrainArchitecture::NeuromodulatedRecurrent
            ? nrm_action_weights_
            : hidden_action_weights_;
    auto& bias = architecture_ == ProtagonistBrainArchitecture::BottleneckCfc
        ? cfc_action_bias_
        : architecture_ == ProtagonistBrainArchitecture::NeuromodulatedRecurrent
            ? nrm_action_bias_
            : action_bias_;
    std::vector<float> grown(hidden_dim_ * new_action_dim, 0.0f);
    for (std::size_t h = 0; h < hidden_dim_; ++h) {
        for (std::size_t a = 0; a < old_action_dim; ++a) {
            grown[h * new_action_dim + a] = weights[h * old_action_dim + a];
        }
    }
    weights = std::move(grown);
    bias.resize(new_action_dim, 0.0f);
    action_dim_ = new_action_dim;
    return true;
}

void ProtagonistGenome::zeroInputChannelWeights(std::size_t begin, std::size_t count) {
    if (architecture_ == ProtagonistBrainArchitecture::BottleneckCfc) {
        // CfC backbone weights are [input+hidden]-major with backbone_dim columns.
        const std::size_t end = std::min(begin + count, input_dim_);
        for (std::size_t i = begin; i < end; ++i) {
            std::fill(cfc_backbone_weights_.begin() + static_cast<std::ptrdiff_t>(i * cfc_backbone_dim_),
                      cfc_backbone_weights_.begin() + static_cast<std::ptrdiff_t>((i + 1) * cfc_backbone_dim_),
                      0.0f);
        }
        return;
    }

    if (architecture_ == ProtagonistBrainArchitecture::NeuromodulatedRecurrent) {
        const std::size_t end = std::min(begin + count, input_dim_);
        for (std::size_t i = begin; i < end; ++i) {
            std::fill(nrm_recurrent_weights_.begin() + static_cast<std::ptrdiff_t>(i * hidden_dim_),
                      nrm_recurrent_weights_.begin() + static_cast<std::ptrdiff_t>((i + 1) * hidden_dim_),
                      0.0f);
        }
        return;
    }

    // input_hidden_weights_ is aug-input-major: channel i occupies
    // [i * hidden_dim_, (i + 1) * hidden_dim_). External perception channels
    // are the first input_dim_ rows (memory-read rows follow).
    const std::size_t aug_rows = input_dim_ + memory_cells_ * read_heads_;
    const std::size_t end = std::min(begin + count, aug_rows);
    for (std::size_t i = begin; i < end; ++i) {
        std::fill(input_hidden_weights_.begin() + static_cast<std::ptrdiff_t>(i * hidden_dim_),
                  input_hidden_weights_.begin() + static_cast<std::ptrdiff_t>((i + 1) * hidden_dim_),
                  0.0f);
    }
}

bool ProtagonistGenome::saveToFile(const std::filesystem::path& path) const {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream stream(path, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!stream) {
        return false;
    }

    const std::uint32_t version = architecture_ == ProtagonistBrainArchitecture::NeuromodulatedRecurrent
        ? 5u
        : architecture_ == ProtagonistBrainArchitecture::BottleneckCfc
            ? 4u
            : 3u;
    stream.write(reinterpret_cast<const char*>(&kProtagonistGenomeMagic), sizeof(kProtagonistGenomeMagic));
    stream.write(reinterpret_cast<const char*>(&version), sizeof(version));

    const std::uint64_t input_dim = input_dim_;
    const std::uint64_t hidden_dim = hidden_dim_;
    const std::uint64_t memory_cells = memory_cells_;
    const std::uint64_t memory_slots = memory_slots_;
    const std::uint64_t read_heads = read_heads_;
    const std::uint64_t action_dim = action_dim_;
    const std::uint64_t genome_id = id_.value;
    stream.write(reinterpret_cast<const char*>(&genome_id), sizeof(genome_id));
    stream.write(reinterpret_cast<const char*>(&input_dim), sizeof(input_dim));
    stream.write(reinterpret_cast<const char*>(&hidden_dim), sizeof(hidden_dim));
    stream.write(reinterpret_cast<const char*>(&memory_cells), sizeof(memory_cells));
    stream.write(reinterpret_cast<const char*>(&memory_slots), sizeof(memory_slots));
    stream.write(reinterpret_cast<const char*>(&read_heads), sizeof(read_heads));
    stream.write(reinterpret_cast<const char*>(&action_dim), sizeof(action_dim));

    if (architecture_ == ProtagonistBrainArchitecture::BottleneckCfc
        || architecture_ == ProtagonistBrainArchitecture::NeuromodulatedRecurrent) {
        const std::uint64_t architecture = static_cast<std::uint32_t>(architecture_);
        const std::uint64_t architecture_width = architecture_ == ProtagonistBrainArchitecture::BottleneckCfc
            ? cfc_backbone_dim_
            : neuromod_dim_;
        stream.write(reinterpret_cast<const char*>(&architecture), sizeof(architecture));
        stream.write(reinterpret_cast<const char*>(&architecture_width), sizeof(architecture_width));
        if (architecture_ == ProtagonistBrainArchitecture::BottleneckCfc) {
            writeBuffer(stream, cfc_backbone_weights_);
            writeBuffer(stream, cfc_backbone_bias_);
            writeBuffer(stream, cfc_gate_weights_);
            writeBuffer(stream, cfc_gate_bias_);
            writeBuffer(stream, cfc_action_weights_);
            writeBuffer(stream, cfc_action_bias_);
        } else {
            writeBuffer(stream, nrm_recurrent_weights_);
            writeBuffer(stream, nrm_recurrent_bias_);
            writeBuffer(stream, nrm_modulator_weights_);
            writeBuffer(stream, nrm_modulator_bias_);
            writeBuffer(stream, nrm_gain_weights_);
            writeBuffer(stream, nrm_tau_weights_);
            writeBuffer(stream, nrm_tau_bias_);
            writeBuffer(stream, nrm_action_weights_);
            writeBuffer(stream, nrm_action_bias_);
        }
    } else {
        writeBuffer(stream, input_hidden_weights_);
        writeBuffer(stream, hidden_bias_);
        writeBuffer(stream, hidden_action_weights_);
        writeBuffer(stream, action_bias_);
        writeBuffer(stream, hidden_interface_weights_);
        writeBuffer(stream, interface_bias_);
    }

    stream.write(reinterpret_cast<const char*>(&mutation_sigma_), sizeof(mutation_sigma_));

    return static_cast<bool>(stream);
}

std::unique_ptr<ProtagonistGenome> ProtagonistGenome::loadFromFile(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::in | std::ios::binary);
    if (!stream) {
        return nullptr;
    }

    std::uint32_t magic = 0;
    std::uint32_t version = 0;
    stream.read(reinterpret_cast<char*>(&magic), sizeof(magic));
    stream.read(reinterpret_cast<char*>(&version), sizeof(version));
    if (!stream || magic != kProtagonistGenomeMagic || version < 1 || version > kProtagonistGenomeVersion) {
        return nullptr;
    }

    std::uint64_t genome_id = 0;
    std::uint64_t input_dim = 0;
    std::uint64_t hidden_dim = 0;
    std::uint64_t memory_cells = 0;
    std::uint64_t memory_slots = 0;
    std::uint64_t read_heads = 0;
    std::uint64_t action_dim = 0;
    stream.read(reinterpret_cast<char*>(&genome_id), sizeof(genome_id));
    stream.read(reinterpret_cast<char*>(&input_dim), sizeof(input_dim));
    stream.read(reinterpret_cast<char*>(&hidden_dim), sizeof(hidden_dim));
    stream.read(reinterpret_cast<char*>(&memory_cells), sizeof(memory_cells));
    if (version >= 2) {
        stream.read(reinterpret_cast<char*>(&memory_slots), sizeof(memory_slots));
        stream.read(reinterpret_cast<char*>(&read_heads), sizeof(read_heads));
    }
    stream.read(reinterpret_cast<char*>(&action_dim), sizeof(action_dim));
    if (!stream) {
        return nullptr;
    }

    ProtagonistBrainArchitecture architecture = ProtagonistBrainArchitecture::DenseDnc;
    std::uint64_t architecture_width = 0;
    if (version >= 4) {
        std::uint64_t architecture_raw = 0;
        stream.read(reinterpret_cast<char*>(&architecture_raw), sizeof(architecture_raw));
        stream.read(reinterpret_cast<char*>(&architecture_width), sizeof(architecture_width));
        if (!stream) {
            return nullptr;
        }
        if (architecture_raw == static_cast<std::uint32_t>(ProtagonistBrainArchitecture::BottleneckCfc)) {
            architecture = ProtagonistBrainArchitecture::BottleneckCfc;
        } else if (architecture_raw == static_cast<std::uint32_t>(ProtagonistBrainArchitecture::NeuromodulatedRecurrent)
                   && version >= 5) {
            architecture = ProtagonistBrainArchitecture::NeuromodulatedRecurrent;
        } else {
            return nullptr;
        }
    }

    if (version < 2) {
        memory_slots = 64;
        read_heads = 4;
    }

    auto genome = std::make_unique<ProtagonistGenome>(
        GenomeId{genome_id},
        static_cast<std::size_t>(input_dim),
        static_cast<std::size_t>(hidden_dim),
        static_cast<std::size_t>(memory_cells),
        static_cast<std::size_t>(memory_slots),
        static_cast<std::size_t>(read_heads),
        static_cast<std::size_t>(action_dim),
        architecture,
        architecture == ProtagonistBrainArchitecture::BottleneckCfc
            ? static_cast<std::size_t>(architecture_width)
            : 0,
        architecture == ProtagonistBrainArchitecture::NeuromodulatedRecurrent
            ? static_cast<std::size_t>(architecture_width)
            : 0);

    if (architecture == ProtagonistBrainArchitecture::BottleneckCfc) {
        if (!readBuffer(stream, genome->cfc_backbone_weights_)) return nullptr;
        if (!readBuffer(stream, genome->cfc_backbone_bias_)) return nullptr;
        if (!readBuffer(stream, genome->cfc_gate_weights_)) return nullptr;
        if (!readBuffer(stream, genome->cfc_gate_bias_)) return nullptr;
        if (!readBuffer(stream, genome->cfc_action_weights_)) return nullptr;
        if (!readBuffer(stream, genome->cfc_action_bias_)) return nullptr;
    } else if (architecture == ProtagonistBrainArchitecture::NeuromodulatedRecurrent) {
        if (!readBuffer(stream, genome->nrm_recurrent_weights_)) return nullptr;
        if (!readBuffer(stream, genome->nrm_recurrent_bias_)) return nullptr;
        if (!readBuffer(stream, genome->nrm_modulator_weights_)) return nullptr;
        if (!readBuffer(stream, genome->nrm_modulator_bias_)) return nullptr;
        if (!readBuffer(stream, genome->nrm_gain_weights_)) return nullptr;
        if (!readBuffer(stream, genome->nrm_tau_weights_)) return nullptr;
        if (!readBuffer(stream, genome->nrm_tau_bias_)) return nullptr;
        if (!readBuffer(stream, genome->nrm_action_weights_)) return nullptr;
        if (!readBuffer(stream, genome->nrm_action_bias_)) return nullptr;
    } else {
        if (!readBuffer(stream, genome->input_hidden_weights_)) return nullptr;
        if (!readBuffer(stream, genome->hidden_bias_)) return nullptr;
        if (!readBuffer(stream, genome->hidden_action_weights_)) return nullptr;
        if (!readBuffer(stream, genome->action_bias_)) return nullptr;
        if (!readBuffer(stream, genome->hidden_interface_weights_)) return nullptr;
        if (!readBuffer(stream, genome->interface_bias_)) return nullptr;
    }

    if (version >= 3) {
        float sigma = 0.1f;
        stream.read(reinterpret_cast<char*>(&sigma), sizeof(sigma));
        if (!stream) {
            return nullptr;
        }
        genome->setMutationSigma(sigma);
    }

    return genome;
}

}  // namespace neuro::routes::protagonist
