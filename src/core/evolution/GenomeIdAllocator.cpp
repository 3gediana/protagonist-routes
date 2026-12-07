#include "core/evolution/GenomeIdAllocator.h"

#include <atomic>

namespace neuro {

namespace {
std::atomic<std::uint64_t> next_runtime_genome_id{1'000'000'000ULL};
}

GenomeId allocateRuntimeGenomeId() {
    return GenomeId{next_runtime_genome_id.fetch_add(1, std::memory_order_relaxed)};
}

void ensureRuntimeGenomeIdAtLeast(GenomeId id) {
    std::uint64_t current = next_runtime_genome_id.load(std::memory_order_relaxed);
    while (current < id.value
           && !next_runtime_genome_id.compare_exchange_weak(current, id.value, std::memory_order_relaxed)) {
    }
}

}  // namespace neuro
