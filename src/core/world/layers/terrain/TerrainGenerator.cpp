#include "core/world/layers/terrain/TerrainGenerator.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

namespace neuro {

namespace {

class PerlinNoise {
public:
    explicit PerlinNoise(std::uint32_t seed) {
        std::mt19937 rng(seed);
        perm_.resize(512);
        for (int i = 0; i < 256; ++i) {
            perm_[i] = i;
        }
        for (int i = 255; i > 0; --i) {
            std::uniform_int_distribution<int> dist(0, i);
            const int j = dist(rng);
            std::swap(perm_[i], perm_[j]);
        }
        for (int i = 0; i < 256; ++i) {
            perm_[256 + i] = perm_[i];
        }
    }

    float noise(float x, float y) const {
        const int xi = static_cast<int>(std::floor(x)) & 255;
        const int yi = static_cast<int>(std::floor(y)) & 255;
        const float xf = x - std::floor(x);
        const float yf = y - std::floor(y);

        const float u = fade(xf);
        const float v = fade(yf);

        const int aa = perm_[perm_[xi] + yi];
        const int ab = perm_[perm_[xi] + yi + 1];
        const int ba = perm_[perm_[xi + 1] + yi];
        const int bb = perm_[perm_[xi + 1] + yi + 1];

        const float x1 = lerp(grad(aa, xf, yf), grad(ba, xf - 1, yf), u);
        const float x2 = lerp(grad(ab, xf, yf - 1), grad(bb, xf - 1, yf - 1), u);

        return lerp(x1, x2, v);
    }

    float octaveNoise(float x, float y, int octaves, float persistence) const {
        float total = 0.0f;
        float frequency = 1.0f;
        float amplitude = 1.0f;
        float max_amplitude = 0.0f;

        for (int i = 0; i < octaves; ++i) {
            total += noise(x * frequency, y * frequency) * amplitude;
            max_amplitude += amplitude;
            amplitude *= persistence;
            frequency *= 2.0f;
        }

        return total / max_amplitude;
    }

private:
    static float fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
    static float lerp(float a, float b, float t) { return a + t * (b - a); }
    static float grad(int hash, float x, float y) {
        const int h = hash & 3;
        const float u = (h & 1) == 0 ? x : -x;
        const float v = (h & 2) == 0 ? y : -y;
        return u + v;
    }

    std::vector<int> perm_;
};

}  // namespace

void TerrainGenerator::generateHeightField(HeightField& hf, const TerrainParams& params, std::uint32_t seed) {
    PerlinNoise perlin(seed);

    for (std::size_t y = 0; y < hf.height(); ++y) {
        for (std::size_t x = 0; x < hf.width(); ++x) {
            const float nx = static_cast<float>(x) / static_cast<float>(hf.width()) * params.perlin_frequency;
            const float ny = static_cast<float>(y) / static_cast<float>(hf.height()) * params.perlin_frequency;

            float h = perlin.octaveNoise(nx, ny, params.perlin_octaves, params.perlin_persistence);
            h = (h + 1.0f) * 0.5f;
            h = std::clamp(h, 0.0f, 1.0f);
            // Flatten: bias the elevation distribution downward (gamma > 1) to
            // shrink the share of high peaks, giving a calmer, more traversable
            // landscape. Monotonic, so percentile-based biome assignment is
            // unaffected; only the physical relief / slope changes.
            constexpr float kTerrainFlatten = 1.7f;
            h = std::pow(h, kTerrainFlatten);
            hf.at(x, y) = h * params.height_scale;
        }
    }
}

void TerrainGenerator::generateCaveMask(CaveMask& mask, const TerrainParams& params, std::uint32_t seed) {
    const std::size_t W = mask.width();
    const std::size_t H = mask.height();
    const std::size_t total = W * H;
    if (total == 0) return;

    PerlinNoise perlin(seed + 7777);

    // Coherent cave-pocket field: low-frequency Perlin so caves form a handful
    // of contiguous regions scattered across the map.
    std::vector<float> field(total);
    for (std::size_t y = 0; y < H; ++y) {
        for (std::size_t x = 0; x < W; ++x) {
            const float nx = static_cast<float>(x) / static_cast<float>(W) * 6.0f;
            const float ny = static_cast<float>(y) / static_cast<float>(H) * 6.0f;
            float n = perlin.octaveNoise(nx, ny, 3, 0.5f);
            field[y * W + x] = (n + 1.0f) * 0.5f;
        }
    }

    // Percentile cut: mark the top `cave_density` fraction of cells as cave.
    // The previous code used a fixed cutoff `n > 1 - cave_density` (e.g. 0.96),
    // but octave-averaged Perlin noise almost never approaches 1.0, so it
    // produced ~zero caves on every seed. A percentile (nth_element) cut
    // realizes the configured coverage regardless of the noise distribution --
    // the same technique BiomeMap uses to keep biome shares stable.
    const float density = std::clamp(params.cave_density, 0.0f, 1.0f);
    const std::size_t want = static_cast<std::size_t>(
        std::llround(static_cast<double>(density) * static_cast<double>(total)));
    if (want == 0) return;  // mask is already all-false
    if (want >= total) {
        for (std::size_t y = 0; y < H; ++y)
            for (std::size_t x = 0; x < W; ++x) mask.set(x, y, true);
        return;
    }

    std::vector<float> sorted(field);
    const std::size_t k = total - want;  // kth smallest value is the cutoff
    std::nth_element(sorted.begin(), sorted.begin() + k, sorted.end());
    const float threshold = sorted[k];

    for (std::size_t y = 0; y < H; ++y) {
        for (std::size_t x = 0; x < W; ++x) {
            mask.set(x, y, field[y * W + x] >= threshold);
        }
    }
}

}  // namespace neuro
