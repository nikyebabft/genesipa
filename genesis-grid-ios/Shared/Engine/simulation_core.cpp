#include "simulation.hpp"
#include "simulation_internal.hpp"

#include <algorithm>
#include <chrono>

namespace genesis {

using detail::BuildLineageName;
using detail::Clamp01;
using detail::ColorShift;
using detail::Hash64;
using detail::Lerp;
using detail::MakeLifeformPreset;
using detail::PackColor;
using detail::StepScale;

World::World() {
    const uint64_t seed = static_cast<uint64_t>(std::chrono::high_resolution_clock::now().time_since_epoch().count());
    nondeterministicSalt_ = Hash64(seed);
    Reset(setup_);
}

void World::Reset(const GridSetup& setup) {
    setup_ = SanitizeGridSetup(setup);
    const size_t total = static_cast<size_t>(setup_.width) * static_cast<size_t>(setup_.height);
    cells_.assign(total, CellState{});
    workA_ = cells_;
    workB_ = cells_;
    resources_.assign(total, 0);
    frontierMask_.assign(total, 0);
    activeIndices_.clear();
    frontierIndices_.clear();
    battleFlashes_.clear();
    autonomousLogs_.clear();
    metrics_ = WorldMetrics{};
    stepSerial_ = 0;
    tickRemainder_ = 0.0f;
    metricsDirty_ = true;
    GenerateResources();
    RefreshMetrics();
}

void World::ClearCells() {
    std::fill(cells_.begin(), cells_.end(), CellState{});
    std::fill(workA_.begin(), workA_.end(), CellState{});
    std::fill(workB_.begin(), workB_.end(), CellState{});
    activeIndices_.clear();
    frontierIndices_.clear();
    std::fill(frontierMask_.begin(), frontierMask_.end(), 0);
    battleFlashes_.clear();
    autonomousLogs_.clear();
    stepSerial_ = 0;
    tickRemainder_ = 0.0f;
    metricsDirty_ = true;
    RefreshMetrics();
}

void World::MarkMetricsDirty() {
    metricsDirty_ = true;
}

void World::RebuildActivityCaches() {
    if (frontierMask_.size() != cells_.size()) {
        frontierMask_.assign(cells_.size(), 0);
    } else {
        std::fill(frontierMask_.begin(), frontierMask_.end(), 0);
    }
    frontierIndices_.clear();

    for (int index : activeIndices_) {
        const int x = index % setup_.width;
        const int y = index / setup_.width;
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
                const int neighborIndex = IndexOf(nx, ny);
                if (cells_[neighborIndex].species != kEmptySpecies || frontierMask_[neighborIndex] != 0) {
                    continue;
                }
                frontierMask_[neighborIndex] = 1;
                frontierIndices_.push_back(neighborIndex);
            }
        }
    }
}

bool World::InBounds(int x, int y) const {
    return x >= 0 && x < setup_.width && y >= 0 && y < setup_.height;
}

int World::IndexOf(int x, int y) const {
    return y * setup_.width + x;
}

float World::ResourceAt(int x, int y) const {
    if (!InBounds(x, y)) {
        return 0.0f;
    }
    return resources_[IndexOf(x, y)] / 255.0f;
}

float World::DominanceAt(int x, int y) const {
    if (!InBounds(x, y)) {
        return 0.0f;
    }
    const auto& cell = cells_[IndexOf(x, y)];
    if (cell.species == kEmptySpecies) {
        return 0.0f;
    }
    return std::max(0.15f, cell.age / 255.0f);
}

int World::CellSpecies(int x, int y) const {
    if (!InBounds(x, y)) {
        return kEmptySpecies;
    }
    return cells_[IndexOf(x, y)].species;
}

bool World::FindSpeciesAnchor(int speciesId, int* outX, int* outY) const {
    if (speciesId < 0 || speciesId >= static_cast<int>(lifeforms_.size())) {
        return false;
    }

    uint64_t sumX = 0;
    uint64_t sumY = 0;
    int count = 0;
    if (metricsDirty_ || activeIndices_.empty()) {
        for (int index = 0; index < static_cast<int>(cells_.size()); ++index) {
            if (cells_[index].species != speciesId) {
                continue;
            }
            sumX += static_cast<uint64_t>(index % setup_.width);
            sumY += static_cast<uint64_t>(index / setup_.width);
            count += 1;
        }
    } else {
        for (int index : activeIndices_) {
            if (cells_[index].species != speciesId) {
                continue;
            }
            sumX += static_cast<uint64_t>(index % setup_.width);
            sumY += static_cast<uint64_t>(index / setup_.width);
            count += 1;
        }
    }
    if (count == 0) {
        return false;
    }
    if (outX != nullptr) {
        *outX = static_cast<int>(sumX / static_cast<uint64_t>(count));
    }
    if (outY != nullptr) {
        *outY = static_cast<int>(sumY / static_cast<uint64_t>(count));
    }
    return true;
}

GridSetup World::Setup() const {
    return setup_;
}

const std::vector<CellState>& World::Cells() const {
    return cells_;
}

const std::vector<uint8_t>& World::Resources() const {
    return resources_;
}

const std::vector<BattleFlash>& World::BattleFlashes() const {
    return battleFlashes_;
}

const std::vector<AutonomousLogEntry>& World::AutonomousLogs() const {
    return autonomousLogs_;
}

const WorldMetrics& World::Metrics() const {
    return metrics_;
}

int World::Width() const {
    return setup_.width;
}

int World::Height() const {
    return setup_.height;
}

const std::vector<Lifeform>& World::Lifeforms() const {
    return lifeforms_;
}

int World::LifeformCount() const {
    return static_cast<int>(lifeforms_.size());
}

std::vector<Lifeform> World::CopyLifeforms() const {
    return lifeforms_;
}

int World::AllocateLifeformId() {
    return nextLifeformId_++;
}

void World::ResetNextLifeformId() {
    int highest = 0;
    for (const auto& lifeform : lifeforms_) {
        highest = std::max(highest, lifeform.id);
    }
    nextLifeformId_ = std::max(1, highest + 1);
}

void World::SetError(const std::string& message) const {
    lastError_ = message;
}

void World::ClearError() const {
    lastError_.clear();
}

const std::string& World::LastError() const {
    return lastError_;
}

void World::SetNotice(const std::string& message) const {
    lastNotice_ = message;
}

void World::ClearNotice() const {
    lastNotice_.clear();
}

const std::string& World::LastNotice() const {
    return lastNotice_;
}

Lifeform* World::GetMutableLifeform(int speciesId) {
    if (speciesId < 0 || speciesId >= static_cast<int>(lifeforms_.size())) {
        return nullptr;
    }
    return &lifeforms_[speciesId];
}

const Lifeform* World::GetLifeform(int speciesId) const {
    if (speciesId < 0 || speciesId >= static_cast<int>(lifeforms_.size())) {
        return nullptr;
    }
    return &lifeforms_[speciesId];
}

void World::ClearLifeforms() {
    lifeforms_.clear();
    nextLifeformId_ = 1;
    std::fill(cells_.begin(), cells_.end(), CellState{});
    std::fill(workA_.begin(), workA_.end(), CellState{});
    std::fill(workB_.begin(), workB_.end(), CellState{});
    activeIndices_.clear();
    frontierIndices_.clear();
    std::fill(frontierMask_.begin(), frontierMask_.end(), 0);
    battleFlashes_.clear();
    autonomousLogs_.clear();
    MarkMetricsDirty();
    RefreshMetrics();
}

void World::NormalizeLifeformIds() {
    for (int i = 0; i < static_cast<int>(lifeforms_.size()); ++i) {
        bool needsNewId = lifeforms_[i].id <= 0;
        if (!needsNewId) {
            for (int j = 0; j < i; ++j) {
                if (lifeforms_[j].id == lifeforms_[i].id) {
                    needsNewId = true;
                    break;
                }
            }
        }
        if (needsNewId) {
            lifeforms_[i].id = AllocateLifeformId();
        } else {
            nextLifeformId_ = std::max(nextLifeformId_, lifeforms_[i].id + 1);
        }
    }
    ResetNextLifeformId();
}

void World::ReplaceLifeforms(std::vector<Lifeform> lifeforms) {
    if (lifeforms.size() > static_cast<size_t>(kMaxSpecies)) {
        lifeforms.resize(kMaxSpecies);
    }
    for (int i = 0; i < static_cast<int>(lifeforms.size()); ++i) {
        lifeforms[i] = SanitizeLifeform(lifeforms[i], static_cast<int>(lifeforms.size()), i);
    }
    lifeforms_ = std::move(lifeforms);
    NormalizeLifeformIds();
    EnsureRelationshipMatrix();
    for (auto& cell : cells_) {
        if (cell.species < 0 || cell.species >= static_cast<int>(lifeforms_.size())) {
            cell = CellState{};
        }
    }
    workA_ = cells_;
    workB_ = cells_;
    battleFlashes_.clear();
    autonomousLogs_.clear();
    stepSerial_ = 0;
    tickRemainder_ = 0.0f;
    RebuildActivityCaches();
    MarkMetricsDirty();
    RefreshMetrics();
}

bool World::UpdateLifeform(int speciesId, const Lifeform& lifeform) {
    if (speciesId < 0 || speciesId >= static_cast<int>(lifeforms_.size())) {
        return false;
    }
    Lifeform updated = SanitizeLifeform(lifeform, static_cast<int>(lifeforms_.size()), speciesId);
    updated.id = lifeforms_[speciesId].id;
    lifeforms_[speciesId] = std::move(updated);
    EnsureRelationshipMatrix();
    MarkMetricsDirty();
    RefreshMetrics();
    return true;
}

bool World::SetLifeformHostility(int sourceId, int targetId, float hostility) {
    if (sourceId < 0 || targetId < 0 || sourceId >= static_cast<int>(lifeforms_.size()) || targetId >= static_cast<int>(lifeforms_.size())) {
        return false;
    }
    lifeforms_[sourceId].hostility.resize(lifeforms_.size(), RelationStateValue(RelationState::Neutral));
    lifeforms_[sourceId].hostility[targetId] = sourceId == targetId ? RelationStateValue(RelationState::Allied) : SanitizeRelationValue(hostility);
    if (sourceId == targetId) {
        lifeforms_[sourceId].hostility[targetId] = RelationStateValue(RelationState::Allied);
    }
    MarkMetricsDirty();
    RefreshMetrics();
    return true;
}

void World::EnsureRelationshipMatrix() {
    for (int i = 0; i < static_cast<int>(lifeforms_.size()); ++i) {
        auto& lifeform = lifeforms_[i];
        lifeform.hostility.resize(lifeforms_.size(), RelationStateValue(RelationState::Neutral));
        for (auto& hostility : lifeform.hostility) {
            hostility = SanitizeRelationValue(hostility);
        }
        lifeform.hostility[i] = RelationStateValue(RelationState::Allied);
    }
}

int World::AddLifeform(const Lifeform& source) {
    if (static_cast<int>(lifeforms_.size()) >= kMaxSpecies) {
        return -1;
    }
    const int newSlot = static_cast<int>(lifeforms_.size());
    Lifeform lifeform = SanitizeLifeform(source, newSlot + 1, newSlot);
    lifeform.id = AllocateLifeformId();
    lifeforms_.push_back(lifeform);
    EnsureRelationshipMatrix();
    MarkMetricsDirty();
    RefreshMetrics();
    return newSlot;
}

int World::CreateDefaultLifeform(const std::string& name) {
    static const std::array<uint32_t, 10> palette = {
        PackColor(90, 180, 255), PackColor(255, 110, 110), PackColor(245, 190, 75), PackColor(92, 232, 151),
        PackColor(204, 132, 255), PackColor(255, 154, 56), PackColor(120, 214, 255), PackColor(255, 214, 92),
        PackColor(138, 255, 188), PackColor(255, 140, 188)};
    const int slot = static_cast<int>(lifeforms_.size());
    const uint32_t base = palette[slot % static_cast<int>(palette.size())];
    Lifeform lifeform = MakeLifeformPreset(0, name, base, ColorShift(base, -80), 0.24f, 0.018f, 0.25f, 1.0f, 0.45f, 0.62f);
    lifeform.preferredResource = std::fmod(0.13f * static_cast<float>(slot) + 0.25f, 1.0f);
    lifeform.resourceTolerance = 0.28f + 0.03f * static_cast<float>(slot % 4);
    return AddLifeform(lifeform);
}

int World::CloneLifeform(int speciesId) {
    const Lifeform* source = GetLifeform(speciesId);
    if (source == nullptr || static_cast<int>(lifeforms_.size()) >= kMaxSpecies) {
        return -1;
    }
    Lifeform copy = *source;
    const uint64_t salt = Hash64(static_cast<uint64_t>(setup_.seed) + static_cast<uint64_t>(speciesId * 997 + lifeforms_.size() * 37));
    copy.name = BuildLineageName(source->name, salt, source->generation);
    copy.primaryColor = ColorShift(source->primaryColor, 18);
    copy.accentColor = ColorShift(source->accentColor, -10);
    copy.generation = source->generation + 1;
    copy.parentId = source->id;
    copy.autonomousAgent = source->autonomousAgent;
    copy.artiPoints = 0.0f;
    copy.aiActionCooldown = 0.0f;
    return AddLifeform(copy);
}

void World::AppendAutonomousLog(const Lifeform& lifeform, AutonomousLogChannel channel, const std::string& action, float artipointsSpent) {
    autonomousLogs_.push_back(AutonomousLogEntry{
        .tick = metrics_.tick,
        .lifeformId = lifeform.id,
        .color = lifeform.primaryColor,
        .channel = channel,
        .name = lifeform.name,
        .action = action,
        .artipointsSpent = artipointsSpent,
    });
    constexpr size_t kMaxAutonomousLogs = 4096;
    if (autonomousLogs_.size() > kMaxAutonomousLogs) {
        autonomousLogs_.erase(autonomousLogs_.begin(), autonomousLogs_.begin() + static_cast<std::ptrdiff_t>(autonomousLogs_.size() - kMaxAutonomousLogs));
    }
}

float World::Roll01(int x, int y, uint64_t salt, const RuntimeSettings& settings) const {
    uint64_t value = static_cast<uint64_t>(setup_.seed) ^ (static_cast<uint64_t>(x) * 0x9E3779B97F4A7C15ull) ^
                     (static_cast<uint64_t>(y) * 0xBF58476D1CE4E5B9ull) ^ Hash64(salt);
    if (!settings.deterministic) {
        value ^= nondeterministicSalt_;
    }
    const uint64_t hashed = Hash64(value);
    return static_cast<float>((hashed >> 11) * (1.0 / 9007199254740992.0));
}

void World::GenerateResources() {
    for (int y = 0; y < setup_.height; ++y) {
        for (int x = 0; x < setup_.width; ++x) {
            const uint64_t base = Hash64(static_cast<uint64_t>(setup_.seed) + static_cast<uint64_t>(x * 131) + static_cast<uint64_t>(y * 9277));
            const float coarse = static_cast<float>((base & 0xFFFFu) / 65535.0);
            const float ridge = 0.5f + 0.5f * std::sin(x * 0.041f + y * 0.018f + static_cast<float>(setup_.seed % 127));
            const float density = Clamp01(0.55f * coarse + 0.45f * ridge);
            const float shaped = Lerp(0.5f, density, Clamp01(setup_.resourceDensity));
            resources_[IndexOf(x, y)] = static_cast<uint8_t>(std::round(Clamp01(shaped) * 255.0f));
        }
    }
}

void World::PaintCircle(int centerX, int centerY, int radius, int speciesId) {
    if (speciesId < 0 || speciesId >= static_cast<int>(lifeforms_.size())) {
        return;
    }
    const int radiusSquared = radius * radius;
    for (int y = centerY - radius; y <= centerY + radius; ++y) {
        for (int x = centerX - radius; x <= centerX + radius; ++x) {
            const int px = x;
            const int py = y;
            if (!InBounds(px, py)) {
                continue;
            }
            const int dx = x - centerX;
            const int dy = y - centerY;
            if (dx * dx + dy * dy > radiusSquared) {
                continue;
            }
            auto& cell = cells_[IndexOf(px, py)];
            cell.species = static_cast<int16_t>(speciesId);
            cell.age = 0;
            cell.memory = 180;
        }
    }
    MarkMetricsDirty();
}

void World::SpawnCircle(int centerX, int centerY, int radius, int speciesId) {
    if (speciesId < 0 || speciesId >= static_cast<int>(lifeforms_.size())) {
        return;
    }
    const int radiusSquared = radius * radius;
    for (int y = centerY - radius; y <= centerY + radius; ++y) {
        for (int x = centerX - radius; x <= centerX + radius; ++x) {
            const int px = x;
            const int py = y;
            if (!InBounds(px, py)) {
                continue;
            }
            const int dx = x - centerX;
            const int dy = y - centerY;
            if (dx * dx + dy * dy > radiusSquared) {
                continue;
            }
            const int index = IndexOf(px, py);
            if (cells_[index].species == kEmptySpecies) {
                cells_[index].species = static_cast<int16_t>(speciesId);
                cells_[index].age = 0;
                cells_[index].memory = 120;
            }
        }
    }
    MarkMetricsDirty();
}

void World::ScatterSeeds(int speciesId, int count, int radius) {
    if (speciesId < 0 || speciesId >= static_cast<int>(lifeforms_.size())) {
        return;
    }
    for (int i = 0; i < count; ++i) {
        const int x = static_cast<int>(Hash64(setup_.seed + static_cast<uint64_t>(speciesId * 101 + i * 23)) % static_cast<uint64_t>(setup_.width));
        const int y = static_cast<int>(Hash64(setup_.seed + static_cast<uint64_t>(speciesId * 211 + i * 47)) % static_cast<uint64_t>(setup_.height));
        const int radiusSquared = radius * radius;
        for (int py = y - radius; py <= y + radius; ++py) {
            for (int px = x - radius; px <= x + radius; ++px) {
                const int dx = px - x;
                const int dy = py - y;
                if (dx * dx + dy * dy > radiusSquared) {
                    continue;
                }
                const int wx = px;
                const int wy = py;
                if (!InBounds(wx, wy)) {
                    continue;
                }
                const int index = IndexOf(wx, wy);
                if (cells_[index].species == kEmptySpecies) {
                    cells_[index].species = static_cast<int16_t>(speciesId);
                    cells_[index].age = 0;
                    cells_[index].memory = 120;
                }
            }
        }
    }
    MarkMetricsDirty();
}

void World::RefreshMetrics() {
    if (!metricsDirty_) {
        return;
    }
    metrics_.aliveCells = 0;
    metrics_.reports.clear();
    metrics_.reports.resize(lifeforms_.size());
    activeIndices_.clear();
    activeIndices_.reserve(metrics_.aliveCells + 1024);
    for (size_t i = 0; i < lifeforms_.size(); ++i) {
        metrics_.reports[i].id = lifeforms_[i].id;
    }
    for (int index = 0; index < static_cast<int>(cells_.size()); ++index) {
        const auto& cell = cells_[index];
        if (cell.species == kEmptySpecies) {
            continue;
        }
        metrics_.aliveCells += 1;
        activeIndices_.push_back(index);
        if (cell.species >= 0 && cell.species < static_cast<int>(metrics_.reports.size())) {
            metrics_.reports[cell.species].population += 1;
        }
    }
    const int total = setup_.width * setup_.height;
    metrics_.occupancy = total > 0 ? static_cast<float>(metrics_.aliveCells) / static_cast<float>(total) : 0.0f;
    for (auto& report : metrics_.reports) {
        report.control = total > 0 ? static_cast<float>(report.population) / static_cast<float>(total) : 0.0f;
    }
    metrics_.totalVariants = 0;
    for (const auto& lifeform : lifeforms_) {
        if (lifeform.generation > 0 || lifeform.parentId >= 0) {
            metrics_.totalVariants += 1;
        }
    }
    RebuildActivityCaches();
    metricsDirty_ = false;
}

void World::Step(float dtSeconds, const RuntimeSettings& settings) {
    dtSeconds = std::max(0.0f, dtSeconds);
    const RuntimeSettings sanitizedSettings = SanitizeRuntimeSettings(settings, std::max(8, LifeformCount()));
    RefreshMetrics();
    if (!sanitizedSettings.deterministic) {
        nondeterministicSalt_ = Hash64(nondeterministicSalt_ + stepSerial_ + 1);
    }
    stepSerial_ += 1;

    for (auto& flash : battleFlashes_) {
        flash.ttl -= std::max(0.016f, dtSeconds * 2.0f);
    }
    battleFlashes_.erase(std::remove_if(battleFlashes_.begin(), battleFlashes_.end(), [](const BattleFlash& flash) {
                            return flash.ttl <= 0.0f;
                        }),
                        battleFlashes_.end());

    RunGrowthPass(sanitizedSettings, dtSeconds);
    RunConflictAndDecayPass(sanitizedSettings, dtSeconds);
    RunMutationAndConsolidationPass(sanitizedSettings, dtSeconds);
    metricsDirty_ = true;
    tickRemainder_ += StepScale(dtSeconds);
    const uint64_t wholeTicks = static_cast<uint64_t>(std::floor(tickRemainder_));
    metrics_.tick += wholeTicks;
    tickRemainder_ -= static_cast<float>(wholeTicks);
    RefreshMetrics();
    RunAutonomousAgentPass(sanitizedSettings, dtSeconds);
}

}  // namespace genesis
