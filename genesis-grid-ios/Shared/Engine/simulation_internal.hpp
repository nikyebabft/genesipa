#pragma once

#include "simulation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>

namespace genesis::detail {

constexpr float kReferenceStepSeconds = 0.1f;

struct RuleBonuses {
    float growth = 0.0f;
    float battle = 0.0f;
    float defense = 0.0f;
    float survival = 0.0f;
    float mutation = 0.0f;
};

struct UniqueSpeciesCounts {
    std::array<int, 8> ids{};
    std::array<int, 8> counts{};
    int used = 0;

    void Add(int speciesId) {
        for (int i = 0; i < used; ++i) {
            if (ids[i] == speciesId) {
                counts[i] += 1;
                return;
            }
        }
        if (used < static_cast<int>(ids.size())) {
            ids[used] = speciesId;
            counts[used] = 1;
            used += 1;
        }
    }
};

struct Neighborhood {
    int friends = 0;
    int enemies = 0;
    int allies = 0;
    int empty = 0;
    int edgeDistance = 0;
    float resource = 0.0f;
    UniqueSpeciesCounts speciesCounts;
};

inline float Clamp01(float value) {
    return std::clamp(value, 0.0f, 1.0f);
}

inline float Lerp(float a, float b, float t) {
    return a + (b - a) * Clamp01(t);
}

inline float StepScale(float dtSeconds) {
    return std::clamp(dtSeconds / kReferenceStepSeconds, 0.0f, 8.0f);
}

inline float ScaleProbability(float probability, float dtSeconds) {
    probability = Clamp01(probability);
    const float scale = StepScale(dtSeconds);
    if (probability <= 0.0f || scale <= 0.0f) {
        return 0.0f;
    }
    if (probability >= 1.0f) {
        return 1.0f;
    }
    return 1.0f - std::pow(1.0f - probability, scale);
}

inline uint64_t Hash64(uint64_t value) {
    value += 0x9E3779B97F4A7C15ull;
    value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ull;
    value = (value ^ (value >> 27)) * 0x94D049BB133111EBull;
    return value ^ (value >> 31);
}

inline int StochasticScaledInt(float baseDelta, float dtSeconds, uint64_t salt) {
    const float scaled = baseDelta * StepScale(dtSeconds);
    if (std::fabs(scaled) < 0.0001f) {
        return 0;
    }
    const float magnitude = std::fabs(scaled);
    int whole = static_cast<int>(std::floor(magnitude));
    const float fraction = magnitude - static_cast<float>(whole);
    const float roll = static_cast<float>((Hash64(salt) & 0xFFFFu) / 65535.0);
    if (roll < fraction) {
        whole += 1;
    }
    return scaled < 0.0f ? -whole : whole;
}

inline uint32_t PackColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return (static_cast<uint32_t>(r) << 24) | (static_cast<uint32_t>(g) << 16) |
           (static_cast<uint32_t>(b) << 8) | static_cast<uint32_t>(a);
}

inline uint32_t ColorShift(uint32_t color, int delta) {
    auto shiftChannel = [delta](uint32_t value) -> uint8_t {
        return static_cast<uint8_t>(std::clamp(static_cast<int>(value) + delta, 0, 255));
    };

    const uint8_t r = shiftChannel((color >> 24) & 0xFF);
    const uint8_t g = shiftChannel((color >> 16) & 0xFF);
    const uint8_t b = shiftChannel((color >> 8) & 0xFF);
    const uint8_t a = static_cast<uint8_t>(color & 0xFF);
    return PackColor(r, g, b, a);
}

inline std::string BuildLineageName(const std::string& root, uint64_t salt, int generation) {
    static const std::array<const char*, 18> adjectives = {"Nova", "Ember", "Moss", "Apex", "Cinder", "Aether", "Drift", "Iron", "Lumen",
                                                            "Dusk", "Quartz", "Sable", "Halo", "Rift", "Tidal", "Bloom", "Obsidian", "Thorn"};
    static const std::array<const char*, 18> nouns = {"Kindred", "Choir", "Bloom", "League", "Host", "Weave", "Pulse", "Strain", "Accord",
                                                      "Veil", "March", "Swarm", "Current", "Mantle", "Crest", "Forge", "Drift", "Crown"};
    const auto adjective = adjectives[Hash64(salt) % adjectives.size()];
    const auto noun = nouns[Hash64(salt + 17) % nouns.size()];
    return root + " " + adjective + " " + noun + " G" + std::to_string(std::max(1, generation + 1));
}

inline Lifeform MakeLifeformPreset(int id,
                                   const std::string& name,
                                   uint32_t primary,
                                   uint32_t accent,
                                   float growth,
                                   float decay,
                                   float battle,
                                   float defense,
                                   float aggression,
                                   float expansion) {
    Lifeform lifeform;
    lifeform.id = id;
    lifeform.name = name;
    lifeform.primaryColor = primary;
    lifeform.accentColor = accent;
    lifeform.growthRate = growth;
    lifeform.decayRate = decay;
    lifeform.battleRate = battle;
    lifeform.defense = defense;
    lifeform.aggression = aggression;
    lifeform.expansionBias = expansion;
    lifeform.rules = {
        GeneticRule{.label = "Frontline Momentum", .minFriendly = 2, .maxFriendly = 8, .minEnemies = 1, .maxEnemies = 8, .minEmpty = 1, .minAllies = 0, .minAge = 0, .maxEdgeProximity = 8, .minResource = 0.0f, .growthBonus = 0.06f, .battleBonus = 0.10f, .defenseBonus = 0.03f, .survivalBonus = 0.02f, .mutationBonus = 0.03f},
        GeneticRule{.label = "Territory Stability", .minFriendly = 4, .maxFriendly = 8, .minEnemies = 0, .maxEnemies = 2, .minEmpty = 0, .minAllies = 0, .minAge = 5, .maxEdgeProximity = 8, .minResource = 0.0f, .growthBonus = 0.02f, .battleBonus = 0.02f, .defenseBonus = 0.12f, .survivalBonus = 0.12f, .mutationBonus = -0.02f},
        GeneticRule{.label = "Stress Mutation", .minFriendly = 0, .maxFriendly = 4, .minEnemies = 2, .maxEnemies = 8, .minEmpty = 0, .minAllies = 0, .minAge = 2, .maxEdgeProximity = 8, .minResource = 0.0f, .growthBonus = 0.00f, .battleBonus = 0.05f, .defenseBonus = 0.00f, .survivalBonus = -0.02f, .mutationBonus = 0.20f},
    };
    return lifeform;
}

inline bool IsAllied(const Lifeform& source, int otherId) {
    return otherId >= 0 && otherId < static_cast<int>(source.hostility.size()) &&
           DecodeRelationState(source.hostility[otherId]) == RelationState::Allied;
}

inline float ResourceMatch(const Lifeform& lifeform, float resource) {
    const float tolerance = std::max(0.05f, lifeform.resourceTolerance);
    const float distance = std::fabs(resource - lifeform.preferredResource);
    return Clamp01(1.0f - distance / tolerance);
}

inline float EffectiveStrength(const Lifeform& lifeform) {
    return std::clamp(lifeform.strength, 0.01f, 100.0f);
}

inline RuleBonuses AccumulateBonuses(const Lifeform& lifeform, const Neighborhood& info, int cellAge) {
    RuleBonuses bonuses;
    for (const auto& rule : lifeform.rules) {
        if (info.friends < rule.minFriendly || info.friends > rule.maxFriendly) {
            continue;
        }
        if (info.enemies < rule.minEnemies || info.enemies > rule.maxEnemies) {
            continue;
        }
        if (info.empty < rule.minEmpty || info.allies < rule.minAllies || cellAge < rule.minAge) {
            continue;
        }
        if (info.edgeDistance > rule.maxEdgeProximity || info.resource < rule.minResource) {
            continue;
        }
        bonuses.growth += rule.growthBonus;
        bonuses.battle += rule.battleBonus;
        bonuses.defense += rule.defenseBonus;
        bonuses.survival += rule.survivalBonus;
        bonuses.mutation += rule.mutationBonus;
    }
    return bonuses;
}

void ParallelForRows(int rowCount, int requestedThreads, const std::function<void(int, int, int)>& fn);

}  // namespace genesis::detail
