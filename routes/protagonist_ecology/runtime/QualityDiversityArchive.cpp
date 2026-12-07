#include "runtime/QualityDiversityArchive.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <random>

namespace neuro::routes::protagonist {

namespace {
// A1 (v18) fixed normalisation ranges for the three expansion axes (axes
// 3..5). Grid mode ignores these; they only feed CVT distance. Picked so a
// typical generation's per-genome goal-completion totals land mid-range
// rather than saturating at the [0,1] boundary. Tune if smoke shows the new
// axes collapsing (all ~0) or saturating (all ~1).
constexpr float kSocialMax    = 200.0f; // emit bouts + signal-response exposure
constexpr float kExploreMax   = 160.0f; // unique explored cells
constexpr float kProvisionMax = 200.0f; // water + food + rest activity
}  // namespace

QualityDiversityArchive::QualityDiversityArchive(int chops_bin_size,
                                                 int workcraft_bin_size,
                                                 int max_bins,
                                                 int hunt_bin_size,
                                                 int hunt_max_bins)
    : chops_bin_size_(std::max(1, chops_bin_size)),
      workcraft_bin_size_(std::max(1, workcraft_bin_size)),
      max_bins_(std::max(1, max_bins)),
      // hunt_bin_size_=0 is allowed; combined with hunt_max_bins_=1 it
      // forces every genome into the z=0 slice (2D backward-compat).
      hunt_bin_size_(std::max(0, hunt_bin_size)),
      hunt_max_bins_(std::max(1, hunt_max_bins)) {}

void QualityDiversityArchive::clear() {
    cells_.clear();
}

void QualityDiversityArchive::initCvt(int num_centroids,
                                      int samples_per_centroid,
                                      int kmeans_iters,
                                      std::uint32_t seed) {
    cvt_enabled_ = false;
    centroids_.clear();
    cells_.clear();
    const int k = std::max(1, num_centroids);
    const int spc = std::max(1, samples_per_centroid);
    const int iters = std::max(1, kmeans_iters);

    // Step 1 (Vassiliades 2017 Alg. 1): generate k*spc uniform-random
    // samples in normalised [0,1]^3 feature space. We use the same
    // feature ranges as grid mode (defined by bin_size * max_bins per
    // axis) so the two modes describe the same behaviour space.
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> uni(0.0f, 1.0f);
    const int total_samples = k * spc;
    std::vector<Feature> samples(total_samples);
    for (auto& s : samples) {
        for (int d = 0; d < kBdDims; ++d) {
            s[d] = uni(rng);
        }
    }

    // Step 2: pick k initial centroids by random sampling (k-means++
    // would be better but uniform pick is standard in Vassiliades 2017
    // and works fine for low-dim BD).
    std::vector<Feature> centroids(k);
    {
        std::uniform_int_distribution<int> idx_dist(0, total_samples - 1);
        for (int i = 0; i < k; ++i) {
            centroids[i] = samples[idx_dist(rng)];
        }
    }

    // Step 3: Lloyd's k-means. Each iteration: assign each sample to
    // nearest centroid, then move each centroid to the mean of its
    // assigned samples.
    std::vector<int> assign(total_samples, 0);
    for (int iter = 0; iter < iters; ++iter) {
        // Assign
        for (int s_i = 0; s_i < total_samples; ++s_i) {
            const auto& p = samples[s_i];
            float best_d = std::numeric_limits<float>::infinity();
            int best_k = 0;
            for (int c_i = 0; c_i < k; ++c_i) {
                const auto& c = centroids[c_i];
                float d = 0.0f;
                for (int dim = 0; dim < kBdDims; ++dim) {
                    const float delta = p[dim] - c[dim];
                    d += delta * delta;
                }
                if (d < best_d) {
                    best_d = d;
                    best_k = c_i;
                }
            }
            assign[s_i] = best_k;
        }
        // Update centroids = mean of assigned samples
        Feature zero{};
        zero.fill(0.0f);
        std::vector<Feature> sum(k, zero);
        std::vector<int> count(k, 0);
        for (int s_i = 0; s_i < total_samples; ++s_i) {
            const int c = assign[s_i];
            for (int dim = 0; dim < kBdDims; ++dim) {
                sum[c][dim] += samples[s_i][dim];
            }
            ++count[c];
        }
        for (int c_i = 0; c_i < k; ++c_i) {
            if (count[c_i] > 0) {
                const float n = static_cast<float>(count[c_i]);
                for (int dim = 0; dim < kBdDims; ++dim) {
                    centroids[c_i][dim] = sum[c_i][dim] / n;
                }
            }
            // Empty centroids stay put (rare with spc>=100).
        }
    }

    centroids_ = std::move(centroids);
    cvt_enabled_ = true;
}

QualityDiversityArchive::Feature QualityDiversityArchive::normaliseBd(
    const BehaviorDescriptor& bd) const {
    // Feature range per axis = bin_size * max_bins (matches grid mode).
    // Clamp to [0, 1] so out-of-range BDs collapse to the boundary cell.
    const float chop_max = static_cast<float>(chops_bin_size_) * static_cast<float>(max_bins_);
    const float wc_max   = static_cast<float>(workcraft_bin_size_) * static_cast<float>(max_bins_);
    // Hunt axis: when hunt_bin_size_=0 or hunt_max_bins_=1 the axis is
    // collapsed in grid mode; we still need a sensible range for CVT
    // normalisation, so fall back to (bin_size=5, max=3) ie [0, 15] when
    // disabled, matching v17's default range.
    const float hunt_max = (hunt_bin_size_ > 0 && hunt_max_bins_ > 1)
        ? static_cast<float>(hunt_bin_size_) * static_cast<float>(hunt_max_bins_)
        : 15.0f;
    const float wc_raw = static_cast<float>(bd.build_count + bd.craft_count);
    // A1 (v18) expansion axes, sourced from goalCompletionTotal:
    const float social_raw    = static_cast<float>(bd.signal_emits * 20) + static_cast<float>(bd.respond_signals) * 0.01f;
    const float explore_raw   = static_cast<float>(bd.explore_count);
    const float provision_raw = static_cast<float>(bd.find_water_count
                                                  + bd.find_food_count
                                                  + bd.rest_count);
    auto clamp01 = [](float v) {
        if (v < 0.0f) return 0.0f;
        if (v > 1.0f) return 1.0f;
        return v;
    };
    Feature f{};
    f[0] = clamp01(chop_max > 0.0f ? static_cast<float>(bd.chop_count) / chop_max : 0.0f);
    f[1] = clamp01(wc_max   > 0.0f ? wc_raw / wc_max : 0.0f);
    f[2] = clamp01(hunt_max > 0.0f ? static_cast<float>(bd.hunt_count) / hunt_max : 0.0f);
    f[3] = clamp01(social_raw    / kSocialMax);
    f[4] = clamp01(explore_raw   / kExploreMax);
    f[5] = clamp01(provision_raw / kProvisionMax);
    return f;
}

QualityDiversityArchive::CellKey
QualityDiversityArchive::cellOf(const BehaviorDescriptor& bd) const {
    if (cvt_enabled_ && !centroids_.empty()) {
        // CVT mode: argmin distance to centroid (Vassiliades 2017 Alg. 3
        // line 14). The centroid index is the cell key.
        const auto p = normaliseBd(bd);
        float best_d = std::numeric_limits<float>::infinity();
        int best_k = 0;
        for (std::size_t i = 0; i < centroids_.size(); ++i) {
            const auto& c = centroids_[i];
            float d = 0.0f;
            for (int dim = 0; dim < kBdDims; ++dim) {
                const float delta = p[dim] - c[dim];
                d += delta * delta;
            }
            if (d < best_d) {
                best_d = d;
                best_k = static_cast<int>(i);
            }
        }
        return best_k;
    }
    // Grid mode (v14-v17): discretise BD into integer bins and pack
    // (x, y, z) into a single int key. Packing order matches the layout
    // x * (max_bins * hunt_max_bins) + y * hunt_max_bins + z so different
    // (x, y, z) tuples never collide.
    int x = std::min(max_bins_ - 1, std::max(0, bd.chop_count / chops_bin_size_));
    int y_raw = bd.build_count + bd.craft_count;
    int y = std::min(max_bins_ - 1, std::max(0, y_raw / workcraft_bin_size_));
    int z = 0;
    if (hunt_max_bins_ > 1 && hunt_bin_size_ > 0) {
        z = std::min(hunt_max_bins_ - 1, std::max(0, bd.hunt_count / hunt_bin_size_));
    }
    return x * (max_bins_ * hunt_max_bins_) + y * hunt_max_bins_ + z;
}

void QualityDiversityArchive::submit(GenomeId id,
                                     double fitness,
                                     const BehaviorDescriptor& bd) {
    const auto key = cellOf(bd);
    auto it = cells_.find(key);
    if (it == cells_.end() || fitness > it->second.elite_fitness) {
        cells_[key] = Cell{id, fitness};
    }
}

std::vector<GenomeId> QualityDiversityArchive::eliteIds() const {
    std::vector<GenomeId> out;
    out.reserve(cells_.size());
    for (const auto& [key, cell] : cells_) {
        if (cell.elite_id != kInvalidGenomeId) {
            out.push_back(cell.elite_id);
        }
    }
    return out;
}

std::unordered_set<GenomeId> QualityDiversityArchive::eliteIdSet() const {
    std::unordered_set<GenomeId> out;
    out.reserve(cells_.size());
    for (const auto& [key, cell] : cells_) {
        if (cell.elite_id != kInvalidGenomeId) {
            out.insert(cell.elite_id);
        }
    }
    return out;
}

GenomeId QualityDiversityArchive::uniformPickElite(std::mt19937& rng) const {
    if (cells_.empty()) {
        return kInvalidGenomeId;
    }
    std::uniform_int_distribution<std::size_t> dist(0, cells_.size() - 1);
    auto it = std::next(cells_.begin(), static_cast<std::ptrdiff_t>(dist(rng)));
    return it->second.elite_id;
}

double QualityDiversityArchive::qdScore() const {
    double sum = 0.0;
    for (const auto& [key, cell] : cells_) {
        sum += cell.elite_fitness;
    }
    return sum;
}

double QualityDiversityArchive::maxFitness() const {
    double best = -std::numeric_limits<double>::infinity();
    for (const auto& [key, cell] : cells_) {
        best = std::max(best, cell.elite_fitness);
    }
    return cells_.empty() ? 0.0 : best;
}

double QualityDiversityArchive::meanCellFitness() const {
    if (cells_.empty()) return 0.0;
    return qdScore() / static_cast<double>(cells_.size());
}

// ---- Checkpoint serialisation (P0 fix) ------------------------------------
// Binary format v1:
//   [4B magic "QDAV"] [4B version=1] [1B cvt_enabled] [4B kBdDims]
//   [4B num_centroids] [num_centroids * kBdDims * 4B float centroids]
//   [4B num_cells] [num_cells * (4B CellKey + 8B GenomeId + 8B fitness)]
//   [4B chops_bin_size] [4B workcraft_bin_size] [4B max_bins]
//   [4B hunt_bin_size] [4B hunt_max_bins]

static constexpr char kMagic[4] = {'Q', 'D', 'A', 'V'};
static constexpr std::uint32_t kVersion = 2;

bool QualityDiversityArchive::saveToFile(const std::filesystem::path& path) const {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f.is_open()) return false;

    f.write(kMagic, 4);
    const std::uint32_t ver = kVersion;
    f.write(reinterpret_cast<const char*>(&ver), 4);
    const std::uint8_t cvt_flag = cvt_enabled_ ? 1 : 0;
    f.write(reinterpret_cast<const char*>(&cvt_flag), 1);
    const std::int32_t bd_dims = kBdDims;
    f.write(reinterpret_cast<const char*>(&bd_dims), 4);

    const std::int32_t nc = static_cast<std::int32_t>(centroids_.size());
    f.write(reinterpret_cast<const char*>(&nc), 4);
    for (const auto& c : centroids_) {
        f.write(reinterpret_cast<const char*>(c.data()), kBdDims * sizeof(float));
    }

    const std::int32_t num_cells = static_cast<std::int32_t>(cells_.size());
    f.write(reinterpret_cast<const char*>(&num_cells), 4);
    for (const auto& [key, cell] : cells_) {
        const std::int32_t k = key;
        f.write(reinterpret_cast<const char*>(&k), 4);
        const std::uint64_t eid = cell.elite_id.value;
        f.write(reinterpret_cast<const char*>(&eid), 8);
        f.write(reinterpret_cast<const char*>(&cell.elite_fitness), 8);
    }

    // Grid-mode params (needed so a loader can reconstruct cellOf correctly).
    const std::int32_t cbs = chops_bin_size_, wbs = workcraft_bin_size_,
                        mb = max_bins_, hbs = hunt_bin_size_, hmb = hunt_max_bins_;
    f.write(reinterpret_cast<const char*>(&cbs), 4);
    f.write(reinterpret_cast<const char*>(&wbs), 4);
    f.write(reinterpret_cast<const char*>(&mb), 4);
    f.write(reinterpret_cast<const char*>(&hbs), 4);
    f.write(reinterpret_cast<const char*>(&hmb), 4);

    return f.good();
}

bool QualityDiversityArchive::loadFromFile(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) return false;

    char magic[4]{};
    f.read(magic, 4);
    if (magic[0] != kMagic[0] || magic[1] != kMagic[1] ||
        magic[2] != kMagic[2] || magic[3] != kMagic[3]) {
        return false;
    }
    std::uint32_t ver = 0;
    f.read(reinterpret_cast<char*>(&ver), 4);
    if (ver != kVersion && ver != 1) return false;

    std::uint8_t cvt_flag = 0;
    f.read(reinterpret_cast<char*>(&cvt_flag), 1);
    // v1 grid archives are still compatible because grid binning did not
    // change. v1 CVT archives used the old behaviour scaling and must be
    // rebuilt explicitly rather than mixed with v2 submissions.
    if (ver == 1 && cvt_flag != 0) return false;

    std::int32_t bd_dims = 0;
    f.read(reinterpret_cast<char*>(&bd_dims), 4);
    if (bd_dims != kBdDims) return false;

    std::int32_t nc = 0;
    f.read(reinterpret_cast<char*>(&nc), 4);
    centroids_.resize(static_cast<std::size_t>(nc));
    for (auto& c : centroids_) {
        f.read(reinterpret_cast<char*>(c.data()), kBdDims * sizeof(float));
    }
    cvt_enabled_ = (cvt_flag != 0) && nc > 0;

    std::int32_t num_cells = 0;
    f.read(reinterpret_cast<char*>(&num_cells), 4);
    cells_.clear();
    for (std::int32_t i = 0; i < num_cells; ++i) {
        std::int32_t k = 0;
        f.read(reinterpret_cast<char*>(&k), 4);
        std::uint64_t eid = 0;
        f.read(reinterpret_cast<char*>(&eid), 8);
        double fitness = 0.0;
        f.read(reinterpret_cast<char*>(&fitness), 8);
        Cell c;
        c.elite_id = GenomeId{eid};
        c.elite_fitness = fitness;
        cells_[k] = c;
    }

    // Restore grid-mode params.
    std::int32_t cbs = 0, wbs = 0, mb = 0, hbs = 0, hmb = 0;
    f.read(reinterpret_cast<char*>(&cbs), 4);
    f.read(reinterpret_cast<char*>(&wbs), 4);
    f.read(reinterpret_cast<char*>(&mb), 4);
    f.read(reinterpret_cast<char*>(&hbs), 4);
    f.read(reinterpret_cast<char*>(&hmb), 4);
    if (f.good()) {
        chops_bin_size_ = cbs;
        workcraft_bin_size_ = wbs;
        max_bins_ = mb;
        hunt_bin_size_ = hbs;
        hunt_max_bins_ = hmb;
    }

    return f.good();
}

}  // namespace neuro::routes::protagonist
