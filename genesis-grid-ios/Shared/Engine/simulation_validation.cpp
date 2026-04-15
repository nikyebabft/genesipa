#include "simulation.hpp"

#include <algorithm>

namespace genesis {

namespace {

std::string ClampSerializedString(const std::string& value) {
    if (value.size() <= kMaxSerializedStringBytes) {
        return value;
    }
    return value.substr(0, kMaxSerializedStringBytes);
}

}  // namespace

GeneticRule SanitizeGeneticRule(const GeneticRule& source) {
    GeneticRule rule = source;
    rule.label = ClampSerializedString(rule.label);
    rule.minFriendly = std::clamp(rule.minFriendly, 0, 8);
    rule.maxFriendly = std::clamp(rule.maxFriendly, 0, 8);
    if (rule.maxFriendly < rule.minFriendly) {
        std::swap(rule.maxFriendly, rule.minFriendly);
    }
    rule.minEnemies = std::clamp(rule.minEnemies, 0, 8);
    rule.maxEnemies = std::clamp(rule.maxEnemies, 0, 8);
    if (rule.maxEnemies < rule.minEnemies) {
        std::swap(rule.maxEnemies, rule.minEnemies);
    }
    rule.minEmpty = std::clamp(rule.minEmpty, 0, 8);
    rule.minAllies = std::clamp(rule.minAllies, 0, 8);
    rule.minAge = std::clamp(rule.minAge, 0, 255);
    rule.maxEdgeProximity = std::clamp(rule.maxEdgeProximity, 0, 255);
    rule.minResource = std::clamp(rule.minResource, 0.0f, 1.0f);
    rule.growthBonus = std::clamp(rule.growthBonus, -0.25f, 0.40f);
    rule.battleBonus = std::clamp(rule.battleBonus, -0.25f, 0.40f);
    rule.defenseBonus = std::clamp(rule.defenseBonus, -0.25f, 0.40f);
    rule.survivalBonus = std::clamp(rule.survivalBonus, -0.25f, 0.40f);
    rule.mutationBonus = std::clamp(rule.mutationBonus, -0.20f, 0.50f);
    return rule;
}

MutationProfile SanitizeMutationProfile(const MutationProfile& source) {
    MutationProfile mutation = source;
    mutation.rateMin = std::clamp(mutation.rateMin, 0.0001f, 0.08f);
    mutation.rateMax = std::clamp(mutation.rateMax, 0.001f, 0.20f);
    if (mutation.rateMax < mutation.rateMin) {
        mutation.rateMax = mutation.rateMin;
    }
    mutation.stability = std::clamp(mutation.stability, 0.05f, 0.99f);
    mutation.stressTrigger = std::clamp(mutation.stressTrigger, 0.0f, 1.0f);
    mutation.dominanceTrigger = std::clamp(mutation.dominanceTrigger, 0.0f, 1.0f);
    return mutation;
}

Lifeform SanitizeLifeform(const Lifeform& source, int hostilityCount, int selfIndex) {
    Lifeform lifeform = source;
    lifeform.name = ClampSerializedString(lifeform.name);
    lifeform.pattern = std::clamp(lifeform.pattern, 0, 2);
    lifeform.opacity = std::clamp(lifeform.opacity, 0.15f, 1.0f);
    lifeform.glow = std::clamp(lifeform.glow, 0.0f, 1.0f);
    lifeform.growthRate = std::clamp(lifeform.growthRate, 0.0f, 1.0f);
    lifeform.decayRate = std::clamp(lifeform.decayRate, 0.0f, 0.25f);
    lifeform.battleRate = std::clamp(lifeform.battleRate, 0.0f, 1.0f);
    lifeform.defense = std::clamp(lifeform.defense, 0.1f, 5.0f);
    lifeform.aggression = std::clamp(lifeform.aggression, 0.0f, 1.0f);
    lifeform.expansionBias = std::clamp(lifeform.expansionBias, 0.0f, 1.0f);
    lifeform.strength = std::clamp(lifeform.strength, 0.01f, 100.0f);
    lifeform.preferredResource = std::clamp(lifeform.preferredResource, 0.0f, 1.0f);
    lifeform.resourceTolerance = std::clamp(lifeform.resourceTolerance, 0.05f, 1.0f);
    lifeform.pressureBonus = std::clamp(lifeform.pressureBonus, 0.0f, 1.5f);
    lifeform.encirclementBonus = std::clamp(lifeform.encirclementBonus, 0.0f, 1.5f);
    lifeform.generation = std::max(0, lifeform.generation);
    lifeform.artiPoints = std::clamp(lifeform.artiPoints, 0.0f, 1000000.0f);
    lifeform.aiActionCooldown = std::clamp(lifeform.aiActionCooldown, 0.0f, 600.0f);
    lifeform.diplomaticLockTimer = std::clamp(lifeform.diplomaticLockTimer, 0.0f, 600.0f);
    lifeform.mutation = SanitizeMutationProfile(lifeform.mutation);

    if (lifeform.rules.size() > kMaxRulesPerLifeform) {
        lifeform.rules.resize(kMaxRulesPerLifeform);
    }
    for (auto& rule : lifeform.rules) {
        rule = SanitizeGeneticRule(rule);
    }

    if (hostilityCount >= 0) {
        lifeform.hostility.resize(static_cast<size_t>(hostilityCount), RelationStateValue(RelationState::Neutral));
    }
    for (auto& hostility : lifeform.hostility) {
        hostility = SanitizeRelationValue(hostility);
    }
    if (selfIndex >= 0 && selfIndex < static_cast<int>(lifeform.hostility.size())) {
        lifeform.hostility[selfIndex] = RelationStateValue(RelationState::Allied);
    }
    return lifeform;
}

GridSetup SanitizeGridSetup(const GridSetup& source) {
    GridSetup setup = source;
    setup.width = std::clamp(setup.width, 10, kMaxGridWidth);
    setup.height = std::clamp(setup.height, 10, kMaxGridHeight);
    setup.resourceDensity = std::clamp(setup.resourceDensity, 0.0f, 1.0f);
    return setup;
}

RuntimeSettings SanitizeRuntimeSettings(const RuntimeSettings& source, int minimumDynamicLifeforms) {
    RuntimeSettings settings = source;
    settings.workerThreads = std::clamp(settings.workerThreads, 0, 32);
    settings.maxMutationVariantsPerTick = std::clamp(settings.maxMutationVariantsPerTick, 0, kMaxSpecies);
    settings.maxDynamicLifeforms = std::clamp(settings.maxDynamicLifeforms, std::max(0, minimumDynamicLifeforms), kMaxSpecies);
    settings.mutationDriftScale = std::clamp(settings.mutationDriftScale, 0.0f, 1.0f);
    settings.strengthFactor = std::clamp(settings.strengthFactor, 0.0f, 1.0f);
    return settings;
}

}  // namespace genesis
