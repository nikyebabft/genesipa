#pragma once

#include <cstdint>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

namespace genesis {

constexpr int kEmptySpecies = -1;
constexpr int kMaxSpecies = 2048;
constexpr int kMaxGridWidth = 6000;
constexpr int kMaxGridHeight = 6000;
constexpr uint32_t kMaxSerializedStringBytes = 512;
constexpr uint32_t kMaxRulesPerLifeform = 96;

struct GeneticRule {
    std::string label = "Adaptive Rule";
    int minFriendly = 0;
    int maxFriendly = 8;
    int minEnemies = 0;
    int maxEnemies = 8;
    int minEmpty = 0;
    int minAllies = 0;
    int minAge = 0;
    int maxEdgeProximity = 8;
    float minResource = 0.0f;
    float growthBonus = 0.0f;
    float battleBonus = 0.0f;
    float defenseBonus = 0.0f;
    float survivalBonus = 0.0f;
    float mutationBonus = 0.0f;
};

struct MutationProfile {
    float rateMin = 0.0015f;
    float rateMax = 0.0200f;
    float stability = 0.80f;
    float stressTrigger = 0.60f;
    float dominanceTrigger = 0.45f;
};

struct Lifeform {
    int id = 0;
    std::string name = "Lifeform";
    uint32_t primaryColor = 0x58C1FFFF;
    uint32_t accentColor = 0x0F1B2DFF;
    int pattern = 0;
    float opacity = 1.0f;
    float glow = 0.35f;

    float growthRate = 0.22f;
    float decayRate = 0.015f;
    float battleRate = 0.25f;
    bool battleEnabled = true;
    float defense = 1.0f;
    float aggression = 0.45f;
    float expansionBias = 0.60f;
    float strength = 1.0f;

    float preferredResource = 0.50f;
    float resourceTolerance = 0.35f;
    float pressureBonus = 0.25f;
    float encirclementBonus = 0.30f;

    int originX = 0;
    int originY = 0;
    int generation = 0;
    int parentId = -1;
    bool autonomousAgent = false;
    float artiPoints = 0.0f;
    float aiActionCooldown = 0.0f;
    int diplomaticTargetId = -1;
    float diplomaticLockTimer = 0.0f;
    bool diplomaticOffensive = false;

    MutationProfile mutation;
    std::vector<float> hostility;
    std::vector<GeneticRule> rules;
};

enum class AutonomousLogChannel : uint8_t {
    Upgrade = 0,
    Relations = 1,
    Smart = 2,
};

struct AutonomousLogEntry {
    uint64_t tick = 0;
    int lifeformId = 0;
    uint32_t color = 0xFFFFFFFF;
    AutonomousLogChannel channel = AutonomousLogChannel::Upgrade;
    std::string name;
    std::string action;
    float artipointsSpent = 0.0f;
};

enum class RelationState : uint8_t {
    Allied = 0,
    Neutral = 1,
    Enemy = 2,
    War = 3,
};

inline float RelationStateValue(RelationState state) {
    switch (state) {
        case RelationState::Allied:
            return 0.05f;
        case RelationState::Neutral:
            return 0.35f;
        case RelationState::Enemy:
            return 0.70f;
        case RelationState::War:
        default:
            return 1.0f;
    }
}

inline RelationState DecodeRelationState(float hostility) {
    if (hostility <= 0.15f) {
        return RelationState::Allied;
    }
    if (hostility <= 0.52f) {
        return RelationState::Neutral;
    }
    if (hostility <= 0.88f) {
        return RelationState::Enemy;
    }
    return RelationState::War;
}

inline float SanitizeRelationValue(float hostility) {
    return RelationStateValue(DecodeRelationState(hostility));
}

inline const char* RelationStateLabel(RelationState state) {
    switch (state) {
        case RelationState::Allied:
            return "Allied";
        case RelationState::Neutral:
            return "Neutral";
        case RelationState::Enemy:
            return "Enemy";
        case RelationState::War:
        default:
            return "At War";
    }
}

inline float RelationControlPower(const Lifeform& lifeform) {
    float score = 0.0f;
    score += lifeform.growthRate;
    score += lifeform.decayRate;
    score += lifeform.defense;
    score += lifeform.aggression;
    score += lifeform.strength;
    score += lifeform.preferredResource;
    score += lifeform.resourceTolerance;
    score += lifeform.pressureBonus;
    score += lifeform.encirclementBonus;
    score += lifeform.battleEnabled ? 1.0f : 0.0f;
    score += lifeform.mutation.rateMin;
    score += lifeform.mutation.rateMax;
    score += lifeform.mutation.stability;
    score += lifeform.mutation.stressTrigger;
    score += lifeform.mutation.dominanceTrigger;
    return score;
}

inline bool ControlsRelationTo(const Lifeform& source, const Lifeform& target) {
    return RelationControlPower(source) >= RelationControlPower(target) - 0.0001f;
}

inline RelationState ResolvePairRelationState(const Lifeform& source, int sourceSlot, const Lifeform& target, int targetSlot) {
    const RelationState sourceState =
        targetSlot >= 0 && targetSlot < static_cast<int>(source.hostility.size()) ? DecodeRelationState(source.hostility[targetSlot]) : RelationState::Neutral;
    const RelationState targetState =
        sourceSlot >= 0 && sourceSlot < static_cast<int>(target.hostility.size()) ? DecodeRelationState(target.hostility[sourceSlot]) : RelationState::Neutral;
    const float sourcePower = RelationControlPower(source);
    const float targetPower = RelationControlPower(target);
    if (std::fabs(sourcePower - targetPower) <= 0.0001f) {
        return static_cast<int>(sourceState) >= static_cast<int>(targetState) ? sourceState : targetState;
    }
    return sourcePower > targetPower ? sourceState : targetState;
}

struct GridSetup {
    int width = 220;
    int height = 160;
    float resourceDensity = 0.55f;
    uint64_t seed = 1337;
};

struct RuntimeSettings {
    bool deterministic = true;
    bool autoMutation = true;
    int workerThreads = 0;
    int maxMutationVariantsPerTick = 4;
    int maxDynamicLifeforms = 128;
    bool allowMutationVariants = true;
    float mutationDriftScale = 0.08f;
    float strengthFactor = 1.0f;
};

GeneticRule SanitizeGeneticRule(const GeneticRule& rule);
MutationProfile SanitizeMutationProfile(const MutationProfile& mutation);
Lifeform SanitizeLifeform(const Lifeform& lifeform, int hostilityCount = -1, int selfIndex = -1);
GridSetup SanitizeGridSetup(const GridSetup& setup);
RuntimeSettings SanitizeRuntimeSettings(const RuntimeSettings& settings, int minimumDynamicLifeforms = 0);

struct CellState {
    int16_t species = static_cast<int16_t>(kEmptySpecies);
    uint8_t age = 0;
    uint8_t memory = 0;
};

struct BattleFlash {
    int x = 0;
    int y = 0;
    float ttl = 0.0f;
    uint32_t color = 0xFFFFFFFF;
};

struct SpeciesReport {
    int id = 0;
    int population = 0;
    int births = 0;
    int losses = 0;
    float control = 0.0f;
};

struct WorldMetrics {
    uint64_t tick = 0;
    int aliveCells = 0;
    int birthsThisTick = 0;
    int deathsThisTick = 0;
    int battlesThisTick = 0;
    int mutationsThisTick = 0;
    int totalVariants = 0;
    float occupancy = 0.0f;
    std::vector<SpeciesReport> reports;
};

struct ScenarioDefinition {
    std::string id;
    std::string name;
    std::string description;
};

class World {
public:
    World();

    void Reset(const GridSetup& setup);
    void ClearCells();
    void Step(float dtSeconds, const RuntimeSettings& settings);
    void PaintCircle(int centerX, int centerY, int radius, int speciesId);
    void SpawnCircle(int centerX, int centerY, int radius, int speciesId);
    void ScatterSeeds(int speciesId, int count, int radius);

    int AddLifeform(const Lifeform& lifeform);
    int CreateDefaultLifeform(const std::string& name);
    int CloneLifeform(int speciesId);

    const Lifeform* GetLifeform(int speciesId) const;
    const std::vector<Lifeform>& Lifeforms() const;
    int LifeformCount() const;
    std::vector<Lifeform> CopyLifeforms() const;
    void ClearLifeforms();
    void ReplaceLifeforms(std::vector<Lifeform> lifeforms);
    bool UpdateLifeform(int speciesId, const Lifeform& lifeform);
    bool SetLifeformHostility(int sourceId, int targetId, float hostility);

    const std::vector<CellState>& Cells() const;
    const std::vector<uint8_t>& Resources() const;
    const std::vector<BattleFlash>& BattleFlashes() const;
    const std::vector<AutonomousLogEntry>& AutonomousLogs() const;
    const WorldMetrics& Metrics() const;

    int Width() const;
    int Height() const;
    int IndexOf(int x, int y) const;
    bool InBounds(int x, int y) const;
    float ResourceAt(int x, int y) const;
    float DominanceAt(int x, int y) const;
    int CellSpecies(int x, int y) const;
    GridSetup Setup() const;
    bool FindSpeciesAnchor(int speciesId, int* outX, int* outY) const;

    bool SaveWorld(const std::filesystem::path& path) const;
    bool LoadWorld(const std::filesystem::path& path);
    bool ExportLifeform(int speciesId, const std::filesystem::path& path) const;
    bool ImportLifeform(const std::filesystem::path& path, int* outId = nullptr);
    const std::string& LastError() const;
    const std::string& LastNotice() const;

    void LoadScenario(const std::string& id);
    static std::vector<ScenarioDefinition> ScenarioCatalog();

private:
    struct MutationRequest {
        int index = 0;
        int parentSpecies = 0;
        float stress = 0.0f;
        float dominance = 0.0f;
        uint64_t salt = 0;
    };

    GridSetup setup_{};
    std::vector<CellState> cells_;
    std::vector<CellState> workA_;
    std::vector<CellState> workB_;
    std::vector<uint8_t> resources_;
    std::vector<Lifeform> lifeforms_;
    std::vector<BattleFlash> battleFlashes_;
    std::vector<AutonomousLogEntry> autonomousLogs_;
    WorldMetrics metrics_{};
    uint64_t nondeterministicSalt_ = 0;
    std::vector<int> activeIndices_;
    std::vector<int> frontierIndices_;
    std::vector<uint8_t> frontierMask_;
    bool metricsDirty_ = true;
    uint64_t stepSerial_ = 0;
    float tickRemainder_ = 0.0f;
    int nextLifeformId_ = 1;
    mutable std::string lastError_;
    mutable std::string lastNotice_;

    void EnsureRelationshipMatrix();
    void NormalizeLifeformIds();
    void GenerateResources();
    void RefreshMetrics();
    void MarkMetricsDirty();
    void RebuildActivityCaches();
    void BuildClassicLife();
    void BuildPredatorPrey();
    void BuildThreeWayWar();
    void BuildAllianceCollapse();
    void BuildChaosMutation();
    void BuildTerritoryEmpire();
    void BuildFragileEcosystem();
    void RunAutonomousAgentPass(const RuntimeSettings& settings, float dtSeconds);
    void AppendAutonomousLog(const Lifeform& lifeform, AutonomousLogChannel channel, const std::string& action, float artipointsSpent);

    void RunGrowthPass(const RuntimeSettings& settings, float dtSeconds);
    void RunConflictAndDecayPass(const RuntimeSettings& settings, float dtSeconds);
    void RunMutationAndConsolidationPass(const RuntimeSettings& settings, float dtSeconds);

    float Roll01(int x, int y, uint64_t salt, const RuntimeSettings& settings) const;
    int CreateMutationVariant(int parentId, float stress, float dominance, uint64_t salt);
    int AllocateLifeformId();
    void ResetNextLifeformId();
    void SetError(const std::string& message) const;
    void ClearError() const;
    void SetNotice(const std::string& message) const;
    void ClearNotice() const;
    Lifeform* GetMutableLifeform(int speciesId);
};

std::string SanitizeFileStem(const std::string& input);
std::vector<std::string> ListFilesWithExtension(const std::filesystem::path& folder, const std::string& extension);

}  // namespace genesis
