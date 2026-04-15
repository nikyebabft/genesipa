#include "simulation_internal.hpp"

#include <atomic>

namespace genesis {

using detail::AccumulateBonuses;
using detail::Clamp01;
using detail::EffectiveStrength;
using detail::Neighborhood;
using detail::ParallelForRows;
using detail::ResourceMatch;
using detail::RuleBonuses;
using detail::ScaleProbability;
using detail::UniqueSpeciesCounts;

void World::RunGrowthPass(const RuntimeSettings& settings, float dtSeconds) {
    workA_ = cells_;
    std::atomic<int> births{0};
    const int frontierCount = static_cast<int>(frontierIndices_.size());
    if (frontierCount == 0) {
        metrics_.birthsThisTick = 0;
        return;
    }

    ParallelForRows(frontierCount, settings.workerThreads, [&](int begin, int end, int worker) {
        const uint64_t saltBase = stepSerial_ * 0x100000001B3ull + static_cast<uint64_t>(worker * 97 + 17);
        for (int fi = begin; fi < end; ++fi) {
            const int index = frontierIndices_[fi];
            const int x = index % setup_.width;
            const int y = index / setup_.width;

            UniqueSpeciesCounts candidates;
            int emptyNeighbors = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    if (dx == 0 && dy == 0) {
                        continue;
                    }
                    const int nx = x + dx;
                    const int ny = y + dy;
                    if (!InBounds(nx, ny)) {
                        emptyNeighbors += 1;
                        continue;
                    }
                    const CellState& neighbor = cells_[IndexOf(nx, ny)];
                    if (neighbor.species == kEmptySpecies) {
                        emptyNeighbors += 1;
                        continue;
                    }
                    candidates.Add(neighbor.species);
                }
            }

            int bestSpecies = kEmptySpecies;
            float bestScore = 0.0f;
            for (int i = 0; i < candidates.used; ++i) {
                const int candidateId = candidates.ids[i];
                const Lifeform* lifeform = GetLifeform(candidateId);
                if (lifeform == nullptr) {
                    continue;
                }

                Neighborhood info;
                info.empty = emptyNeighbors;
                info.resource = ResourceAt(x, y);
                info.edgeDistance = std::min(std::min(x, setup_.width - 1 - x), std::min(y, setup_.height - 1 - y));
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (dx == 0 && dy == 0) {
                            continue;
                        }
                        const int nx = x + dx;
                        const int ny = y + dy;
                        if (!InBounds(nx, ny)) {
                            continue;
                        }
                        const CellState& neighbor = cells_[IndexOf(nx, ny)];
                        if (neighbor.species == kEmptySpecies) {
                            continue;
                        }
                        if (neighbor.species == candidateId) {
                            info.friends += 1;
                        } else {
                            const Lifeform* neighborLifeform = GetLifeform(neighbor.species);
                            if (neighborLifeform != nullptr &&
                                ResolvePairRelationState(*lifeform, candidateId, *neighborLifeform, neighbor.species) == RelationState::Allied) {
                                info.allies += 1;
                            } else {
                                info.enemies += 1;
                            }
                        }
                    }
                }

                const RuleBonuses bonuses = AccumulateBonuses(*lifeform, info, 0);
                float score = lifeform->growthRate + bonuses.growth + lifeform->expansionBias * 0.25f;
                score += info.friends * 0.12f + info.allies * 0.04f;
                score += (info.friends + info.allies) * lifeform->pressureBonus * 0.05f;
                score += ResourceMatch(*lifeform, info.resource) * 0.15f;
                score -= info.enemies * (0.04f - lifeform->aggression * 0.02f);
                score += std::min(0.06f, candidates.counts[i] * 0.015f);
                score *= EffectiveStrength(*lifeform);

                const float threshold = Roll01(x, y, saltBase + static_cast<uint64_t>(candidateId * 31 + i), settings);
                if (score > bestScore && threshold < ScaleProbability(Clamp01(score), dtSeconds)) {
                    bestScore = score;
                    bestSpecies = candidateId;
                }
            }

            if (bestSpecies != kEmptySpecies) {
                workA_[index].species = static_cast<int16_t>(bestSpecies);
                workA_[index].age = 0;
                workA_[index].memory = 70;
                births.fetch_add(1, std::memory_order_relaxed);
            }
        }
    });

    metrics_.birthsThisTick = births.load(std::memory_order_relaxed);
}

}  // namespace genesis
