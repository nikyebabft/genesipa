#include "simulation_internal.hpp"

#include <algorithm>
#include <mutex>

namespace genesis {

using detail::AccumulateBonuses;
using detail::BuildLineageName;
using detail::Clamp01;
using detail::ColorShift;
using detail::Hash64;
using detail::Lerp;
using detail::Neighborhood;
using detail::ParallelForRows;
using detail::ResourceMatch;
using detail::RuleBonuses;
using detail::ScaleProbability;

int World::CreateMutationVariant(int parentSlot, float stress, float dominance, uint64_t salt) {
    const Lifeform* parent = GetLifeform(parentSlot);
    if (parent == nullptr || static_cast<int>(lifeforms_.size()) >= kMaxSpecies) {
        return -1;
    }

    const float change = 0.06f + stress * 0.10f + dominance * 0.04f;
    auto mutate = [&](float value, float minValue, float maxValue, int stream) -> float {
        const float roll = static_cast<float>((Hash64(salt + static_cast<uint64_t>(stream * 97)) & 0xFFFFu) / 65535.0);
        const float signedRoll = roll * 2.0f - 1.0f;
        return std::clamp(value + signedRoll * change, minValue, maxValue);
    };

    Lifeform variant = *parent;
    variant.id = AllocateLifeformId();
    variant.parentId = parent->id;
    variant.generation = parent->generation + 1;
    variant.name = BuildLineageName(parent->name, salt, variant.generation);
    variant.primaryColor = ColorShift(parent->primaryColor, static_cast<int>((Hash64(salt) % 33) - 16));
    variant.accentColor = ColorShift(parent->accentColor, static_cast<int>((Hash64(salt + 17) % 29) - 14));
    variant.growthRate = mutate(parent->growthRate, 0.02f, 0.95f, 1);
    variant.decayRate = mutate(parent->decayRate, 0.001f, 0.25f, 2);
    variant.battleRate = mutate(parent->battleRate, 0.0f, 1.0f, 3);
    variant.defense = mutate(parent->defense, 0.15f, 5.0f, 4);
    variant.aggression = mutate(parent->aggression, 0.0f, 1.0f, 5);
    variant.expansionBias = mutate(parent->expansionBias, 0.0f, 1.0f, 6);
    variant.strength = mutate(parent->strength, 0.01f, 100.0f, 7);
    variant.preferredResource = mutate(parent->preferredResource, 0.0f, 1.0f, 8);
    variant.resourceTolerance = mutate(parent->resourceTolerance, 0.08f, 1.0f, 9);
    variant.pressureBonus = mutate(parent->pressureBonus, 0.0f, 1.5f, 10);
    variant.encirclementBonus = mutate(parent->encirclementBonus, 0.0f, 1.5f, 11);
    variant.mutation.rateMin = mutate(parent->mutation.rateMin, 0.0001f, 0.09f, 12);
    variant.mutation.rateMax = mutate(parent->mutation.rateMax, 0.0010f, 0.20f, 13);
    variant.mutation.stability = mutate(parent->mutation.stability, 0.05f, 0.99f, 14);

    for (size_t i = 0; i < variant.rules.size(); ++i) {
        auto& rule = variant.rules[i];
        rule.growthBonus = mutate(rule.growthBonus, -0.25f, 0.40f, static_cast<int>(20 + i));
        rule.battleBonus = mutate(rule.battleBonus, -0.25f, 0.40f, static_cast<int>(30 + i));
        rule.defenseBonus = mutate(rule.defenseBonus, -0.25f, 0.40f, static_cast<int>(40 + i));
        rule.survivalBonus = mutate(rule.survivalBonus, -0.25f, 0.40f, static_cast<int>(50 + i));
        rule.mutationBonus = mutate(rule.mutationBonus, -0.20f, 0.50f, static_cast<int>(60 + i));
    }

    const int variantSlot = static_cast<int>(lifeforms_.size());
    variant = SanitizeLifeform(variant, variantSlot + 1, variantSlot);
    lifeforms_.push_back(variant);
    EnsureRelationshipMatrix();
    Lifeform& created = lifeforms_.back();
    for (size_t i = 0; i < parent->hostility.size() && i < created.hostility.size(); ++i) {
        created.hostility[i] = SanitizeRelationValue(parent->hostility[i]);
    }
    for (int slot = 0; slot < variantSlot; ++slot) {
        auto& other = lifeforms_[slot];
        const float inherited =
            parentSlot < static_cast<int>(other.hostility.size()) ? other.hostility[parentSlot] : RelationStateValue(RelationState::Neutral);
        other.hostility[variantSlot] = SanitizeRelationValue(inherited);
        created.hostility[slot] =
            slot < static_cast<int>(parent->hostility.size()) ? SanitizeRelationValue(parent->hostility[slot])
                                                              : RelationStateValue(RelationState::Neutral);
    }
    created.hostility[variantSlot] = RelationStateValue(RelationState::Allied);
    return variantSlot;
}

void World::RunMutationAndConsolidationPass(const RuntimeSettings& settings, float dtSeconds) {
    cells_ = workB_;
    std::mutex mutationMutex;
    std::vector<MutationRequest> requests;
    std::vector<int> candidateIndices = activeIndices_;
    candidateIndices.insert(candidateIndices.end(), frontierIndices_.begin(), frontierIndices_.end());
    std::sort(candidateIndices.begin(), candidateIndices.end());
    candidateIndices.erase(std::unique(candidateIndices.begin(), candidateIndices.end()), candidateIndices.end());
    const int candidateCount = static_cast<int>(candidateIndices.size());
    if (candidateCount == 0) {
        metrics_.mutationsThisTick = 0;
        return;
    }

    ParallelForRows(candidateCount, settings.workerThreads, [&](int begin, int end, int worker) {
        std::vector<MutationRequest> localRequests;
        localRequests.reserve(64);
        const uint64_t saltBase = stepSerial_ * 0x9E3779B97F4A7C15ull + static_cast<uint64_t>(worker * 4099 + 13);

        for (int ii = begin; ii < end; ++ii) {
            const int index = candidateIndices[ii];
            const int x = index % setup_.width;
            const int y = index / setup_.width;
            CellState& cell = cells_[index];

            Neighborhood info;
            auto gatherCounts = [&](int perspectiveSpecies) {
                info = Neighborhood{};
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
                        const CellState& neighbor = workB_[IndexOf(nx, ny)];
                        if (neighbor.species == kEmptySpecies) {
                            info.empty += 1;
                            continue;
                        }
                        info.speciesCounts.Add(neighbor.species);
                        if (neighbor.species == perspectiveSpecies) {
                            info.friends += 1;
                        } else {
                            const Lifeform* perspective = GetLifeform(perspectiveSpecies);
                            const Lifeform* neighborLifeform = GetLifeform(neighbor.species);
                            if (perspective != nullptr && neighborLifeform != nullptr &&
                                ResolvePairRelationState(*perspective, perspectiveSpecies, *neighborLifeform, neighbor.species) == RelationState::Allied) {
                                info.allies += 1;
                            } else {
                                info.enemies += 1;
                            }
                        }
                    }
                }
            };

            if (cell.species == kEmptySpecies) {
                gatherCounts(0);
                int dominantSpecies = kEmptySpecies;
                int dominantCount = 0;
                for (int i = 0; i < info.speciesCounts.used; ++i) {
                    if (info.speciesCounts.counts[i] > dominantCount) {
                        dominantCount = info.speciesCounts.counts[i];
                        dominantSpecies = info.speciesCounts.ids[i];
                    }
                }
                if (dominantSpecies != kEmptySpecies && dominantCount >= 4 && info.enemies <= 1 &&
                    Roll01(x, y, saltBase + static_cast<uint64_t>(dominantSpecies * 191), settings) < ScaleProbability(0.90f, dtSeconds)) {
                    cell.species = static_cast<int16_t>(dominantSpecies);
                    cell.age = 0;
                    cell.memory = 60;
                }
                continue;
            }

            gatherCounts(cell.species);
            const Lifeform* lifeform = GetLifeform(cell.species);
            if (lifeform == nullptr || !settings.autoMutation || !settings.allowMutationVariants) {
                continue;
            }
            const RuleBonuses bonuses = AccumulateBonuses(*lifeform, info, cell.age);
            const float neighborhoodTotal = static_cast<float>(std::max(1, info.friends + info.allies + info.enemies));
            const float stress = info.enemies / neighborhoodTotal;
            const float dominance = Clamp01((info.friends + info.allies) / neighborhoodTotal);
            const float ruleBias = Clamp01(0.5f + bonuses.mutation);
            const float triggerBlend =
                Clamp01((stress - lifeform->mutation.stressTrigger) * 1.4f + (dominance - lifeform->mutation.dominanceTrigger) * 0.9f + ruleBias * 0.2f);
            const float mutationChance =
                Lerp(lifeform->mutation.rateMin, lifeform->mutation.rateMax, triggerBlend) * Clamp01(1.1f - lifeform->mutation.stability) *
                std::clamp(settings.mutationDriftScale, 0.0f, 1.0f);

            if (triggerBlend > 0.05f &&
                Roll01(x, y, saltBase + 0xFACE + static_cast<uint64_t>(cell.species * 11), settings) < ScaleProbability(mutationChance, dtSeconds)) {
                localRequests.push_back(MutationRequest{
                    .index = index,
                    .parentSpecies = cell.species,
                    .stress = stress,
                    .dominance = dominance,
                    .salt = Hash64(saltBase + static_cast<uint64_t>(index * 7 + cell.memory)),
                });
            }
        }

        if (!localRequests.empty()) {
            std::scoped_lock lock(mutationMutex);
            requests.insert(requests.end(), localRequests.begin(), localRequests.end());
        }
    });

    metrics_.mutationsThisTick = 0;
    const int hardLimit = std::max(0, std::min(settings.maxMutationVariantsPerTick, settings.maxDynamicLifeforms - static_cast<int>(lifeforms_.size())));
    if (hardLimit >= 0 && static_cast<int>(requests.size()) > hardLimit) {
        requests.resize(hardLimit);
    }
    for (const auto& request : requests) {
        if (static_cast<int>(lifeforms_.size()) >= std::min(kMaxSpecies, settings.maxDynamicLifeforms)) {
            break;
        }
        if (request.index < 0 || request.index >= static_cast<int>(cells_.size()) || cells_[request.index].species != request.parentSpecies) {
            continue;
        }
        const int variantId = CreateMutationVariant(request.parentSpecies, request.stress, request.dominance, request.salt);
        if (variantId >= 0) {
            cells_[request.index].species = static_cast<int16_t>(variantId);
            cells_[request.index].age = 0;
            cells_[request.index].memory = 255;
            metrics_.mutationsThisTick += 1;
        }
    }
    metrics_.totalVariants = 0;
    for (const auto& lifeform : lifeforms_) {
        if (lifeform.generation > 0 || lifeform.parentId >= 0) {
            metrics_.totalVariants += 1;
        }
    }
}

}  // namespace genesis
