#include "core/world/layers/terrain/TerrainLayer.h"

#include <algorithm>
#include <cmath>
#include <queue>

namespace neuro {

TerrainLayer::TerrainLayer(const Vec2& world_size, const TerrainParams& params)
    : params_(params),
      height_field_(params.grid_resolution, params.grid_resolution,
                    std::max(world_size.x, world_size.y) / static_cast<float>(params.grid_resolution)),
      cave_mask_(params.grid_resolution, params.grid_resolution,
                 std::max(world_size.x, world_size.y) / static_cast<float>(params.grid_resolution)) {
    TerrainGenerator::generateHeightField(height_field_, params_, params_.seed);
    TerrainGenerator::generateCaveMask(cave_mask_, params_, params_.seed);
    biome_map_.build(height_field_, static_cast<std::uint64_t>(params_.seed));

    cave_region_ids_.assign(cave_mask_.width() * cave_mask_.height(), 0);
    int next_region = 0;
    const auto index_of = [&](std::size_t x, std::size_t y) {
        return y * cave_mask_.width() + x;
    };
    for (std::size_t y = 0; y < cave_mask_.height(); ++y) {
        for (std::size_t x = 0; x < cave_mask_.width(); ++x) {
            const std::size_t start = index_of(x, y);
            if (!cave_mask_.at(x, y) || cave_region_ids_[start] != 0) continue;
            ++next_region;
            std::queue<std::pair<std::size_t, std::size_t>> pending;
            pending.emplace(x, y);
            cave_region_ids_[start] = next_region;
            while (!pending.empty()) {
                const auto [cx, cy] = pending.front();
                pending.pop();
                constexpr std::pair<int, int> dirs[] = {{1,0},{-1,0},{0,1},{0,-1}};
                for (const auto [dx, dy] : dirs) {
                    if ((cx == 0 && dx < 0) || (cy == 0 && dy < 0)) continue;
                    const std::size_t nx = static_cast<std::size_t>(static_cast<int>(cx) + dx);
                    const std::size_t ny = static_cast<std::size_t>(static_cast<int>(cy) + dy);
                    if (nx >= cave_mask_.width() || ny >= cave_mask_.height() || !cave_mask_.at(nx, ny)) continue;
                    const std::size_t ni = index_of(nx, ny);
                    if (cave_region_ids_[ni] != 0) continue;
                    cave_region_ids_[ni] = next_region;
                    pending.emplace(nx, ny);
                }
            }
        }
    }
}

void TerrainLayer::onAttach(IWorld& world) {
    (void)world;
}

void TerrainLayer::tick(IWorld& world, float dt) {
    (void)world;
    (void)dt;
}

float TerrainLayer::heightAt(float x, float y) const {
    return height_field_.heightAt(x, y);
}

Vec2 TerrainLayer::slopeAt(float x, float y) const {
    return Vec2{height_field_.slopeX(x, y), height_field_.slopeY(x, y)};
}

bool TerrainLayer::inCave(float x, float y) const {
    return cave_mask_.isCave(x, y);
}

bool TerrainLayer::sameCaveRegion(Vec2 a, Vec2 b) const {
    if (!inCave(a.x, a.y) || !inCave(b.x, b.y) || cave_region_ids_.empty()) {
        return false;
    }
    const auto grid_x = [&](float x) {
        if (!std::isfinite(x)) return std::size_t{0};
        const std::size_t gx = static_cast<std::size_t>(std::max(0.0f, std::floor(x / cave_mask_.cellSize())));
        return std::min(gx, cave_mask_.width() - 1);
    };
    const auto grid_y = [&](float y) {
        if (!std::isfinite(y)) return std::size_t{0};
        const std::size_t gy = static_cast<std::size_t>(std::max(0.0f, std::floor(y / cave_mask_.cellSize())));
        return std::min(gy, cave_mask_.height() - 1);
    };
    const std::size_t ai = grid_y(a.y) * cave_mask_.width() + grid_x(a.x);
    const std::size_t bi = grid_y(b.y) * cave_mask_.width() + grid_x(b.x);
    return cave_region_ids_[ai] != 0 && cave_region_ids_[ai] == cave_region_ids_[bi];
}

bool TerrainLayer::isVisible(Vec2 from, Vec2 to) const {
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float dist = std::sqrt(dx * dx + dy * dy);
    if (dist < 1.0f) return true;

    const int steps = static_cast<int>(dist / (height_field_.cellSize() * 0.5f));
    if (steps <= 1) return true;

    const float step_x = dx / static_cast<float>(steps);
    const float step_y = dy / static_cast<float>(steps);

    float cx = from.x;
    float cy = from.y;
    const float from_height = heightAt(from.x, from.y);

    for (int i = 1; i < steps; ++i) {
        cx += step_x;
        cy += step_y;
        const float terrain_h = heightAt(cx, cy);

        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const float ray_h = from_height * (1.0f - t) + heightAt(to.x, to.y) * t;

        if (terrain_h > ray_h + 0.5f) {
            return false;
        }
    }

    return true;
}

}  // namespace neuro
