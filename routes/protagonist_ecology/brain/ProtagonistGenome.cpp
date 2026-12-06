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
                                     std::size_t ctm_internal_ticks,
                                     std::size_t ctm_trace_length)
    : id_(id),
      input_dim_(input_dim),
      hidden_dim_(hidden_dim),
      memory_cells_(memory_cells),
      memory_slots_(memory_slots),
      read_heads_(read_heads),
      action_dim_(action_dim),
      architecture_(architecture),
      cfc_backbone_dim_(cfc_backbone_dim),
      ctm_internal_ticks_(ctm_internal_ticks),
      ctm_trace_length_(ctm_trace_length) {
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

    if (architecture_ == ProtagonistBrainArchitecture::CtmLite) {
        if (hidden_dim_ < 2) {
            throw std::invalid_argument("CtmLite genome requires hidden_dim >= 2");
        }
        if (ctm_internal_ticks_ == 0 || ctm_trace_length_ == 0) {
            throw std::invalid_argument("CtmLite genome requires internal ticks and trace length > 0");
        }
        const std::size_t sync_dim = hidden_dim_ / 2;
        ctm_input_weights_.assign(input_dim_ * hidden_dim_, 0.0f);
        ctm_input_bias_.assign(hidden_dim_, 0.0f);
        ctm_recurrent_weights_.assign(hidden_dim_ * hidden_dim_, 0.0f);
        ctm_recurrent_bias_.assign(hidden_dim_, 0.0f);
        ctm_action_weights_.assign((hidden_dim_ + sync_dim) * action_dim_, 0.0f);
        ctm_action_bias_.assign(action_dim_, 0.0f);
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
    if (architecture_ == ProtagonistBrainArchitecture::BottleneckCfc) {
        return cfc_backbone_weights_.size()
             + cfc_backbone_bias_.size()
             + cfc_gate_weights_.size()
             + cfc_gate_bias_.size()
             + cfc_action_weights_.size()
             + cfc_action_bias_.size();
    }
    if (architecture_ == ProtagonistBrainArchitecture::CtmLite) {
        return ctm_input_weights_.size()
             + ctm_input_bias_.size()
             + ctm_recurrent_weights_.size()
             + ctm_recurrent_bias_.size()
             + ctm_action_weights_.size()
             + ctm_action_bias_.size();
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
                                                             std::size_t ctm_internal_ticks,
                                                             std::size_t ctm_trace_length) {
    auto genome = std::make_unique<ProtagonistGenome>(id, input_dim, hidden_dim, memory_cells, memory_slots, read_heads, action_dim, architecture, cfc_backbone_dim, ctm_internal_ticks, ctm_trace_length);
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
    if (architecture == ProtagonistBrainArchitecture::CtmLite) {
        const std::size_t sync_dim = hidden_dim / 2;
        fillRandom(genome->ctm_input_weights_, rng, 1.0f / std::sqrt(static_cast<float>(input_dim)));
        fillRandom(genome->ctm_recurrent_weights_, rng, 0.7f / std::sqrt(static_cast<float>(hidden_dim)));
        fillRandom(genome->ctm_action_weights_, rng, 1.0f / std::sqrt(static_cast<float>(hidden_dim + sync_dim)));
    }
    return genome;
}

bool ProtagonistGenome::extendActionDim(std::size_t new_action_dim) {
    if (new_action_dim <= action_dim_) {
        return false;
    }
    const std::size_t old_action_dim = action_dim_;
    std::vector<float>* weights = &hidden_action_weights_;
    std::vector<float>* bias = &action_bias_;
    std::size_t rows = hidden_dim_;
    if (architecture_ == ProtagonistBrainArchitecture::BottleneckCfc) {
        weights = &cfc_action_weights_;
        bias = &cfc_action_bias_;
    } else if (architecture_ == ProtagonistBrainArchitecture::CtmLite) {
        weights = &ctm_action_weights_;
        bias = &ctm_action_bias_;
        rows = hidden_dim_ + hidden_dim_ / 2;
    }

    std::vector<float> grown(rows * new_action_dim, 0.0f);
    for (std::size_t row = 0; row < rows; ++row) {
        for (std::size_t a = 0; a < old_action_dim; ++a) {
            grown[row * new_action_dim + a] = (*weights)[row * old_action_dim + a];
        }
    }
    *weights = std::move(grown);
    bias->resize(new_action_dim, 0.0f);
    action_dim_ = new_action_dim;
    return true;
}

void ProtagonistGenome::zeroInputChannelWeights(std::size_t begin, std::size_t count) {
    if (architecture_ == ProtagonistBrainArchitecture::CtmLite) {
        const std::size_t end = std::min(begin + count, input_dim_);
        for (std::size_t i = begin; i < end; ++i) {
            std::fill(ctm_input_weights_.begin() + static_cast<std::ptrdiff_t>(i * hidden_dim_),
                      ctm_input_weights_.begin() + static_cast<std::ptrdiff_t>((i + 1) * hidden_dim_),
                      0.0f);
        }
        return;
    }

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

    const std::uint32_t version = architecture_ == ProtagonistBrainArchitecture::CtmLite
        ? 5u
        : (architecture_ == ProtagonistBrainArchitecture::BottleneckCfc ? 4u : 3u);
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

    if (architecture_ != ProtagonistBrainArchitecture::DenseDnc) {
        const std::uint64_t architecture = static_cast<std::uint32_t>(architecture_);
        const std::uint64_t backbone_dim = cfc_backbone_dim_;
        stream.write(reinterpret_cast<const char*>(&architecture), sizeof(architecture));
        stream.write(reinterpret_cast<const char*>(&backbone_dim), sizeof(backbone_dim));
        if (version >= 5) {
            const std::uint64_t internal_ticks = ctm_internal_ticks_;
            const std::uint64_t trace_length = ctm_trace_length_;
            stream.write(reinterpret_cast<const char*>(&internal_ticks), sizeof(internal_ticks));
            stream.write(reinterpret_cast<const char*>(&trace_length), sizeof(trace_length));
        }
        if (architecture_ == ProtagonistBrainArchitecture::BottleneckCfc) {
            writeBuffer(stream, cfc_backbone_weights_);
            writeBuffer(stream, cfc_backbone_bias_);
            writeBuffer(stream, cfc_gate_weights_);
            writeBuffer(stream, cfc_gate_bias_);
            writeBuffer(stream, cfc_action_weights_);
            writeBuffer(stream, cfc_action_bias_);
        } else {
            writeBuffer(stream, ctm_input_weights_);
            writeBuffer(stream, ctm_input_bias_);
            writeBuffer(stream, ctm_recurrent_weights_);
            writeBuffer(stream, ctm_recurrent_bias_);
            writeBuffer(stream, ctm_action_weights_);
            writeBuffer(stream, ctm_action_bias_);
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
    std::uint64_t backbone_dim = 0;
    std::uint64_t ctm_internal_ticks = 3;
    std::uint64_t ctm_trace_length = 4;
    if (version >= 4) {
        std::uint64_t architecture_raw = 0;
        stream.read(reinterpret_cast<char*>(&architecture_raw), sizeof(architecture_raw));
        stream.read(reinterpret_cast<char*>(&backbone_dim), sizeof(backbone_dim));
        if (version >= 5) {
            stream.read(reinterpret_cast<char*>(&ctm_internal_ticks), sizeof(ctm_internal_ticks));
            stream.read(reinterpret_cast<char*>(&ctm_trace_length), sizeof(ctm_trace_length));
        }
        if (!stream) {
            return nullptr;
        }
        if (architecture_raw == static_cast<std::uint32_t>(ProtagonistBrainArchitecture::BottleneckCfc)) {
            architecture = ProtagonistBrainArchitecture::BottleneckCfc;
        } else if (version >= 5 && architecture_raw == static_cast<std::uint32_t>(ProtagonistBrainArchitecture::CtmLite)) {
            architecture = ProtagonistBrainArchitecture::CtmLite;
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
        static_cast<std::size_t>(backbone_dim),
        static_cast<std::size_t>(ctm_internal_ticks),
        static_cast<std::size_t>(ctm_trace_length));

    if (architecture == ProtagonistBrainArchitecture::BottleneckCfc) {
        if (!readBuffer(stream, genome->cfc_backbone_weights_)) return nullptr;
        if (!readBuffer(stream, genome->cfc_backbone_bias_)) return nullptr;
        if (!readBuffer(stream, genome->cfc_gate_weights_)) return nullptr;
        if (!readBuffer(stream, genome->cfc_gate_bias_)) return nullptr;
        if (!readBuffer(stream, genome->cfc_action_weights_)) return nullptr;
        if (!readBuffer(stream, genome->cfc_action_bias_)) return nullptr;
    } else if (architecture == ProtagonistBrainArchitecture::CtmLite) {
        if (!readBuffer(stream, genome->ctm_input_weights_)) return nullptr;
        if (!readBuffer(stream, genome->ctm_input_bias_)) return nullptr;
        if (!readBuffer(stream, genome->ctm_recurrent_weights_)) return nullptr;
        if (!readBuffer(stream, genome->ctm_recurrent_bias_)) return nullptr;
        if (!readBuffer(stream, genome->ctm_action_weights_)) return nullptr;
        if (!readBuffer(stream, genome->ctm_action_bias_)) return nullptr;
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
