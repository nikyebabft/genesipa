#include "simulation_internal.hpp"

#include <atomic>
#include <mutex>

namespace genesis {

using detail::AccumulateBonuses;
using detail::Clamp01;
using detail::EffectiveStrength;
using detail::Lerp;
using detail::Neighborhood;
using detail::ParallelForRows;
using detail::ResourceMatch;
using detail::RuleBonuses;
using detail::ScaleProbability;
using detail::StochasticScaledInt;

void World::RunConflictAndDecayPass(const RuntimeSettings& settings, float dtSeconds) {
    workB_ = workA_;
    std::atomic<int> deaths{0};
    std::atomic<int> battles{0};
    std::mutex flashMutex;
    std::vector<BattleFlash> newFlashes;
    std::vector<int> candidateIndices = activeIndices_;
    candidateIndices.reserve(activeIndices_.size() + frontierIndices_.size());
    for (int index : frontierIndices_) {
        if (workA_[index].species != kEmptySpecies) {
            candidateIndices.push_back(index);
        }
    }
    const int candidateCount = static_cast<int>(candidateIndices.size());
    if (candidateCount == 0) {
        metrics_.deathsThisTick = 0;
        metrics_.battlesThisTick = 0;
        return;
    }

    ParallelForRows(candidateCount, settings.workerThreads, [&](int begin, int end, int worker) {
        std::vector<BattleFlash> localFlashes;
        localFlashes.reserve(96);
        const uint64_t saltBase = stepSerial_ * 0xCBF29CE484222325ull + static_cast<uint64_t>(worker * 127 + 91);

        for (int ii = begin; ii < end; ++ii) {
            const int index = candidateIndices[ii];
            const int x = index % setup_.width;
            const int y = index / setup_.width;
            const CellState& current = workA_[index];
            if (current.species == kEmptySpecies) {
                continue;
            }

            const Lifeform* defender = GetLifeform(current.species);
            if (defender == nullptr) {
                workB_[index] = CellState{};
                continue;
            }

            Neighborhood info;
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
                        info.empty += 1;
                        continue;
                    }

                    const CellState& neighbor = workA_[IndexOf(nx, ny)];
                    if (neighbor.species == kEmptySpecies) {
                        info.empty += 1;
                        continue;
                    }
                    info.speciesCounts.Add(neighbor.species);
                    if (neighbor.species == current.species) {
                        info.friends += 1;
                    } else {
                        const Lifeform* neighborLifeform = GetLifeform(neighbor.species);
                        if (neighborLifeform != nullptr &&
                            ResolvePairRelationState(*defender, current.species, *neighborLifeform, neighbor.species) == RelationState::Allied) {
                            info.allies += 1;
                        } else {
                            info.enemies += 1;
                        }
                    }
                }
            }

            const RuleBonuses defenderBonuses = AccumulateBonuses(*defender, info, current.age);
            const float resourceFit = ResourceMatch(*defender, info.resource);
            auto speciesStrength = [&](int speciesId, float localResourceFit) -> float {
                if (settings.strengthFactor <= 0.001f || speciesId < 0 || speciesId >= static_cast<int>(metrics_.reports.size())) {
                    return 1.0f;
                }
                float strongestControl = 0.0001f;
                for (const auto& report : metrics_.reports) {
                    strongestControl = std::max(strongestControl, report.control);
                }
                const auto& report = metrics_.reports[speciesId];
                const float territoryTerm = std::clamp(0.12f + std::sqrt(std::max(0.0f, report.control) / strongestControl) * 0.88f, 0.12f, 1.0f);
                const float resourceTerm = std::clamp(0.20f + localResourceFit * 0.80f, 0.20f, 1.0f);
                const float combined = territoryTerm * resourceTerm;
                return Lerp(1.0f, combined, std::clamp(settings.strengthFactor, 0.0f, 1.0f));
            };
            const float defenderStrength = speciesStrength(current.species, resourceFit);

            int bestAttacker = kEmptySpecies;
            float bestAttackScore = 0.0f;

            if (defender->battleEnabled) {
                for (int i = 0; i < info.speciesCounts.used; ++i) {
                    const int candidateId = info.speciesCounts.ids[i];
                    if (candidateId == current.species) {
                        continue;
                    }
                    const Lifeform* attacker = GetLifeform(candidateId);
                    if (attacker == nullptr || !attacker->battleEnabled) {
                        continue;
                    }

                    const RelationState relation = ResolvePairRelationState(*attacker, candidateId, *defender, current.species);
                    if (relation == RelationState::Allied) {
                        continue;
                    }
                    const float hostilityBias =
                        relation == RelationState::War ? 1.0f : (relation == RelationState::Enemy ? 0.58f : 0.08f);
                    const float encirclement = info.speciesCounts.counts[i] * attacker->encirclementBonus * 0.12f;
                    const float attackRoll = Roll01(x, y, saltBase + static_cast<uint64_t>(candidateId * 509 + i), settings);
                    const float attackerStrength = speciesStrength(candidateId, ResourceMatch(*attacker, info.resource)) * EffectiveStrength(*attacker);
                    float attackScore = attacker->battleRate + attacker->aggression * 0.65f + hostilityBias * 0.55f;
                    attackScore += encirclement + info.speciesCounts.counts[i] * 0.08f + attackRoll * 0.18f;
                    attackScore *= attackerStrength;
                    if (attackScore > bestAttackScore) {
                        bestAttackScore = attackScore;
                        bestAttacker = candidateId;
                    }
                }
            }

            const float defenseScore =
                (defender->defense * 0.65f + defenderBonuses.defense + info.friends * 0.12f + info.allies * 0.06f + resourceFit * 0.20f) *
                (defenderStrength * EffectiveStrength(*defender));
            const float pressureMargin = bestAttackScore - defenseScore;

            if (bestAttacker != kEmptySpecies && pressureMargin > 0.0f) {
                const float contest = bestAttackScore / std::max(0.001f, bestAttackScore + defenseScore);
                if (Roll01(x, y, saltBase + 0xBEEF + static_cast<uint64_t>(bestAttacker * 17), settings) < ScaleProbability(contest, dtSeconds)) {
                    workB_[index].species = static_cast<int16_t>(bestAttacker);
                    workB_[index].age = 0;
                    workB_[index].memory = 240;
                    battles.fetch_add(1, std::memory_order_relaxed);
                    const Lifeform* attacker = GetLifeform(bestAttacker);
                    if (attacker != nullptr) {
                        localFlashes.push_back(BattleFlash{.x = x, .y = y, .ttl = 0.40f, .color = attacker->primaryColor});
                    }
                    continue;
                }
            }

            const float isolationPenalty = info.friends == 0 ? 0.045f : 0.0f;
            const float crowdPenalty = std::max(0, info.friends - 5) * 0.018f;
            const float enemyPressure = std::max(0, info.enemies - info.friends) * 0.015f;
            const float mismatchPenalty = (1.0f - resourceFit) * 0.055f;
            float deathRisk = defender->decayRate + isolationPenalty + crowdPenalty + enemyPressure + mismatchPenalty;
            deathRisk -= defenderBonuses.survival * 0.08f;
            deathRisk -= info.friends * defender->pressureBonus * 0.01f;
            deathRisk += (1.0f - defenderStrength) * 0.09f;
            deathRisk = Clamp01(deathRisk);

            if (Roll01(x, y, saltBase + 0xD00D, settings) < ScaleProbability(deathRisk, dtSeconds)) {
                workB_[index] = CellState{};
                deaths.fetch_add(1, std::memory_order_relaxed);
            } else {
                const int ageGain = std::max(0, StochasticScaledInt(1.0f, dtSeconds, saltBase + 0xA61u + static_cast<uint64_t>(index)));
                const int memoryDelta = StochasticScaledInt(static_cast<float>(-2 + info.friends * 3), dtSeconds, saltBase + 0xB71u + static_cast<uint64_t>(index));
                workB_[index].age = static_cast<uint8_t>(std::clamp(static_cast<int>(current.age) + ageGain, 0, 255));
                workB_[index].memory = static_cast<uint8_t>(std::clamp(static_cast<int>(current.memory) + memoryDelta, 0, 255));
            }
        }

        if (!localFlashes.empty()) {
            std::scoped_lock lock(flashMutex);
            newFlashes.insert(newFlashes.end(), localFlashes.begin(), localFlashes.end());
        }
    });

    metrics_.deathsThisTick = deaths.load(std::memory_order_relaxed);
    metrics_.battlesThisTick = battles.load(std::memory_order_relaxed);
    if (!newFlashes.empty()) {
        battleFlashes_.insert(battleFlashes_.end(), newFlashes.begin(), newFlashes.end());
        if (battleFlashes_.size() > 600) {
            battleFlashes_.erase(battleFlashes_.begin(), battleFlashes_.begin() + static_cast<long long>(battleFlashes_.size() - 600));
        }
    }
}

}  // namespace genesis
