#pragma once

#include "core/types/Aliases.h"

namespace neuro {

// Process-local monotonic genome id allocator. Evolution implementations and
// in-world reproduction both use this so ids remain unique across species,
// episodes, and generations within a runtime process.
GenomeId allocateRuntimeGenomeId();
void ensureRuntimeGenomeIdAtLeast(GenomeId id);

}  // namespace neuro
