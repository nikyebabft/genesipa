#include "simulation.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>

namespace genesis {

namespace {

constexpr uint32_t kWorldMagic = 0x31474757;     // WGG1
constexpr uint32_t kLifeformMagic = 0x3147474C;  // LGG1
constexpr uint32_t kFileVersion = 4;
constexpr uint32_t kMinimumWorldVersion = 1;
constexpr uint32_t kMinimumLifeformVersion = 1;

template <typename T>
void WritePod(std::ostream& out, const T& value) {
    out.write(reinterpret_cast<const char*>(&value), sizeof(T));
}

template <typename T>
bool ReadPod(std::istream& in, T& value) {
    in.read(reinterpret_cast<char*>(&value), sizeof(T));
    return static_cast<bool>(in);
}

void WriteBool(std::ostream& out, bool value) {
    const uint8_t encoded = value ? 1u : 0u;
    WritePod(out, encoded);
}

bool ReadBool(std::istream& in, bool& value) {
    uint8_t encoded = 0;
    if (!ReadPod(in, encoded)) {
        return false;
    }
    value = encoded != 0;
    return true;
}

void WriteString(std::ostream& out, const std::string& value) {
    const uint32_t length = static_cast<uint32_t>(value.size());
    WritePod(out, length);
    if (!value.empty()) {
        out.write(value.data(), static_cast<std::streamsize>(value.size()));
    }
}

bool ReadBoundedString(std::istream& in, std::string& value, uint32_t maxLength) {
    uint32_t length = 0;
    if (!ReadPod(in, length) || length > maxLength) {
        return false;
    }
    value.assign(length, '\0');
    if (length > 0) {
        in.read(value.data(), static_cast<std::streamsize>(length));
    }
    return static_cast<bool>(in);
}

void WriteCell(std::ostream& out, const CellState& cell) {
    WritePod(out, cell.species);
    WritePod(out, cell.age);
    WritePod(out, cell.memory);
}

bool ReadCell(std::istream& in, CellState& cell) {
    return ReadPod(in, cell.species) && ReadPod(in, cell.age) && ReadPod(in, cell.memory);
}

bool ValidateWorldDimensions(int width, int height) {
    return width >= 10 && width <= kMaxGridWidth && height >= 10 && height <= kMaxGridHeight;
}

bool ValidateCounts(uint32_t lifeformCount, uint32_t cellCount, int width, int height) {
    const uint64_t expectedCells = static_cast<uint64_t>(width) * static_cast<uint64_t>(height);
    return lifeformCount <= static_cast<uint32_t>(kMaxSpecies) && cellCount == expectedCells;
}

bool ValidateLifeformCounts(uint32_t hostilityCount, uint32_t ruleCount, uint32_t maxHostility) {
    return hostilityCount <= maxHostility && ruleCount <= kMaxRulesPerLifeform;
}

std::string TrimmedStem(const std::string& name) {
    std::string out;
    out.reserve(name.size());
    for (char ch : name) {
        if (std::isalnum(static_cast<unsigned char>(ch))) {
            out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
        } else if (ch == ' ' || ch == '-' || ch == '_') {
            out.push_back('-');
        }
    }
    while (!out.empty() && out.back() == '-') {
        out.pop_back();
    }
    if (out.empty()) {
        out = "item";
    }
    return out;
}

std::string FormatVersionRange(uint32_t minimumVersion, uint32_t maximumVersion) {
    return "v" + std::to_string(minimumVersion) + " to v" + std::to_string(maximumVersion);
}

std::string BuildUnsupportedFormatMessage(const char* kind, uint32_t version, uint32_t minimumVersion, uint32_t maximumVersion) {
    if (version > maximumVersion) {
        return std::string("That ") + kind + " was created by a newer Genesis Grid build (file version v" + std::to_string(version) +
               "). This build supports " + FormatVersionRange(minimumVersion, maximumVersion) + ".";
    }
    return std::string("That ") + kind + " uses unsupported file version v" + std::to_string(version) + ". This build supports " +
           FormatVersionRange(minimumVersion, maximumVersion) + ".";
}

std::string BuildLegacyNotice(const char* kind, uint32_t version) {
    return std::string("Loaded legacy ") + kind + " format v" + std::to_string(version) +
           ". Missing newer fields were defaulted to keep it compatible.";
}

}  // namespace

bool World::SaveWorld(const std::filesystem::path& path) const {
    ClearError();
    ClearNotice();
    try {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream out(path, std::ios::binary);
        if (!out) {
            SetError("Could not create the world save file at " + path.string() + ".");
            return false;
        }

        WritePod(out, kWorldMagic);
        WritePod(out, kFileVersion);
        WritePod(out, setup_.width);
        WritePod(out, setup_.height);
        WritePod(out, setup_.resourceDensity);
        WritePod(out, setup_.seed);
        WritePod(out, nondeterministicSalt_);
        const uint32_t lifeformCount = static_cast<uint32_t>(lifeforms_.size());
        const uint32_t cellCount = static_cast<uint32_t>(cells_.size());
        WritePod(out, lifeformCount);
        WritePod(out, cellCount);

        for (const auto& lifeform : lifeforms_) {
            WritePod(out, lifeform.id);
            WriteString(out, lifeform.name);
            WritePod(out, lifeform.primaryColor);
            WritePod(out, lifeform.accentColor);
            WritePod(out, lifeform.pattern);
            WritePod(out, lifeform.opacity);
            WritePod(out, lifeform.glow);
            WritePod(out, lifeform.growthRate);
            WritePod(out, lifeform.decayRate);
            WritePod(out, lifeform.battleRate);
            WriteBool(out, lifeform.battleEnabled);
            WritePod(out, lifeform.defense);
            WritePod(out, lifeform.aggression);
            WritePod(out, lifeform.expansionBias);
            WritePod(out, lifeform.strength);
            WriteBool(out, lifeform.autonomousAgent);
            WritePod(out, lifeform.artiPoints);
            WritePod(out, lifeform.preferredResource);
            WritePod(out, lifeform.resourceTolerance);
            WritePod(out, lifeform.pressureBonus);
            WritePod(out, lifeform.encirclementBonus);
            WritePod(out, lifeform.originX);
            WritePod(out, lifeform.originY);
            WritePod(out, lifeform.generation);
            WritePod(out, lifeform.parentId);
            WritePod(out, lifeform.mutation.rateMin);
            WritePod(out, lifeform.mutation.rateMax);
            WritePod(out, lifeform.mutation.stability);
            WritePod(out, lifeform.mutation.stressTrigger);
            WritePod(out, lifeform.mutation.dominanceTrigger);

            const uint32_t hostilityCount = static_cast<uint32_t>(lifeform.hostility.size());
            const uint32_t ruleCount = static_cast<uint32_t>(lifeform.rules.size());
            WritePod(out, hostilityCount);
            WritePod(out, ruleCount);
            for (float hostility : lifeform.hostility) {
                WritePod(out, hostility);
            }
            for (const auto& rule : lifeform.rules) {
                WriteString(out, rule.label);
                WritePod(out, rule.minFriendly);
                WritePod(out, rule.maxFriendly);
                WritePod(out, rule.minEnemies);
                WritePod(out, rule.maxEnemies);
                WritePod(out, rule.minEmpty);
                WritePod(out, rule.minAllies);
                WritePod(out, rule.minAge);
                WritePod(out, rule.maxEdgeProximity);
                WritePod(out, rule.minResource);
                WritePod(out, rule.growthBonus);
                WritePod(out, rule.battleBonus);
                WritePod(out, rule.defenseBonus);
                WritePod(out, rule.survivalBonus);
                WritePod(out, rule.mutationBonus);
            }
        }

        out.write(reinterpret_cast<const char*>(resources_.data()), static_cast<std::streamsize>(resources_.size()));
        for (const auto& cell : cells_) {
            WriteCell(out, cell);
        }
        if (!out) {
            SetError("The world save file was interrupted before it finished writing.");
            return false;
        }
        return true;
    } catch (const std::exception& ex) {
        SetError(std::string("Failed to save world: ") + ex.what());
        return false;
    }
}

bool World::LoadWorld(const std::filesystem::path& path) {
    ClearError();
    ClearNotice();
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            SetError("Could not open that world save at " + path.string() + ".");
            return false;
        }

        uint32_t magic = 0;
        uint32_t version = 0;
        if (!ReadPod(in, magic) || !ReadPod(in, version)) {
            SetError("That world file is truncated before its format header.");
            return false;
        }
        if (magic != kWorldMagic) {
            SetError("That file is not a Genesis Grid world save.");
            return false;
        }
        if (version < kMinimumWorldVersion || version > kFileVersion) {
            SetError(BuildUnsupportedFormatMessage("world save", version, kMinimumWorldVersion, kFileVersion));
            return false;
        }
        if (version < kFileVersion) {
            SetNotice(BuildLegacyNotice("world save", version));
        }

        GridSetup loadedSetup;
        uint8_t legacyWrapEdges = 0;
        if (!ReadPod(in, loadedSetup.width) || !ReadPod(in, loadedSetup.height)) {
            SetError("The world file is missing its grid dimensions.");
            return false;
        }
        if (version < 3 && !ReadPod(in, legacyWrapEdges)) {
            SetError("The world file is missing legacy edge settings.");
            return false;
        }
        if (!ReadPod(in, loadedSetup.resourceDensity) || !ReadPod(in, loadedSetup.seed) || !ReadPod(in, nondeterministicSalt_)) {
            SetError("The world file header is incomplete.");
            return false;
        }

        uint32_t lifeformCount = 0;
        uint32_t cellCount = 0;
        if (!ReadPod(in, lifeformCount) || !ReadPod(in, cellCount)) {
            SetError("The world file is missing lifeform or cell counts.");
            return false;
        }
        if (!ValidateWorldDimensions(loadedSetup.width, loadedSetup.height)) {
            SetError("That world uses unsupported grid dimensions (" + std::to_string(loadedSetup.width) + "x" + std::to_string(loadedSetup.height) + ").");
            return false;
        }
        if (!ValidateCounts(lifeformCount, cellCount, loadedSetup.width, loadedSetup.height)) {
            SetError("That world file requests invalid counts (lifeforms=" + std::to_string(lifeformCount) + ", cells=" + std::to_string(cellCount) + ").");
            return false;
        }

        std::vector<Lifeform> loadedLifeforms;
        loadedLifeforms.reserve(lifeformCount);
        for (uint32_t i = 0; i < lifeformCount; ++i) {
            Lifeform lifeform;
            uint32_t hostilityCount = 0;
            uint32_t ruleCount = 0;
            if (!ReadPod(in, lifeform.id) || !ReadBoundedString(in, lifeform.name, kMaxSerializedStringBytes) || !ReadPod(in, lifeform.primaryColor) ||
                !ReadPod(in, lifeform.accentColor) || !ReadPod(in, lifeform.pattern) || !ReadPod(in, lifeform.opacity) || !ReadPod(in, lifeform.glow) ||
                !ReadPod(in, lifeform.growthRate) || !ReadPod(in, lifeform.decayRate) || !ReadPod(in, lifeform.battleRate)) {
                SetError("A lifeform record inside the world file is truncated.");
                return false;
            }

            if (!ReadBool(in, lifeform.battleEnabled) || !ReadPod(in, lifeform.defense) || !ReadPod(in, lifeform.aggression) ||
                !ReadPod(in, lifeform.expansionBias)) {
                SetError("A lifeform record inside the world file has invalid combat values.");
                return false;
            }
            if (version >= 2) {
                if (!ReadPod(in, lifeform.strength)) {
                    SetError("A lifeform record inside the world file is missing its strength value.");
                    return false;
                }
            } else {
                lifeform.strength = 1.0f;
            }
            if (version >= 4) {
                if (!ReadBool(in, lifeform.autonomousAgent) || !ReadPod(in, lifeform.artiPoints)) {
                    SetError("A lifeform record inside the world file is missing autonomous-agent data.");
                    return false;
                }
            } else {
                lifeform.autonomousAgent = false;
                lifeform.artiPoints = 0.0f;
            }
            lifeform.aiActionCooldown = 0.0f;
            if (!ReadPod(in, lifeform.preferredResource) || !ReadPod(in, lifeform.resourceTolerance) || !ReadPod(in, lifeform.pressureBonus) ||
                !ReadPod(in, lifeform.encirclementBonus) || !ReadPod(in, lifeform.originX) || !ReadPod(in, lifeform.originY) ||
                !ReadPod(in, lifeform.generation) || !ReadPod(in, lifeform.parentId) || !ReadPod(in, lifeform.mutation.rateMin) ||
                !ReadPod(in, lifeform.mutation.rateMax) || !ReadPod(in, lifeform.mutation.stability) || !ReadPod(in, lifeform.mutation.stressTrigger) ||
                !ReadPod(in, lifeform.mutation.dominanceTrigger) || !ReadPod(in, hostilityCount) || !ReadPod(in, ruleCount)) {
                SetError("A lifeform record inside the world file is incomplete.");
                return false;
            }
            if (!ValidateLifeformCounts(hostilityCount, ruleCount, lifeformCount)) {
                SetError("That world file contains too many relationships or rules (relationships=" + std::to_string(hostilityCount) +
                         ", rules=" + std::to_string(ruleCount) + ").");
                return false;
            }

            lifeform.hostility.resize(hostilityCount);
            for (uint32_t h = 0; h < hostilityCount; ++h) {
                if (!ReadPod(in, lifeform.hostility[h])) {
                    SetError("That world file ended while reading hostility values.");
                    return false;
                }
            }
            lifeform.rules.resize(ruleCount);
            for (uint32_t r = 0; r < ruleCount; ++r) {
                auto& rule = lifeform.rules[r];
                if (!ReadBoundedString(in, rule.label, kMaxSerializedStringBytes) || !ReadPod(in, rule.minFriendly) || !ReadPod(in, rule.maxFriendly) ||
                    !ReadPod(in, rule.minEnemies) || !ReadPod(in, rule.maxEnemies) || !ReadPod(in, rule.minEmpty) || !ReadPod(in, rule.minAllies) ||
                    !ReadPod(in, rule.minAge) || !ReadPod(in, rule.maxEdgeProximity) || !ReadPod(in, rule.minResource) ||
                    !ReadPod(in, rule.growthBonus) || !ReadPod(in, rule.battleBonus) || !ReadPod(in, rule.defenseBonus) ||
                    !ReadPod(in, rule.survivalBonus) || !ReadPod(in, rule.mutationBonus)) {
                    SetError("That world file ended while reading genetic rules.");
                    return false;
                }
            }
            lifeform = SanitizeLifeform(lifeform, static_cast<int>(lifeformCount), static_cast<int>(i));
            loadedLifeforms.push_back(std::move(lifeform));
        }

        std::vector<uint8_t> loadedResources(cellCount);
        in.read(reinterpret_cast<char*>(loadedResources.data()), static_cast<std::streamsize>(loadedResources.size()));
        if (!in) {
            SetError("That world file ended while reading resource data.");
            return false;
        }

        std::vector<CellState> loadedCells(cellCount);
        if (version >= 3) {
            for (auto& cell : loadedCells) {
                if (!ReadCell(in, cell)) {
                    SetError("That world file ended while reading cell states.");
                    return false;
                }
                if (cell.species < kEmptySpecies || cell.species >= static_cast<int>(lifeformCount)) {
                    cell = CellState{};
                }
            }
        } else {
            in.read(reinterpret_cast<char*>(loadedCells.data()), static_cast<std::streamsize>(loadedCells.size() * sizeof(CellState)));
            if (!in) {
                SetError("That legacy world file ended while reading cell states.");
                return false;
            }
            for (auto& cell : loadedCells) {
                if (cell.species < kEmptySpecies || cell.species >= static_cast<int>(lifeformCount)) {
                    cell = CellState{};
                }
            }
        }

        Reset(SanitizeGridSetup(loadedSetup));
        lifeforms_ = std::move(loadedLifeforms);
        NormalizeLifeformIds();
        EnsureRelationshipMatrix();
        resources_ = std::move(loadedResources);
        cells_ = std::move(loadedCells);
        workA_ = cells_;
        workB_ = cells_;
        battleFlashes_.clear();
        stepSerial_ = 0;
        tickRemainder_ = 0.0f;
        MarkMetricsDirty();
        RefreshMetrics();
        return true;
    } catch (const std::exception& ex) {
        SetError(std::string("Failed to load world: ") + ex.what());
        return false;
    }
}

bool World::ExportLifeform(int speciesId, const std::filesystem::path& path) const {
    ClearError();
    ClearNotice();
    const Lifeform* lifeform = GetLifeform(speciesId);
    if (lifeform == nullptr) {
        SetError("No lifeform is selected for export.");
        return false;
    }

    try {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream out(path, std::ios::binary);
        if (!out) {
            SetError("Could not create the lifeform export file at " + path.string() + ".");
            return false;
        }

        WritePod(out, kLifeformMagic);
        WritePod(out, kFileVersion);
        WritePod(out, lifeform->id);
        WriteString(out, lifeform->name);
        WritePod(out, lifeform->primaryColor);
        WritePod(out, lifeform->accentColor);
        WritePod(out, lifeform->pattern);
        WritePod(out, lifeform->opacity);
        WritePod(out, lifeform->glow);
        WritePod(out, lifeform->growthRate);
        WritePod(out, lifeform->decayRate);
        WritePod(out, lifeform->battleRate);
        WriteBool(out, lifeform->battleEnabled);
        WritePod(out, lifeform->defense);
        WritePod(out, lifeform->aggression);
        WritePod(out, lifeform->expansionBias);
        WritePod(out, lifeform->strength);
        WriteBool(out, lifeform->autonomousAgent);
        WritePod(out, lifeform->artiPoints);
        WritePod(out, lifeform->preferredResource);
        WritePod(out, lifeform->resourceTolerance);
        WritePod(out, lifeform->pressureBonus);
        WritePod(out, lifeform->encirclementBonus);
        WritePod(out, lifeform->originX);
        WritePod(out, lifeform->originY);
        WritePod(out, lifeform->generation);
        WritePod(out, lifeform->parentId);
        WritePod(out, lifeform->mutation.rateMin);
        WritePod(out, lifeform->mutation.rateMax);
        WritePod(out, lifeform->mutation.stability);
        WritePod(out, lifeform->mutation.stressTrigger);
        WritePod(out, lifeform->mutation.dominanceTrigger);

        const uint32_t hostilityCount = static_cast<uint32_t>(lifeform->hostility.size());
        const uint32_t ruleCount = static_cast<uint32_t>(lifeform->rules.size());
        WritePod(out, hostilityCount);
        WritePod(out, ruleCount);
        for (float hostility : lifeform->hostility) {
            WritePod(out, hostility);
        }
        for (const auto& rule : lifeform->rules) {
            WriteString(out, rule.label);
            WritePod(out, rule.minFriendly);
            WritePod(out, rule.maxFriendly);
            WritePod(out, rule.minEnemies);
            WritePod(out, rule.maxEnemies);
            WritePod(out, rule.minEmpty);
            WritePod(out, rule.minAllies);
            WritePod(out, rule.minAge);
            WritePod(out, rule.maxEdgeProximity);
            WritePod(out, rule.minResource);
            WritePod(out, rule.growthBonus);
            WritePod(out, rule.battleBonus);
            WritePod(out, rule.defenseBonus);
            WritePod(out, rule.survivalBonus);
            WritePod(out, rule.mutationBonus);
        }
        if (!out) {
            SetError("The lifeform export was interrupted before it finished writing.");
            return false;
        }
        return true;
    } catch (const std::exception& ex) {
        SetError(std::string("Failed to export lifeform: ") + ex.what());
        return false;
    }
}

bool World::ImportLifeform(const std::filesystem::path& path, int* outId) {
    ClearError();
    ClearNotice();
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            SetError("Could not open that lifeform export at " + path.string() + ".");
            return false;
        }

        uint32_t magic = 0;
        uint32_t version = 0;
        if (!ReadPod(in, magic) || !ReadPod(in, version)) {
            SetError("That lifeform export is truncated before its format header.");
            return false;
        }
        if (magic != kLifeformMagic) {
            SetError("That file is not a Genesis Grid lifeform export.");
            return false;
        }
        if (version < kMinimumLifeformVersion || version > kFileVersion) {
            SetError(BuildUnsupportedFormatMessage("lifeform export", version, kMinimumLifeformVersion, kFileVersion));
            return false;
        }
        if (version < kFileVersion) {
            SetNotice(BuildLegacyNotice("lifeform export", version));
        }

        Lifeform lifeform;
        uint32_t hostilityCount = 0;
        uint32_t ruleCount = 0;
        if (!ReadPod(in, lifeform.id) || !ReadBoundedString(in, lifeform.name, kMaxSerializedStringBytes) || !ReadPod(in, lifeform.primaryColor) ||
            !ReadPod(in, lifeform.accentColor) || !ReadPod(in, lifeform.pattern) || !ReadPod(in, lifeform.opacity) || !ReadPod(in, lifeform.glow) ||
            !ReadPod(in, lifeform.growthRate) || !ReadPod(in, lifeform.decayRate) || !ReadPod(in, lifeform.battleRate)) {
            SetError("The lifeform export header is incomplete.");
            return false;
        }
        if (!ReadBool(in, lifeform.battleEnabled) || !ReadPod(in, lifeform.defense) || !ReadPod(in, lifeform.aggression) ||
            !ReadPod(in, lifeform.expansionBias)) {
            SetError("The lifeform export has invalid combat values.");
            return false;
        }
        if (version >= 2) {
            if (!ReadPod(in, lifeform.strength)) {
                SetError("The lifeform export is missing its strength value.");
                return false;
            }
        } else {
            lifeform.strength = 1.0f;
        }
        if (version >= 4) {
            if (!ReadBool(in, lifeform.autonomousAgent) || !ReadPod(in, lifeform.artiPoints)) {
                SetError("The lifeform export is missing autonomous-agent data.");
                return false;
            }
        } else {
            lifeform.autonomousAgent = false;
            lifeform.artiPoints = 0.0f;
        }
        lifeform.aiActionCooldown = 0.0f;
        if (!ReadPod(in, lifeform.preferredResource) || !ReadPod(in, lifeform.resourceTolerance) || !ReadPod(in, lifeform.pressureBonus) ||
            !ReadPod(in, lifeform.encirclementBonus) || !ReadPod(in, lifeform.originX) || !ReadPod(in, lifeform.originY) ||
            !ReadPod(in, lifeform.generation) || !ReadPod(in, lifeform.parentId) || !ReadPod(in, lifeform.mutation.rateMin) ||
            !ReadPod(in, lifeform.mutation.rateMax) || !ReadPod(in, lifeform.mutation.stability) || !ReadPod(in, lifeform.mutation.stressTrigger) ||
            !ReadPod(in, lifeform.mutation.dominanceTrigger) || !ReadPod(in, hostilityCount) || !ReadPod(in, ruleCount)) {
            SetError("The lifeform export is incomplete.");
            return false;
        }
        if (!ValidateLifeformCounts(hostilityCount, ruleCount, kMaxSpecies)) {
            SetError("That lifeform export contains too many relationships or rules (relationships=" + std::to_string(hostilityCount) +
                     ", rules=" + std::to_string(ruleCount) + ").");
            return false;
        }

        lifeform.hostility.resize(hostilityCount);
        for (uint32_t h = 0; h < hostilityCount; ++h) {
            if (!ReadPod(in, lifeform.hostility[h])) {
                SetError("That lifeform export ended while reading hostility values.");
                return false;
            }
        }
        lifeform.rules.resize(ruleCount);
        for (uint32_t r = 0; r < ruleCount; ++r) {
            auto& rule = lifeform.rules[r];
            if (!ReadBoundedString(in, rule.label, kMaxSerializedStringBytes) || !ReadPod(in, rule.minFriendly) || !ReadPod(in, rule.maxFriendly) ||
                !ReadPod(in, rule.minEnemies) || !ReadPod(in, rule.maxEnemies) || !ReadPod(in, rule.minEmpty) || !ReadPod(in, rule.minAllies) ||
                !ReadPod(in, rule.minAge) || !ReadPod(in, rule.maxEdgeProximity) || !ReadPod(in, rule.minResource) ||
                !ReadPod(in, rule.growthBonus) || !ReadPod(in, rule.battleBonus) || !ReadPod(in, rule.defenseBonus) ||
                !ReadPod(in, rule.survivalBonus) || !ReadPod(in, rule.mutationBonus)) {
                SetError("That lifeform export ended while reading genetic rules.");
                return false;
            }
        }

        lifeform = SanitizeLifeform(lifeform);
        lifeform.id = 0;
        const int newSlot = AddLifeform(lifeform);
        if (newSlot < 0) {
            SetError("Could not import the lifeform because the world is already at its lineage cap.");
            return false;
        }
        if (outId != nullptr) {
            *outId = newSlot;
        }
        return true;
    } catch (const std::exception& ex) {
        SetError(std::string("Failed to import lifeform: ") + ex.what());
        return false;
    }
}

std::string SanitizeFileStem(const std::string& input) {
    return TrimmedStem(input);
}

std::vector<std::string> ListFilesWithExtension(const std::filesystem::path& folder, const std::string& extension) {
    std::vector<std::string> files;
    std::error_code ec;
    if (!std::filesystem::exists(folder, ec)) {
        return files;
    }
    for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
        if (ec) {
            files.clear();
            return files;
        }
        if (entry.is_regular_file() && entry.path().extension() == extension) {
            files.push_back(entry.path().filename().string());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

}  // namespace genesis
