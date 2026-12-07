#include "world/InterventionDirectorLayer.h"

#include "core/agent/Agent.h"
#include "core/events/EventBus.h"
#include "core/events/EventPayloads.h"
#include "core/interfaces/IWorld.h"
#include "core/world/layers/AgentLayer.h"
#include "core/world/layers/object/ObjectLayer.h"
#include "world/BaseLayer.h"
#include "world/CampfireLayer.h"
#include "world/WorksiteLayer.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <vector>
#include <utility>


namespace neuro::routes::protagonist {

namespace {

Vec2 clampToWorld(Vec2 p, Vec2 world_size) {
    p.x = std::clamp(p.x, 0.0f, world_size.x);
    p.y = std::clamp(p.y, 0.0f, world_size.y);
    return p;
}

Vec2 keepOutsideStockpile(const BaseLayer& base, Vec2 candidate, Vec2 world_size) {
    candidate = clampToWorld(candidate, world_size);
    if (!base.inStockpile(candidate)) {
        return candidate;
    }

    Vec2 away = candidate - base.stockpileCenter();
    float length = away.length();
    if (length <= 0.0001f) {
        away = base.nestCenter() - base.stockpileCenter();
        length = away.length();
    }
    if (length <= 0.0001f) {
        away = Vec2{-1.0f, 0.0f};
        length = 1.0f;
    }
    away /= length;
    return clampToWorld(base.stockpileCenter() + away * (base.stockpileRadius() + 1.5f), world_size);
}

}  // namespace

InterventionDirectorLayer::InterventionDirectorLayer(float initial_budget,
                                                     float max_budget,
                                                     float recharge_per_second,
                                                     float stress_decay_per_second,
                                                     float max_stress,
                                                     SimTimeSeconds cooldown_seconds,
                                                     std::uint32_t seed,
                                                     float heavy_outward_bias)
    : budget_(initial_budget),
      max_budget_(max_budget),
      recharge_per_second_(recharge_per_second),
      stress_decay_per_second_(stress_decay_per_second),
      max_stress_(max_stress),
      cooldown_seconds_(std::max<SimTimeSeconds>(0.0, cooldown_seconds)),
      heavy_outward_bias_(std::max(0.0f, heavy_outward_bias)),
      rng_(seed == 0 ? std::random_device{}() : seed) {}

void InterventionDirectorLayer::onAttach(IWorld& world) {
    agents_ = world.getLayer<AgentLayer>();
    campfire_ = world.getLayer<CampfireLayer>();
    worksite_ = world.getLayer<WorksiteLayer>();
    objects_ = world.getLayer<ObjectLayer>();
    base_ = world.getLayer<BaseLayer>();
}

void InterventionDirectorLayer::tick(IWorld& world, float dt) {
    budget_ = std::min(max_budget_, budget_ + recharge_per_second_ * dt);
    stress_ = std::max(0.0f, stress_ - stress_decay_per_second_ * dt);

    if (pending_.empty()) {
        return;
    }

    if (last_execution_time_seconds_ >= 0.0
        && world.currentTimeSeconds() < last_execution_time_seconds_ + cooldown_seconds_) {
        return;
    }

    // Execute the highest-priority request that is currently feasible. In
    // particular, a heavy stone waiting for a carrier pair must not block
    // ordinary stone scaffolding behind it in the queue.
    for (auto it = pending_.begin(); it != pending_.end(); ++it) {
        if (!canExecute(*it, world)) {
            continue;
        }
        if (execute(*it, world)) {
            const Request executed = *it;
            pending_.erase(it);
            budget_ = std::max(0.0f, budget_ - executed.cost);
            stress_ = std::min(max_stress_, stress_ + executed.stress);
            last_execution_time_seconds_ = world.currentTimeSeconds();
            world.eventBus().publish(events::Event{events::EventType::InterventionTriggered,
                                                   events::InterventionTriggered{executed.source, "director"},
                                                   world.currentTick(),
                                                   world.currentTimeSeconds()});
            return;
        }
    }
}

void InterventionDirectorLayer::submit(Request request) {
    // Heavy-foundation opportunities are scarce and time-critical. Do not
    // let a batch of ordinary stone scaffolding already queued by the
    // curriculum delay them until the population has dispersed.
    if (request.kind == RequestKind::ScatterHeavyStone) {
        const auto it = std::find_if(pending_.begin(), pending_.end(), [](const Request& queued) {
            return queued.kind != RequestKind::ScatterHeavyStone;
        });
        pending_.insert(it, std::move(request));
        return;
    }
    pending_.push_back(std::move(request));
}

bool InterventionDirectorLayer::canExecute(const Request& request, const IWorld& world) const {
    (void)world;
    if (budget_ < request.cost) {
        return false;
    }
    if (stress_ + request.stress > max_stress_) {
        return false;
    }

    if (agents_ != nullptr) {
        const std::size_t living = agents_->livingCount();
        if (living <= 2 && request.stress > 0.2f) {
            return false;
        }
    }

    switch (request.kind) {
        case RequestKind::IgniteCampfire:
            return campfire_ != nullptr;
        case RequestKind::ActivateWorksite:
            return worksite_ != nullptr;
        case RequestKind::ScatterStone:
            return objects_ != nullptr && base_ != nullptr;
        case RequestKind::ScatterHeavyStone: {
            if (objects_ == nullptr || base_ == nullptr || agents_ == nullptr) {
                return false;
            }
            // Wait for a real assembly opportunity instead of spending the
            // scarce heavy-stone intervention at a moment when every
            // protagonist is already dispersed or carrying light materials.
            // For a two-carrier team a pair within 6m can form inside the
            // carriage layer's 3m centroid tolerance when the object is
            // staged near the pair midpoint.
            std::vector<Agent*> empty_protagonists;
            for (auto* agent : agents_->agents()) {
                if (agent != nullptr && agent->alive() && !agent->isCarrying() && agent->archetypeTag() == 0) {
                    empty_protagonists.push_back(agent);
                }
            }
            for (auto* first : empty_protagonists) {
                for (auto* second : empty_protagonists) {
                    if (first == second
                        || Vec2::distanceSquared(first->position(), second->position()) > 6.0f * 6.0f) {
                        continue;
                    }
                    if (worksite_ == nullptr) {
                        return true;
                    }
                    const Vec2 midpoint = (first->position() + second->position()) * 0.5f;
                    for (const auto& site : worksite_->sites()) {
                        if (site.active && !site.completed
                            && (site.stored_stones < site.required_stones
                                || site.stored_heavy_stones < site.required_heavy_stones)
                            && Vec2::distanceSquared(midpoint, site.position) <= 28.0f * 28.0f) {
                            return true;
                        }
                    }
                }
            }
            return false;
        }
    }

    return false;
}

bool InterventionDirectorLayer::execute(const Request& request, IWorld& world) {
    switch (request.kind) {
        case RequestKind::IgniteCampfire:
            return campfire_ != nullptr && campfire_->igniteNextDormant();
        case RequestKind::ActivateWorksite:
            return worksite_ != nullptr && worksite_->activateNextDormant();
        case RequestKind::ScatterStone: {
            if (objects_ == nullptr || base_ == nullptr) {
                return false;
            }

            std::vector<MovableObject*> candidates;
            candidates.reserve(objects_->objects().size());
            for (auto& object : objects_->objects()) {
                if (object.carried || base_->inStockpile(object.pos) || object.type != ObjectType::Stick) {
                    continue;
                }
                const float distance = (object.pos - base_->nestCenter()).length();
                if (distance < 15.0f) {
                    candidates.insert(candidates.begin(), &object);
                } else {
                    candidates.push_back(&object);
                }
            }
            if (candidates.empty()) {
                return false;
            }

            auto* object = candidates.front();

            Vec2 spawn_position{};
            bool anchored_to_worksite = false;
            if (worksite_ != nullptr) {
                for (const auto& site : worksite_->sites()) {
                    if (!site.active || site.completed || site.stored_stones >= site.required_stones) {
                        continue;
                    }
                    std::uniform_real_distribution<float> angle_dist(0.0f, 6.28318530718f);
                    std::uniform_real_distribution<float> radius_dist(site.radius * 0.2f, std::max(site.radius * 0.75f, site.radius * 0.2f + 0.5f));
                    const float angle = angle_dist(rng_);
                    const float radius = radius_dist(rng_);
                    spawn_position = site.position + Vec2{std::cos(angle) * radius, std::sin(angle) * radius};
                    anchored_to_worksite = true;
                    break;
                }
            }
            if (!anchored_to_worksite) {
                const Vec2 trail_start = base_->nestCenter();
                const Vec2 trail_end = base_->stockpileCenter();
                const Vec2 trail = trail_end - trail_start;
                const float trail_len = trail.length();
                Vec2 trail_normal{0.0f, 1.0f};
                if (trail_len > 0.0001f) {
                    trail_normal = Vec2{-trail.y / trail_len, trail.x / trail_len};
                }
                std::uniform_real_distribution<float> progress_dist(0.35f, 0.88f);
                std::uniform_real_distribution<float> jitter_dist(-3.5f, 3.5f);
                spawn_position = trail_start + trail * progress_dist(rng_) + trail_normal * jitter_dist(rng_);
            }
            object->type = ObjectType::Stone;
            object->heavy = false;
            object->mass = 1.6f;
            object->carriers_required = 1;
            object->carried = false;
            object->velocity = kZeroVec2;
            object->pos = keepOutsideStockpile(*base_, spawn_position, world.size());
            return true;
        }
        case RequestKind::ScatterHeavyStone: {
            if (objects_ == nullptr || base_ == nullptr) {
                return false;
            }

            std::vector<MovableObject*> candidates;
            candidates.reserve(objects_->objects().size());
            for (auto& object : objects_->objects()) {
                if (object.carried || base_->inStockpile(object.pos) || (object.type == ObjectType::Stone && object.heavy)) {
                    continue;
                }
                candidates.push_back(&object);
            }
            if (candidates.empty()) {
                return false;
            }

            std::uniform_int_distribution<std::size_t> pick_dist(0, candidates.size() - 1);
            auto* object = candidates[pick_dist(rng_)];

            const bool heavy = request.kind == RequestKind::ScatterHeavyStone;
            Vec2 spawn_position{};
            if (heavy) {
                const Vec2 assembly_trail = base_->stockpileCenter() - base_->nestCenter();
                const float assembly_trail_len = assembly_trail.length();
                Vec2 assembly_normal{0.0f, 1.0f};
                if (assembly_trail_len > 0.0001f) {
                    assembly_normal = Vec2{-assembly_trail.y / assembly_trail_len, assembly_trail.x / assembly_trail_len};
                }
                std::uniform_real_distribution<float> assembly_progress_dist(0.0f, 0.25f);
                std::uniform_real_distribution<float> lateral_dist(-4.0f, 4.0f);
                 const auto overlaps_active_worksite = [&](Vec2 candidate) {
                     if (worksite_ == nullptr) {
                         return false;
                     }
                     for (const auto& site : worksite_->sites()) {
                         if (!site.active || site.completed) {
                             continue;
                         }
                         const float radius = site.radius + 5.5f;
                         if (Vec2::distanceSquared(candidate, site.position) <= radius * radius) {
                             return true;
                         }
                     }
                     return false;
                 };
                 const auto valid_transport_position = [&](Vec2 candidate) {
                     const float pickup_safe_radius = base_->stockpileRadius() + 5.5f;
                     return Vec2::distanceSquared(candidate, base_->stockpileCenter()) > pickup_safe_radius * pickup_safe_radius
                         && !overlaps_active_worksite(candidate);
                 };
                 const auto push_outside_active_worksites = [&](Vec2 candidate) {
                     if (worksite_ == nullptr) {
                         return clampToWorld(candidate, world.size());
                     }
                     for (int iteration = 0; iteration < 4; ++iteration) {
                         bool adjusted = false;
                         for (const auto& site : worksite_->sites()) {
                             if (!site.active || site.completed) {
                                 continue;
                             }
                             const float safe_radius = site.radius + 6.0f;
                             const float dist_sq = Vec2::distanceSquared(candidate, site.position);
                             if (dist_sq >= safe_radius * safe_radius) {
                                 continue;
                             }
                             Vec2 away = candidate - site.position;
                             float length = away.length();
                             if (length <= 0.0001f) {
                                 away = site.position - base_->stockpileCenter();
                                 length = away.length();
                             }
                             if (length <= 0.0001f) {
                                 away = Vec2{1.0f, 0.0f};
                                 length = 1.0f;
                             }
                             candidate = clampToWorld(site.position + (away / length) * safe_radius, world.size());
                             adjusted = true;
                         }
                         if (!adjusted) {
                             break;
                         }
                     }
                     return clampToWorld(candidate, world.size());
                 };
                 const Worksite* transport_target = nullptr;
                 float transport_target_dist_sq = 0.0f;
                 if (worksite_ != nullptr) {
                     for (const auto& site : worksite_->sites()) {
                         if (!site.active || site.completed
                             || (site.stored_stones >= site.required_stones
                                 && site.stored_heavy_stones >= site.required_heavy_stones)) {
                             continue;
                         }
                         const float dist_sq = Vec2::distanceSquared(site.position, base_->stockpileCenter());
                         if (transport_target == nullptr || dist_sq < transport_target_dist_sq) {
                             transport_target = &site;
                             transport_target_dist_sq = dist_sq;
                         }
                     }
                 }
                 bool found_transport_position = false;
                 if (agents_ != nullptr) {
                     std::vector<Agent*> empty_protagonists;
                     for (auto* agent : agents_->agents()) {
                         if (agent != nullptr && agent->alive() && !agent->isCarrying() && agent->archetypeTag() == 0) {
                             empty_protagonists.push_back(agent);
                         }
                     }
                     std::vector<Agent*> directional_protagonists;
                     if (worksite_ != nullptr) {
                         for (auto* agent : empty_protagonists) {
                             for (const auto& site : worksite_->sites()) {
                                 if (site.active && !site.completed
                                     && (site.stored_stones < site.required_stones
                                         || site.stored_heavy_stones < site.required_heavy_stones)
                                     && Vec2::distanceSquared(agent->position(), site.position) <= 28.0f * 28.0f) {
                                     directional_protagonists.push_back(agent);
                                     break;
                                 }
                             }
                         }
                     }
                     const auto stage_near_formable_pair = [&](const std::vector<Agent*>& pool) {
                         const auto find_valid_anchor = [&](Vec2 midpoint, Vec2 first_pos, Vec2 second_pos, Vec2& resolved) {
                             const auto reachable = [&](Vec2 candidate) {
                                 const float first_dist = std::sqrt(Vec2::distanceSquared(first_pos, candidate));
                                 const float second_dist = std::sqrt(Vec2::distanceSquared(second_pos, candidate));
                                 return std::min(first_dist, second_dist) <= 4.5f
                                     && std::max(first_dist, second_dist) <= 7.0f;
                             };
                             const Vec2 projected = push_outside_active_worksites(midpoint);
                             if (valid_transport_position(projected) && reachable(projected)) {
                                 resolved = projected;
                                 return true;
                             }
                             // Pairs near the edge of the stockpile buffer often
                             // have a perfectly liftable position a meter or two
                             // away. Search a small local ring instead of
                             // discarding the whole synchronized opportunity.
                             for (float radius : {1.0f, 2.0f, 3.0f}) {
                                 for (int step = 0; step < 8; ++step) {
                                     const float angle = static_cast<float>(step) * 0.7853981634f;
                                     const Vec2 candidate = push_outside_active_worksites(
                                         projected + Vec2{std::cos(angle) * radius, std::sin(angle) * radius});
                                     if (valid_transport_position(candidate) && reachable(candidate)) {
                                         resolved = candidate;
                                         return true;
                                     }
                                 }
                             }
                             return false;
                         };
                         Vec2 best_anchor{};
                         float best_score = std::numeric_limits<float>::infinity();
                         bool found_pair = false;
                         for (auto* first : pool) {
                             for (auto* second : pool) {
                                 if (first == second) continue;
                                 const float pair_dist_sq = Vec2::distanceSquared(first->position(), second->position());
                                 if (pair_dist_sq > 6.0f * 6.0f) continue;
                                 const Vec2 midpoint = (first->position() + second->position()) * 0.5f;
                                 Vec2 anchor{};
                                 if (!find_valid_anchor(midpoint, first->position(), second->position(), anchor)) {
                                     continue;
                                 }
                                 const float first_dist = std::sqrt(Vec2::distanceSquared(first->position(), anchor));
                                 const float second_dist = std::sqrt(Vec2::distanceSquared(second->position(), anchor));
                                 const float near_dist = std::min(first_dist, second_dist);
                                 const float far_dist = std::max(first_dist, second_dist);
                                 // One carrier must be able to lift (5m) and the
                                 // other must remain inside the helper search radius.
                                 if (near_dist <= 4.5f && far_dist <= 7.0f) {
                                     float score = far_dist;
                                     if (heavy_outward_bias_ > 0.0f && transport_target != nullptr) {
                                         Vec2 outward = transport_target->position - base_->stockpileCenter();
                                         const float outward_len = outward.length();
                                         if (outward_len > 0.0001f) {
                                             outward /= outward_len;
                                             const Vec2 desired = transport_target->position
                                                 + outward * (transport_target->radius + 8.0f);
                                             const float outward_error = std::sqrt(Vec2::distanceSquared(anchor, desired));
                                             score += heavy_outward_bias_ * outward_error;
                                         }
                                     }
                                     if (score < best_score) {
                                         best_score = score;
                                         best_anchor = anchor;
                                         found_pair = true;
                                     }
                                 }
                             }
                         }
                         if (!found_pair) {
                             return false;
                         }
                         std::uniform_real_distribution<float> jitter(-0.5f, 0.5f);
                         for (int attempt = 0; attempt < 12 && !found_transport_position; ++attempt) {
                             const Vec2 candidate = attempt == 0
                                 ? best_anchor
                                 : push_outside_active_worksites(
                                     best_anchor + Vec2{jitter(rng_), jitter(rng_)});
                             if (valid_transport_position(candidate)) {
                                 spawn_position = candidate;
                                 found_transport_position = true;
                             }
                         }
                         return found_transport_position;
                     };

                     Vec2 best_centroid{};
                     std::size_t best_cluster_size = 0;
                     const auto find_best_cluster = [&](const std::vector<Agent*>& pool) {
                         best_cluster_size = 0;
                         for (auto* anchor : pool) {
                             Vec2 centroid = anchor->position();
                             std::size_t cluster_size = 1;
                             for (auto* peer : pool) {
                                 if (peer == anchor) continue;
                                 if (Vec2::distanceSquared(peer->position(), anchor->position()) <= 6.0f * 6.0f) {
                                     centroid += peer->position();
                                     ++cluster_size;
                                 }
                             }
                             if (cluster_size > best_cluster_size) {
                                 best_cluster_size = cluster_size;
                                 best_centroid = centroid / static_cast<float>(cluster_size);
                             }
                         }
                     };
                     if (!found_transport_position) {
                         found_transport_position = stage_near_formable_pair(directional_protagonists);
                     }
                     if (!found_transport_position) {
                         found_transport_position = stage_near_formable_pair(empty_protagonists);
                     }
                     if (!found_transport_position) {
                         // A heavy opportunity that cannot be lifted by the
                         // synchronized pair is not a transport curriculum
                         // opportunity at all. Leave the request pending for
                         // a later formation instead of spending it on a
                         // distant/random stone that teaches long anti-target
                         // dragging rather than cooperation.
                         return false;
                     }
                     if (!found_transport_position) {
                         find_best_cluster(directional_protagonists);
                         if (best_cluster_size < 2) {
                             find_best_cluster(empty_protagonists);
                         }
                         const bool use_cluster = best_cluster_size >= 2;
                         if (use_cluster) {
                             std::uniform_real_distribution<float> jitter(-1.5f, 1.5f);
                             for (int attempt = 0; attempt < 12 && !found_transport_position; ++attempt) {
                                 const Vec2 candidate = clampToWorld(
                                     best_centroid + Vec2{jitter(rng_), jitter(rng_)},
                                     world.size());
                                 if (valid_transport_position(candidate)) {
                                     spawn_position = candidate;
                                     found_transport_position = true;
                                 }
                             }
                         }
                     }
                 }
                 if (!found_transport_position && transport_target != nullptr) {
                     const Vec2 target_trail = transport_target->position - base_->stockpileCenter();
                     const float target_trail_len = target_trail.length();
                     Vec2 target_normal{0.0f, 1.0f};
                     if (target_trail_len > 0.0001f) {
                         target_normal = Vec2{-target_trail.y / target_trail_len, target_trail.x / target_trail_len};
                     }
                     std::uniform_real_distribution<float> target_progress_dist(0.35f, 0.70f);
                     std::uniform_real_distribution<float> target_lateral_dist(-2.5f, 2.5f);
                     for (int attempt = 0; attempt < 16 && !found_transport_position; ++attempt) {
                         const Vec2 candidate = clampToWorld(
                             base_->stockpileCenter() + target_trail * target_progress_dist(rng_)
                                 + target_normal * target_lateral_dist(rng_),
                             world.size());
                         if (valid_transport_position(candidate)) {
                             spawn_position = candidate;
                             found_transport_position = true;
                         }
                     }
                 }
                 for (int attempt = 0; attempt < 12 && !found_transport_position; ++attempt) {
                     const Vec2 candidate = clampToWorld(
                         base_->nestCenter() + assembly_trail * assembly_progress_dist(rng_) + assembly_normal * lateral_dist(rng_),
                         world.size());
                     if (valid_transport_position(candidate)) {
                         spawn_position = candidate;
                         found_transport_position = true;
                     }
                 }
                 if (!found_transport_position) {
                     // If the assembly trail is blocked by overlap rules, fall
                     // back to a ring around the nest social hub, then to any
                     // position, rather than leaving the heavy-stone request
                     // stuck at the front of the intervention queue.
                     std::uniform_real_distribution<float> angle_dist(0.0f, 6.28318530718f);
                     std::uniform_real_distribution<float> ring_dist(4.0f, 8.0f);
                     for (int attempt = 0; attempt < 24 && !found_transport_position; ++attempt) {
                         const float angle = angle_dist(rng_);
                         const float ring = ring_dist(rng_);
                         const Vec2 candidate = clampToWorld(
                             base_->nestCenter() + Vec2{std::cos(angle) * ring, std::sin(angle) * ring},
                             world.size());
                         if (valid_transport_position(candidate)) {
                             spawn_position = candidate;
                             found_transport_position = true;
                         }
                     }
                 }
                 if (!found_transport_position) {
                     std::uniform_real_distribution<float> x_dist(1.0f, std::max(1.0f, world.size().x - 1.0f));
                     std::uniform_real_distribution<float> y_dist(1.0f, std::max(1.0f, world.size().y - 1.0f));
                     for (int attempt = 0; attempt < 64 && !found_transport_position; ++attempt) {
                         const Vec2 candidate{x_dist(rng_), y_dist(rng_)};
                         if (valid_transport_position(candidate)) {
                             spawn_position = candidate;
                             found_transport_position = true;
                         }
                     }
                 }
                 if (!found_transport_position) {
                     return false;
                 }
             } else {
                 const Vec2 trail_start = base_->nestCenter();
                 const Vec2 trail_end = base_->stockpileCenter();
                const Vec2 trail = trail_end - trail_start;
                const float trail_len = trail.length();
                Vec2 trail_normal{0.0f, 1.0f};
                if (trail_len > 0.0001f) {
                    trail_normal = Vec2{-trail.y / trail_len, trail.x / trail_len};
                }
                std::uniform_real_distribution<float> progress_dist(0.35f, 0.88f);
                std::uniform_real_distribution<float> jitter_dist(-3.5f, 3.5f);
                spawn_position = trail_start + trail * progress_dist(rng_) + trail_normal * jitter_dist(rng_);
            }
            object->type = ObjectType::Stone;
            object->heavy = heavy;
            object->mass = object->heavy ? 5.0f : 1.6f;
            object->carriers_required = object->heavy ? std::size_t(2) : std::size_t(1);
            object->carried = false;
            object->velocity = kZeroVec2;
            object->pos = keepOutsideStockpile(*base_, spawn_position, world.size());
            return true;
        }
    }

    return false;
}

}  // namespace neuro::routes::protagonist
