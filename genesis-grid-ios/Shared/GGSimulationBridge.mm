#import "GGSimulationBridge.h"

#include "Engine/simulation.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace {

struct RGBA {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 255;
};

static NSString *ToNSString(const std::string &value) {
    return [[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding] ?: @"";
}

static RGBA UnpackColor(uint32_t packed) {
    return RGBA{
        .r = static_cast<uint8_t>((packed >> 24) & 0xff),
        .g = static_cast<uint8_t>((packed >> 16) & 0xff),
        .b = static_cast<uint8_t>((packed >> 8) & 0xff),
        .a = static_cast<uint8_t>(packed & 0xff),
    };
}

static uint8_t Mix(uint8_t a, uint8_t b, float t) {
    const float clamped = std::clamp(t, 0.0f, 1.0f);
    return static_cast<uint8_t>(std::lround(static_cast<float>(a) + (static_cast<float>(b) - static_cast<float>(a)) * clamped));
}

static RGBA Blend(const RGBA &left, const RGBA &right, float t) {
    return RGBA{
        .r = Mix(left.r, right.r, t),
        .g = Mix(left.g, right.g, t),
        .b = Mix(left.b, right.b, t),
        .a = Mix(left.a, right.a, t),
    };
}

static std::vector<uint8_t> BuildFrame(const genesis::World &world) {
    const int width = world.Width();
    const int height = world.Height();
    const auto &cells = world.Cells();
    const auto &resources = world.Resources();
    const auto &flashes = world.BattleFlashes();

    std::unordered_map<int, float> flashByIndex;
    flashByIndex.reserve(flashes.size());
    for (const auto &flash : flashes) {
        const int index = world.IndexOf(flash.x, flash.y);
        flashByIndex[index] = std::max(flashByIndex[index], flash.ttl);
    }

    std::vector<uint8_t> bytes(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0);
    for (int index = 0; index < width * height; ++index) {
        const auto &cell = cells[static_cast<size_t>(index)];
        RGBA out{};

        if (cell.species == genesis::kEmptySpecies) {
            const float resource = static_cast<float>(resources[static_cast<size_t>(index)]) / 255.0f;
            out = RGBA{
                .r = Mix(8, 52, resource),
                .g = Mix(22, 112, resource),
                .b = Mix(28, 92, resource),
                .a = 255,
            };
        } else if (const auto *lifeform = world.GetLifeform(cell.species)) {
            const RGBA primary = UnpackColor(lifeform->primaryColor);
            const RGBA accent = UnpackColor(lifeform->accentColor);
            const float ageTone = static_cast<float>(cell.age) / 255.0f;
            const float resource = static_cast<float>(resources[static_cast<size_t>(index)]) / 255.0f;
            out = Blend(primary, accent, std::min(0.48f, ageTone * 0.38f));
            out = Blend(out, RGBA{240, 248, 230, 255}, resource * 0.14f);
            out.a = 255;
        }

        const auto flashIt = flashByIndex.find(index);
        if (flashIt != flashByIndex.end()) {
            out = Blend(out, RGBA{255, 245, 190, 255}, std::min(0.85f, flashIt->second * 0.9f));
        }

        const size_t base = static_cast<size_t>(index) * 4;
        bytes[base] = out.r;
        bytes[base + 1] = out.g;
        bytes[base + 2] = out.b;
        bytes[base + 3] = out.a;
    }

    return bytes;
}

}  // namespace

@interface GGSpeciesRecord ()

@property(nonatomic, readwrite) NSInteger speciesId;
@property(nonatomic, copy, readwrite) NSString *name;
@property(nonatomic, readwrite) NSInteger population;
@property(nonatomic, readwrite) uint32_t colorRGBA;

@end

@implementation GGSpeciesRecord

- (instancetype)initWithSpeciesId:(NSInteger)speciesId
                             name:(NSString *)name
                       population:(NSInteger)population
                        colorRGBA:(uint32_t)colorRGBA {
    self = [super init];
    if (self) {
        _speciesId = speciesId;
        _name = [name copy];
        _population = population;
        _colorRGBA = colorRGBA;
    }
    return self;
}

@end

@interface GGWorldMetricsSnapshot ()

@property(nonatomic, readwrite) long long tick;
@property(nonatomic, readwrite) NSInteger aliveCells;
@property(nonatomic, readwrite) NSInteger battlesThisTick;
@property(nonatomic, readwrite) NSInteger mutationsThisTick;
@property(nonatomic, readwrite) NSInteger totalVariants;
@property(nonatomic, readwrite) double occupancy;

@end

@implementation GGWorldMetricsSnapshot

- (instancetype)initWithTick:(long long)tick
                  aliveCells:(NSInteger)aliveCells
             battlesThisTick:(NSInteger)battlesThisTick
           mutationsThisTick:(NSInteger)mutationsThisTick
               totalVariants:(NSInteger)totalVariants
                   occupancy:(double)occupancy {
    self = [super init];
    if (self) {
        _tick = tick;
        _aliveCells = aliveCells;
        _battlesThisTick = battlesThisTick;
        _mutationsThisTick = mutationsThisTick;
        _totalVariants = totalVariants;
        _occupancy = occupancy;
    }
    return self;
}

@end

@implementation GGSimulationBridge {
    std::unique_ptr<genesis::World> _world;
    genesis::RuntimeSettings _settings;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _world = std::make_unique<genesis::World>();
        _settings.deterministic = true;
        _settings.autoMutation = true;
        _settings.workerThreads = 0;
        _settings.maxMutationVariantsPerTick = 3;
        _settings.maxDynamicLifeforms = 96;
        _settings.allowMutationVariants = true;
        _settings.mutationDriftScale = 0.05f;
        _settings.strengthFactor = 1.0f;
        [self resetWorldWithWidth:168 height:120 seed:1337 resourceDensity:0.57];
    }
    return self;
}

- (NSInteger)worldWidth {
    return _world ? _world->Width() : 0;
}

- (NSInteger)worldHeight {
    return _world ? _world->Height() : 0;
}

- (void)resetWorldWithWidth:(NSInteger)width
                     height:(NSInteger)height
                       seed:(NSInteger)seed
            resourceDensity:(double)resourceDensity {
    if (!_world) {
        return;
    }

    genesis::GridSetup setup;
    setup.width = std::clamp(static_cast<int>(width), 40, 320);
    setup.height = std::clamp(static_cast<int>(height), 40, 260);
    setup.seed = static_cast<uint64_t>(std::max<NSInteger>(1, seed));
    setup.resourceDensity = std::clamp(static_cast<float>(resourceDensity), 0.05f, 1.0f);
    _world->Reset(setup);

    _world->ClearLifeforms();
    const int bloom = _world->CreateDefaultLifeform("Bloom Chorus");
    const int ember = _world->CreateDefaultLifeform("Ember Relay");
    const int tide = _world->CreateDefaultLifeform("Tidal Choir");

    _world->SetLifeformHostility(bloom, ember, 0.86f);
    _world->SetLifeformHostility(ember, bloom, 0.76f);
    _world->SetLifeformHostility(tide, bloom, 0.32f);
    _world->SetLifeformHostility(tide, ember, 0.58f);

    _world->ScatterSeeds(bloom, 18, 3);
    _world->ScatterSeeds(ember, 14, 2);
    _world->ScatterSeeds(tide, 14, 3);
}

- (void)loadScenario:(NSString *)scenarioID {
    if (!_world) {
        return;
    }

    const char *value = scenarioID.UTF8String;
    _world->LoadScenario(value != nullptr ? std::string(value) : std::string("classic-life"));
}

- (void)stepWithDeltaTime:(double)deltaTime {
    if (!_world) {
        return;
    }

    _world->Step(std::clamp(static_cast<float>(deltaTime), 0.01f, 0.24f), _settings);
}

- (NSData *)copyFrameRGBA {
    if (!_world) {
        return [NSData data];
    }

    const std::vector<uint8_t> bytes = BuildFrame(*_world);
    return [NSData dataWithBytes:bytes.data() length:bytes.size()];
}

- (nullable GGWorldMetricsSnapshot *)metricsSnapshot {
    if (!_world) {
        return nil;
    }

    const auto &metrics = _world->Metrics();
    return [[GGWorldMetricsSnapshot alloc] initWithTick:static_cast<long long>(metrics.tick)
                                             aliveCells:metrics.aliveCells
                                        battlesThisTick:metrics.battlesThisTick
                                      mutationsThisTick:metrics.mutationsThisTick
                                          totalVariants:metrics.totalVariants
                                              occupancy:metrics.occupancy];
}

- (NSArray<GGSpeciesRecord *> *)speciesSnapshot {
    if (!_world) {
        return @[];
    }

    std::unordered_map<int, int> populations;
    for (const auto &report : _world->Metrics().reports) {
        populations[report.id] = report.population;
    }

    NSMutableArray<GGSpeciesRecord *> *records = [NSMutableArray array];
    const auto &lifeforms = _world->Lifeforms();
    for (int index = 0; index < static_cast<int>(lifeforms.size()); ++index) {
        const auto &lifeform = lifeforms[static_cast<size_t>(index)];
        [records addObject:[[GGSpeciesRecord alloc] initWithSpeciesId:index
                                                                 name:ToNSString(lifeform.name)
                                                           population:populations[index]
                                                            colorRGBA:lifeform.primaryColor]];
    }

    return [records sortedArrayUsingComparator:^NSComparisonResult(GGSpeciesRecord *left, GGSpeciesRecord *right) {
        if (left.population == right.population) {
            if (left.speciesId == right.speciesId) {
                return NSOrderedSame;
            }
            return left.speciesId < right.speciesId ? NSOrderedAscending : NSOrderedDescending;
        }
        return left.population > right.population ? NSOrderedAscending : NSOrderedDescending;
    }];
}

- (void)paintAtX:(NSInteger)x y:(NSInteger)y radius:(NSInteger)radius speciesID:(NSInteger)speciesID {
    if (!_world || speciesID < 0 || speciesID >= _world->LifeformCount()) {
        return;
    }

    _world->PaintCircle(static_cast<int>(x), static_cast<int>(y), std::clamp(static_cast<int>(radius), 1, 24), static_cast<int>(speciesID));
}

- (NSInteger)addSpeciesNamed:(NSString *)name {
    if (!_world) {
        return -1;
    }

    const char *value = name.UTF8String;
    const std::string label = value != nullptr && value[0] != '\0' ? std::string(value) : std::string("Mobile Strain");
    const int newSpecies = _world->CreateDefaultLifeform(label);
    if (newSpecies >= 0) {
        _world->ScatterSeeds(newSpecies, 10, 2);
    }
    return newSpecies;
}

@end
