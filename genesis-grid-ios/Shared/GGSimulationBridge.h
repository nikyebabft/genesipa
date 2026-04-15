#import <Foundation/Foundation.h>
#import <stdint.h>

NS_ASSUME_NONNULL_BEGIN

@interface GGSpeciesRecord : NSObject

@property(nonatomic, readonly) NSInteger speciesId;
@property(nonatomic, copy, readonly) NSString *name;
@property(nonatomic, readonly) NSInteger population;
@property(nonatomic, readonly) uint32_t colorRGBA;

- (instancetype)initWithSpeciesId:(NSInteger)speciesId
                             name:(NSString *)name
                       population:(NSInteger)population
                        colorRGBA:(uint32_t)colorRGBA NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

@end

@interface GGWorldMetricsSnapshot : NSObject

@property(nonatomic, readonly) long long tick;
@property(nonatomic, readonly) NSInteger aliveCells;
@property(nonatomic, readonly) NSInteger battlesThisTick;
@property(nonatomic, readonly) NSInteger mutationsThisTick;
@property(nonatomic, readonly) NSInteger totalVariants;
@property(nonatomic, readonly) double occupancy;

- (instancetype)initWithTick:(long long)tick
                  aliveCells:(NSInteger)aliveCells
             battlesThisTick:(NSInteger)battlesThisTick
           mutationsThisTick:(NSInteger)mutationsThisTick
               totalVariants:(NSInteger)totalVariants
                   occupancy:(double)occupancy NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

@end

@interface GGSimulationBridge : NSObject

- (instancetype)init;

- (NSInteger)worldWidth;
- (NSInteger)worldHeight;

- (void)resetWorldWithWidth:(NSInteger)width
                     height:(NSInteger)height
                       seed:(NSInteger)seed
            resourceDensity:(double)resourceDensity;

- (void)loadScenario:(NSString *)scenarioID;
- (void)stepWithDeltaTime:(double)deltaTime;
- (NSData *)copyFrameRGBA;
- (nullable GGWorldMetricsSnapshot *)metricsSnapshot;
- (NSArray<GGSpeciesRecord *> *)speciesSnapshot;
- (void)paintAtX:(NSInteger)x y:(NSInteger)y radius:(NSInteger)radius speciesID:(NSInteger)speciesID;
- (NSInteger)addSpeciesNamed:(NSString *)name;

@end

NS_ASSUME_NONNULL_END
