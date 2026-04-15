#include "simulation_internal.hpp"

#include <algorithm>
#include <array>

namespace genesis {

using detail::Hash64;
using detail::EffectiveStrength;

void World::RunAutonomousAgentPass(const RuntimeSettings& settings, float dtSeconds) {
    if (dtSeconds <= 0.0f || lifeforms_.empty()) {
        return;
    }

    for (int slot = 0; slot < static_cast<int>(lifeforms_.size()); ++slot) {
        auto& lifeform = lifeforms_[slot];
        if (!lifeform.autonomousAgent) {
            continue;
        }

        const int population = slot < static_cast<int>(metrics_.reports.size()) ? metrics_.reports[slot].population : 0;
        if (population > 0) {
            lifeform.artiPoints += static_cast<float>(population) * dtSeconds * 0.0008f;
        }
        lifeform.aiActionCooldown = std::max(0.0f, lifeform.aiActionCooldown - dtSeconds);
        lifeform.diplomaticLockTimer = std::max(0.0f, lifeform.diplomaticLockTimer - dtSeconds);

        if (population <= 0 || lifeform.aiActionCooldown > 0.0f || lifeform.artiPoints < 3.0f) {
            continue;
        }

        const uint64_t salt = Hash64(static_cast<uint64_t>(metrics_.tick + 1) * 0x9E3779B97F4A7C15ull + static_cast<uint64_t>(lifeform.id * 131));
        const float roll = static_cast<float>((salt & 0xFFFFu) / 65535.0f);
        constexpr float kActionCost = 3.0f;
        constexpr float kIncrement = 0.01f;
        const SpeciesReport report = slot < static_cast<int>(metrics_.reports.size()) ? metrics_.reports[slot] : SpeciesReport{.id = lifeform.id};
        const float birthPressure = static_cast<float>(report.births);
        const float lossPressure = static_cast<float>(report.losses);
        const float selfPopulation = static_cast<float>(report.population);
        const float control = std::clamp(report.control, 0.0f, 1.0f);
        const bool underAttack = lossPressure > birthPressure + 1.5f || (lossPressure >= 2.0f && control < 0.22f);
        const bool boxedIn = birthPressure < 1.0f && control < 0.35f && lossPressure < 1.0f;
        const bool dominant = control > 0.32f && birthPressure >= lossPressure;
        const bool resourceMismatch = std::fabs(setup_.resourceDensity - lifeform.preferredResource) > 0.16f;
        const bool fragileTerrainFit = resourceMismatch && !underAttack && lossPressure <= 1.0f && birthPressure <= 1.0f;
        const bool lowTerritoryNoThreat = !underAttack && control < 0.18f && lossPressure <= 0.5f;
        const bool stablePeace = !underAttack && lossPressure <= 0.5f;
        const bool stagnatingPeace = stablePeace && selfPopulation > 0.0f && birthPressure <= std::max(1.0f, selfPopulation * 0.0085f);
        const float selfRelationPower = RelationControlPower(lifeform);
        auto militaryScoreFor = [&](int speciesSlot) {
            if (speciesSlot < 0 || speciesSlot >= static_cast<int>(metrics_.reports.size()) || speciesSlot >= static_cast<int>(lifeforms_.size())) {
                return 0.0f;
            }
            const auto& scoreReport = metrics_.reports[speciesSlot];
            const float strengthWeight = std::sqrt(EffectiveStrength(lifeforms_[speciesSlot]));
            return (scoreReport.control * 1200.0f + static_cast<float>(scoreReport.population)) * strengthWeight;
        };
        const float selfMilitaryScore = militaryScoreFor(slot);
        auto currentRelation = [&](int targetId) {
            return targetId >= 0 && targetId < static_cast<int>(lifeform.hostility.size()) ? DecodeRelationState(lifeform.hostility[targetId])
                                                                                           : RelationState::Neutral;
        };
        auto respectsWarIntent = [&](int targetId) {
            return currentRelation(targetId) == RelationState::War;
        };
        auto respectsPeaceIntent = [&](int targetId) {
            return currentRelation(targetId) == RelationState::Allied;
        };
        auto setRelation = [&](int targetId, RelationState state) {
            if (targetId < 0 || targetId >= static_cast<int>(lifeform.hostility.size())) {
                return false;
            }
            const float before = lifeform.hostility[targetId];
            const float desired = RelationStateValue(state);
            if (std::fabs(before - desired) <= 0.0001f) {
                return false;
            }
            lifeform.hostility[targetId] = desired;
            return true;
        };

        int strongestLiving = -1;
        int strongestNonAllied = -1;
        int weakestPressable = -1;
        int mostHostileAttacker = -1;
        float strongestScore = -1.0f;
        float strongestNonAlliedScore = -1.0f;
        float bestWarOpportunity = -1000000.0f;
        float attackerThreat = -1.0f;
        for (int other = 0; other < static_cast<int>(metrics_.reports.size()); ++other) {
            if (other == slot || other >= static_cast<int>(lifeform.hostility.size())) {
                continue;
            }
            const auto& otherReport = metrics_.reports[other];
            if (otherReport.population <= 0) {
                continue;
            }
            const bool allied = ResolvePairRelationState(lifeform, slot, lifeforms_[other], other) == RelationState::Allied;
            const float powerScore = RelationControlPower(lifeforms_[other]);
            if (powerScore > strongestScore) {
                strongestScore = powerScore;
                strongestLiving = other;
            }
            if (!allied && powerScore > strongestNonAlliedScore) {
                strongestNonAlliedScore = powerScore;
                strongestNonAllied = other;
            }
            if (!allied) {
                const float warOpportunity =
                    (selfRelationPower / std::max(0.05f, powerScore)) * 0.65f +
                    (control - otherReport.control) * 1.8f +
                    ((birthPressure - lossPressure) - (static_cast<float>(otherReport.births) - static_cast<float>(otherReport.losses))) * 0.08f +
                    (currentRelation(other) == RelationState::War ? 0.18f : 0.0f);
                if (warOpportunity > bestWarOpportunity) {
                    bestWarOpportunity = warOpportunity;
                    weakestPressable = other;
                }
            }
            const float hostilityFromThem =
                other < static_cast<int>(lifeforms_[other].hostility.size()) ? lifeforms_[other].hostility[slot] : 0.60f;
            const float localThreat = hostilityFromThem * (powerScore * 0.0012f + otherReport.control * 0.8f);
            if (!allied && localThreat > attackerThreat) {
                attackerThreat = localThreat;
                mostHostileAttacker = other;
            }
        }

        const int strongestPressureTarget = strongestNonAllied >= 0 ? strongestNonAllied : strongestLiving;
        const float strongestTargetPower =
            strongestPressureTarget >= 0 && strongestPressureTarget < static_cast<int>(lifeforms_.size()) ? RelationControlPower(lifeforms_[strongestPressureTarget]) : 0.0f;
        const float weakestTargetPower =
            weakestPressable >= 0 && weakestPressable < static_cast<int>(lifeforms_.size()) ? RelationControlPower(lifeforms_[weakestPressable]) : 0.0f;
        const bool weakComparedToStrongest =
            strongestPressureTarget >= 0 &&
            (strongestTargetPower > selfRelationPower * 1.05f ||
             metrics_.reports[strongestPressureTarget].control > control + 0.08f ||
             metrics_.reports[strongestPressureTarget].population > report.population * 1.75f);
        const bool shouldPressWeak = dominant && weakestPressable >= 0 &&
                                     weakestTargetPower > 0.0f &&
                                     selfRelationPower > weakestTargetPower * 1.05f &&
                                     metrics_.reports[weakestPressable].control + 0.04f < control;
        const bool outcomeClearAgainstWeak =
            weakestPressable >= 0 &&
            metrics_.reports[weakestPressable].population > 0 &&
            (selfRelationPower > weakestTargetPower * 1.15f ||
             control > std::max(0.18f, metrics_.reports[weakestPressable].control * 2.1f) ||
             report.population > std::max(12, metrics_.reports[weakestPressable].population * 2)) &&
            metrics_.reports[weakestPressable].losses >= metrics_.reports[weakestPressable].births;
        const bool shouldAppeaseStrong =
            !outcomeClearAgainstWeak && strongestPressureTarget >= 0 && !respectsWarIntent(strongestPressureTarget) &&
            (underAttack || (weakComparedToStrongest && control < 0.24f));

        auto validLivingTarget = [&](int targetId) {
            return targetId >= 0 && targetId < static_cast<int>(metrics_.reports.size()) && metrics_.reports[targetId].population > 0;
        };
        if (!validLivingTarget(lifeform.diplomaticTargetId)) {
            lifeform.diplomaticTargetId = -1;
            lifeform.diplomaticLockTimer = 0.0f;
            lifeform.diplomaticOffensive = false;
        }
        const bool diplomacyLocked = lifeform.diplomaticTargetId >= 0 && lifeform.diplomaticLockTimer > 0.0f;
        if (diplomacyLocked && lifeform.diplomaticTargetId < static_cast<int>(lifeform.hostility.size())) {
            if (lifeform.diplomaticOffensive) {
                lifeform.hostility[lifeform.diplomaticTargetId] = RelationStateValue(RelationState::War);
            } else {
                lifeform.hostility[lifeform.diplomaticTargetId] = RelationStateValue(RelationState::Allied);
            }
        }
        const bool offensiveLock = diplomacyLocked && lifeform.diplomaticOffensive;
        const bool activeWar = offensiveLock || underAttack || currentRelation(weakestPressable) == RelationState::War;
        if (offensiveLock && validLivingTarget(lifeform.diplomaticTargetId)) {
            const auto& lockedReport = metrics_.reports[lifeform.diplomaticTargetId];
            const float lockedPower = RelationControlPower(lifeforms_[lifeform.diplomaticTargetId]);
            const bool stillWinningClearly =
                selfRelationPower > lockedPower * 1.05f ||
                control > std::max(0.16f, lockedReport.control * 1.85f) ||
                static_cast<float>(report.population) > std::max(10.0f, static_cast<float>(lockedReport.population) * 1.9f);
            if (stillWinningClearly) {
                lifeform.diplomaticLockTimer = std::max(lifeform.diplomaticLockTimer, 24.0f);
            }
        }

        bool freeChanged = false;
        if ((activeWar || shouldPressWeak) && !lifeform.battleEnabled) {
            lifeform.battleEnabled = true;
            AppendAutonomousLog(lifeform, AutonomousLogChannel::Smart, "enabled battle behavior for an active war posture", 0.0f);
            freeChanged = true;
        }
        float desiredExpansionBias = lifeform.expansionBias;
        if (offensiveLock) {
            desiredExpansionBias = 0.08f;
        } else if (underAttack) {
            desiredExpansionBias = 0.18f;
        } else if (stagnatingPeace || lowTerritoryNoThreat) {
            desiredExpansionBias = 0.92f;
        } else if (boxedIn) {
            desiredExpansionBias = 0.78f;
        } else if (dominant) {
            desiredExpansionBias = 0.48f;
        } else {
            desiredExpansionBias = 0.62f;
        }
        desiredExpansionBias = std::clamp(desiredExpansionBias, 0.0f, 1.0f);
        if (std::fabs(lifeform.expansionBias - desiredExpansionBias) > 0.0001f) {
            const float before = lifeform.expansionBias;
            lifeform.expansionBias = desiredExpansionBias;
            const std::string reason = stagnatingPeace ? "% because peaceful growth stalled" : "% for current map pressure";
            AppendAutonomousLog(lifeform, AutonomousLogChannel::Smart,
                                "set expansion bias from " + std::to_string(static_cast<int>(std::round(before * 100.0f))) + "% to " +
                                    std::to_string(static_cast<int>(std::round(desiredExpansionBias * 100.0f))) + reason,
                                0.0f);
            freeChanged = true;
        }

        float desiredBattleRate = lifeform.battleRate;
        if (offensiveLock) {
            desiredBattleRate = 1.0f;
        } else if (underAttack) {
            desiredBattleRate = 0.90f;
        } else if (dominant && shouldPressWeak) {
            desiredBattleRate = 0.84f;
        } else if (stablePeace) {
            desiredBattleRate = 0.18f;
        } else {
            desiredBattleRate = 0.34f;
        }
        desiredBattleRate = std::clamp(desiredBattleRate, 0.0f, 1.0f);
        if (std::fabs(lifeform.battleRate - desiredBattleRate) > 0.0001f) {
            const float before = lifeform.battleRate;
            lifeform.battleRate = desiredBattleRate;
            AppendAutonomousLog(lifeform, AutonomousLogChannel::Smart,
                                "set battle rate from " + std::to_string(static_cast<int>(std::round(before * 100.0f))) + "% to " +
                                    std::to_string(static_cast<int>(std::round(desiredBattleRate * 100.0f))) + "% for current war posture",
                                0.0f);
            freeChanged = true;
        }

        if (freeChanged) {
            lifeform = SanitizeLifeform(lifeform, static_cast<int>(lifeforms_.size()), slot);
        }

        struct CandidateAction {
            int type = 0;
            float priority = 0.0f;
            AutonomousLogChannel channel = AutonomousLogChannel::Upgrade;
        };

        std::array<CandidateAction, 9> actions = {
            CandidateAction{0, underAttack ? 1.72f : (lossPressure * 0.10f + 0.07f), underAttack ? AutonomousLogChannel::Smart : AutonomousLogChannel::Upgrade},
            CandidateAction{1, (!activeWar && fragileTerrainFit) ? 1.05f : ((!activeWar && resourceMismatch) ? 0.10f : 0.0f),
                            fragileTerrainFit ? AutonomousLogChannel::Smart : AutonomousLogChannel::Upgrade},
            CandidateAction{2, (!activeWar && fragileTerrainFit) ? 0.92f : ((!activeWar && resourceMismatch) ? 0.08f : 0.0f),
                            fragileTerrainFit ? AutonomousLogChannel::Smart : AutonomousLogChannel::Upgrade},
            CandidateAction{3, underAttack ? 1.45f : (dominant ? 0.28f : 0.10f), underAttack ? AutonomousLogChannel::Smart : AutonomousLogChannel::Upgrade},
            CandidateAction{4, underAttack ? 1.52f : (dominant ? 0.26f : 0.09f), underAttack ? AutonomousLogChannel::Smart : AutonomousLogChannel::Upgrade},
            CandidateAction{5, (activeWar || shouldPressWeak) ? 1.18f : (stablePeace ? (dominant ? 0.42f : 0.10f) : 0.0f),
                            (activeWar || shouldPressWeak) ? AutonomousLogChannel::Smart : (dominant ? AutonomousLogChannel::Smart : AutonomousLogChannel::Upgrade)},
            CandidateAction{6, 0.0f, AutonomousLogChannel::Relations},
            CandidateAction{7, (!diplomacyLocked && !respectsPeaceIntent(weakestPressable) && (shouldPressWeak || outcomeClearAgainstWeak) &&
                                     weakestPressable >= 0 &&
                                     weakestTargetPower > 0.0f && selfRelationPower >= weakestTargetPower)
                                   ? 1.45f
                                   : 0.0f,
                            AutonomousLogChannel::Relations},
            CandidateAction{8, 0.0f, AutonomousLogChannel::Relations},
        };

        std::sort(actions.begin(), actions.end(), [](const CandidateAction& a, const CandidateAction& b) {
            return a.priority > b.priority;
        });

        bool changed = false;
        std::string action;
        AutonomousLogChannel channel = AutonomousLogChannel::Upgrade;
        auto nudgeUp = [](float& value, float amount, float minValue, float maxValue) {
            const float before = value;
            value = std::clamp(value + amount, minValue, maxValue);
            return std::fabs(value - before) > 0.0001f;
        };

        for (int pick = 0; pick < static_cast<int>(actions.size()); ++pick) {
            const CandidateAction& selected = actions[(pick + static_cast<int>((salt >> 17) % actions.size())) % actions.size()];
            const int actionIndex = selected.type;
            channel = selected.channel;
            switch (actionIndex) {
                case 0:
                    changed = nudgeUp(lifeform.defense, kIncrement, 0.1f, 5.0f);
                    action = underAttack ? "increased defense by 0.01 under attack" : "increased defense by 0.01";
                    break;
                case 1: {
                    const float target = std::clamp(setup_.resourceDensity, 0.0f, 1.0f);
                    const float before = lifeform.preferredResource;
                    if (std::fabs(target - before) > 0.0001f) {
                        lifeform.preferredResource = std::clamp(before + (target > before ? kIncrement : -kIncrement), 0.0f, 1.0f);
                        changed = std::fabs(lifeform.preferredResource - before) > 0.0001f;
                    }
                    action = fragileTerrainFit ? "shifted preferred resource by 0.01 to match the terrain" : "shifted preferred resource by 0.01";
                    break;
                }
                case 2:
                    changed = nudgeUp(lifeform.resourceTolerance, kIncrement, 0.05f, 1.0f);
                    action = fragileTerrainFit ? "increased resource tolerance by 0.01 for terrain mismatch" : "increased resource tolerance by 0.01";
                    break;
                case 3:
                    changed = nudgeUp(lifeform.pressureBonus, kIncrement, 0.0f, 1.5f);
                    action = underAttack ? "increased pressure bonus by 0.01 to hold territory" : "increased pressure bonus by 0.01";
                    break;
                case 4:
                    changed = nudgeUp(lifeform.encirclementBonus, kIncrement, 0.0f, 1.5f);
                    action = underAttack ? "increased encirclement bonus by 0.01 for counterattacks" : "increased encirclement bonus by 0.01";
                    break;
                case 5:
                    if (activeWar || shouldPressWeak) {
                        changed = nudgeUp(lifeform.aggression, kIncrement, 0.0f, 1.0f);
                        action = "increased aggression by 0.01 for wartime commitment";
                    } else {
                        changed = nudgeUp(lifeform.mutation.stability, kIncrement, 0.05f, 0.99f);
                        action = dominant ? "increased mutation stability by 0.01 while dominant" : "increased mutation stability by 0.01";
                    }
                    break;
                case 6: {
                    break;
                }
                case 7: {
                    int target = weakestPressable;
                    if (target >= 0 && !respectsPeaceIntent(target)) {
                        const RelationState beforeState = currentRelation(target);
                        const RelationState nextState =
                            outcomeClearAgainstWeak ? RelationState::War
                                                    : (beforeState == RelationState::Allied ? RelationState::Neutral
                                                                                            : beforeState == RelationState::Neutral
                                                                                                  ? RelationState::Enemy
                                                                                                  : RelationState::War);
                        changed = setRelation(target, nextState);
                        if (const Lifeform* targetLf = GetLifeform(target); targetLf != nullptr) {
                            action = outcomeClearAgainstWeak ? "set relations with " + targetLf->name + " to At War because the outcome looked clear"
                                                             : std::string("shifted relations with ") + targetLf->name + " to " +
                                                                   RelationStateLabel(nextState) + " after judging them weak";
                        }
                        if (changed) {
                            lifeform.diplomaticTargetId = target;
                            lifeform.diplomaticLockTimer = outcomeClearAgainstWeak ? 120.0f : 60.0f;
                            lifeform.diplomaticOffensive = true;
                        }
                    }
                    break;
                }
                case 8: {
                    break;
                }
                default:
                    break;
            }
            if (changed) {
                break;
            }
        }

        if (!changed) {
            continue;
        }

        lifeform = SanitizeLifeform(lifeform, static_cast<int>(lifeforms_.size()), slot);
        lifeform.artiPoints = std::max(0.0f, lifeform.artiPoints - kActionCost);
        lifeform.aiActionCooldown = 0.35f + roll * 0.65f;
        AppendAutonomousLog(lifeform, channel, action, kActionCost);
    }
}

}  // namespace genesis
