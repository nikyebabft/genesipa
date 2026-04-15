#include "simulation.hpp"

#include <array>

namespace genesis {

namespace {

uint32_t PackColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return (static_cast<uint32_t>(r) << 24) | (static_cast<uint32_t>(g) << 16) |
           (static_cast<uint32_t>(b) << 8) | static_cast<uint32_t>(a);
}

Lifeform MakeLifeformPreset(int id,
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

}  // namespace

std::vector<ScenarioDefinition> World::ScenarioCatalog() {
    return {
        {"classic-life", "Classic Life", "Conway-inspired emergence with no warfare or mutation."},
        {"predator-prey", "Predator vs Prey", "A fragile chase between explosive growth and selective violence."},
        {"three-way-war", "Three-Way War", "Rock-paper-scissors territory warfare between three asymmetrical species."},
        {"alliance-collapse", "Alliance Collapse", "Two allied species initially unite, then drift apart under mutation pressure."},
        {"chaos-mutation", "Chaos Mutation", "High-variance evolution with constant strain divergence."},
        {"territory-empire", "Territory Empire", "Large regional blocs stabilized by pressure and encirclement."},
        {"fragile-ecosystem", "Fragile Ecosystem", "Tight ecological margins where small nudges cause collapse."},
    };
}

void World::BuildClassicLife() {
    Reset(GridSetup{.width = 180, .height = 120, .resourceDensity = 0.50f, .seed = 1447});
    lifeforms_.clear();
    int id = CreateDefaultLifeform("Conway Bloom");
    Lifeform* lf = GetMutableLifeform(id);
    if (lf != nullptr) {
        lf->battleEnabled = false;
        lf->growthRate = 0.26f;
        lf->decayRate = 0.030f;
        lf->mutation.rateMin = 0.0f;
        lf->mutation.rateMax = 0.0f;
        lf->aggression = 0.0f;
        lf->rules = {
            GeneticRule{.label = "Birth at Three", .minFriendly = 3, .maxFriendly = 3, .minEnemies = 0, .maxEnemies = 0, .minEmpty = 0, .minAllies = 0, .minAge = 0, .maxEdgeProximity = 8, .minResource = 0.0f, .growthBonus = 0.34f, .battleBonus = 0.0f, .defenseBonus = 0.0f, .survivalBonus = 0.0f, .mutationBonus = 0.0f},
            GeneticRule{.label = "Stay at Two or Three", .minFriendly = 2, .maxFriendly = 3, .minEnemies = 0, .maxEnemies = 0, .minEmpty = 0, .minAllies = 0, .minAge = 0, .maxEdgeProximity = 8, .minResource = 0.0f, .growthBonus = 0.02f, .battleBonus = 0.0f, .defenseBonus = 0.08f, .survivalBonus = 0.20f, .mutationBonus = 0.0f},
        };
    }
    ScatterSeeds(id, 16, 2);
}

void World::BuildPredatorPrey() {
    Reset(GridSetup{.width = 220, .height = 150, .resourceDensity = 0.62f, .seed = 9421});
    lifeforms_.clear();
    int prey = AddLifeform(MakeLifeformPreset(0, "Bloom Herd", PackColor(94, 220, 160), PackColor(16, 56, 48), 0.34f, 0.022f, 0.10f, 0.65f, 0.15f, 0.82f));
    int predator = AddLifeform(MakeLifeformPreset(1, "Cinder Talon", PackColor(255, 96, 84), PackColor(64, 18, 20), 0.13f, 0.015f, 0.58f, 1.30f, 0.82f, 0.35f));
    lifeforms_[prey].battleEnabled = false;
    lifeforms_[prey].mutation.rateMax = 0.010f;
    lifeforms_[predator].growthRate = 0.10f;
    lifeforms_[predator].hostility[prey] = 0.95f;
    lifeforms_[prey].hostility[predator] = 0.70f;
    ScatterSeeds(prey, 28, 3);
    ScatterSeeds(predator, 10, 2);
}

void World::BuildThreeWayWar() {
    Reset(GridSetup{.width = 260, .height = 170, .resourceDensity = 0.48f, .seed = 3123});
    lifeforms_.clear();
    int a = AddLifeform(MakeLifeformPreset(0, "Azur League", PackColor(96, 176, 255), PackColor(20, 42, 78), 0.24f, 0.016f, 0.42f, 1.15f, 0.50f, 0.55f));
    int b = AddLifeform(MakeLifeformPreset(1, "Vermilion Pact", PackColor(255, 102, 96), PackColor(80, 22, 24), 0.20f, 0.018f, 0.58f, 0.92f, 0.76f, 0.45f));
    int c = AddLifeform(MakeLifeformPreset(2, "Golden Choir", PackColor(245, 190, 78), PackColor(72, 52, 18), 0.28f, 0.021f, 0.25f, 0.84f, 0.30f, 0.80f));
    lifeforms_[a].hostility[b] = 0.92f;
    lifeforms_[a].hostility[c] = 0.35f;
    lifeforms_[b].hostility[c] = 0.90f;
    lifeforms_[b].hostility[a] = 0.36f;
    lifeforms_[c].hostility[a] = 0.94f;
    lifeforms_[c].hostility[b] = 0.38f;
    ScatterSeeds(a, 18, 3);
    ScatterSeeds(b, 18, 3);
    ScatterSeeds(c, 18, 3);
}

void World::BuildAllianceCollapse() {
    Reset(GridSetup{.width = 250, .height = 170, .resourceDensity = 0.57f, .seed = 7129});
    lifeforms_.clear();
    int a = AddLifeform(MakeLifeformPreset(0, "Moss Accord", PackColor(92, 232, 151), PackColor(20, 62, 46), 0.23f, 0.015f, 0.30f, 1.10f, 0.35f, 0.62f));
    int b = AddLifeform(MakeLifeformPreset(1, "Azure Accord", PackColor(120, 214, 255), PackColor(14, 38, 64), 0.21f, 0.016f, 0.28f, 1.06f, 0.30f, 0.64f));
    int c = AddLifeform(MakeLifeformPreset(2, "Rift Host", PackColor(255, 120, 118), PackColor(72, 20, 24), 0.17f, 0.013f, 0.62f, 1.35f, 0.84f, 0.42f));
    lifeforms_[a].hostility[b] = 0.05f;
    lifeforms_[b].hostility[a] = 0.05f;
    lifeforms_[a].mutation.rateMax = 0.045f;
    lifeforms_[b].mutation.rateMax = 0.045f;
    lifeforms_[c].mutation.rateMax = 0.020f;
    ScatterSeeds(a, 16, 3);
    ScatterSeeds(b, 16, 3);
    ScatterSeeds(c, 14, 3);
}

void World::BuildChaosMutation() {
    Reset(GridSetup{.width = 280, .height = 180, .resourceDensity = 0.60f, .seed = 8601});
    lifeforms_.clear();
    for (int i = 0; i < 4; ++i) {
        const int id = CreateDefaultLifeform("Strain " + std::to_string(i + 1));
        lifeforms_[id].mutation.rateMin = 0.012f;
        lifeforms_[id].mutation.rateMax = 0.095f;
        lifeforms_[id].mutation.stability = 0.25f + 0.10f * i;
        lifeforms_[id].aggression = 0.25f + 0.18f * i;
        lifeforms_[id].battleRate = 0.18f + 0.09f * i;
    }
    ScatterSeeds(0, 22, 3);
    ScatterSeeds(1, 22, 3);
    ScatterSeeds(2, 22, 3);
    ScatterSeeds(3, 22, 3);
}

void World::BuildTerritoryEmpire() {
    Reset(GridSetup{.width = 320, .height = 190, .resourceDensity = 0.50f, .seed = 5042});
    lifeforms_.clear();
    int a = CreateDefaultLifeform("Imperium North");
    int b = CreateDefaultLifeform("Imperium West");
    int c = CreateDefaultLifeform("Imperium East");
    for (int id : {a, b, c}) {
        lifeforms_[id].pressureBonus = 0.95f;
        lifeforms_[id].encirclementBonus = 0.72f;
        lifeforms_[id].defense = 1.35f;
        lifeforms_[id].growthRate = 0.18f;
        lifeforms_[id].expansionBias = 0.42f;
        lifeforms_[id].rules.push_back(GeneticRule{.label = "Empire Core", .minFriendly = 5, .maxFriendly = 8, .minEnemies = 0, .maxEnemies = 2, .minEmpty = 0, .minAllies = 0, .minAge = 4, .maxEdgeProximity = 8, .minResource = 0.0f, .growthBonus = 0.01f, .battleBonus = 0.02f, .defenseBonus = 0.16f, .survivalBonus = 0.15f, .mutationBonus = -0.03f});
    }
    ScatterSeeds(a, 14, 4);
    ScatterSeeds(b, 14, 4);
    ScatterSeeds(c, 14, 4);
}

void World::BuildFragileEcosystem() {
    Reset(GridSetup{.width = 240, .height = 160, .resourceDensity = 0.66f, .seed = 2219});
    lifeforms_.clear();
    for (int i = 0; i < 5; ++i) {
        const int id = CreateDefaultLifeform("Niche " + std::to_string(i + 1));
        lifeforms_[id].growthRate = 0.16f + 0.02f * i;
        lifeforms_[id].decayRate = 0.014f + 0.003f * (i % 2);
        lifeforms_[id].battleRate = 0.18f + 0.05f * (i % 3);
        lifeforms_[id].preferredResource = 0.12f + 0.18f * i;
        lifeforms_[id].resourceTolerance = 0.16f;
        lifeforms_[id].mutation.rateMax = 0.015f;
    }
    for (size_t i = 0; i < lifeforms_.size(); ++i) {
        for (size_t j = 0; j < lifeforms_.size(); ++j) {
            if (i != j) {
                lifeforms_[i].hostility[j] = 0.45f + 0.10f * static_cast<float>((i + j) % 3);
            }
        }
    }
    for (int i = 0; i < 5; ++i) {
        ScatterSeeds(i, 10, 2);
    }
}

void World::LoadScenario(const std::string& id) {
    if (id == "classic-life") {
        BuildClassicLife();
    } else if (id == "predator-prey") {
        BuildPredatorPrey();
    } else if (id == "three-way-war") {
        BuildThreeWayWar();
    } else if (id == "alliance-collapse") {
        BuildAllianceCollapse();
    } else if (id == "chaos-mutation") {
        BuildChaosMutation();
    } else if (id == "territory-empire") {
        BuildTerritoryEmpire();
    } else if (id == "fragile-ecosystem") {
        BuildFragileEcosystem();
    } else {
        Reset(GridSetup{});
        lifeforms_.clear();
        CreateDefaultLifeform("Aurora");
        CreateDefaultLifeform("Ember");
        ScatterSeeds(0, 10, 3);
        ScatterSeeds(1, 10, 3);
    }
    RefreshMetrics();
}

}  // namespace genesis
