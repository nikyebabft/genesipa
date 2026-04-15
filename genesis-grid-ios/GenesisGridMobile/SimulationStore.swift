import CoreGraphics
import Foundation
import SwiftUI

@MainActor
final class SimulationStore: ObservableObject {
    struct MetricStrip {
        var tick: Int = 0
        var aliveCells: Int = 0
        var battles: Int = 0
        var mutations: Int = 0
        var occupancy: Double = 0
        var variants: Int = 0
    }

    struct SpeciesChipModel: Identifiable {
        let id: Int
        let name: String
        let population: Int
        let color: Color
    }

    enum Scenario: String, CaseIterable, Identifiable {
        case starter = "starter"
        case classicLife = "classic-life"
        case predatorPrey = "predator-prey"
        case fragileEcosystem = "fragile-ecosystem"

        var id: String { rawValue }

        var title: String {
            switch self {
            case .starter:
                return "Starter"
            case .classicLife:
                return "Classic"
            case .predatorPrey:
                return "Predator"
            case .fragileEcosystem:
                return "Fragile"
            }
        }
    }

    @Published var frameImage: CGImage?
    @Published var metrics = MetricStrip()
    @Published var species: [SpeciesChipModel] = []
    @Published var selectedSpeciesID: Int = 0
    @Published var isPaused = false
    @Published var brushRadius = 3
    @Published var speed = 1.0
    @Published var activeScenario: Scenario = .starter

    let worldBackground = Color(red: 0.05, green: 0.11, blue: 0.15)
    let cardBackground = Color(red: 0.08, green: 0.16, blue: 0.19).opacity(0.86)
    let cardStroke = Color.white.opacity(0.08)

    private let bridge = GGSimulationBridge()
    private var timer: Timer?

    var worldSize: CGSize {
        CGSize(width: bridge.worldWidth(), height: bridge.worldHeight())
    }

    init() {
        loadScenario(.starter)
        timer = Timer.scheduledTimer(withTimeInterval: 1.0 / 18.0, repeats: true) { [weak self] _ in
            Task { @MainActor in
                self?.tick()
            }
        }
    }

    deinit {
        timer?.invalidate()
    }

    func tick() {
        if !isPaused {
            bridge.step(withDeltaTime: 0.09 * speed)
        }
        refreshSnapshot()
    }

    func togglePause() {
        isPaused.toggle()
    }

    func stepOnce() {
        bridge.step(withDeltaTime: 0.09)
        refreshSnapshot()
    }

    func loadScenario(_ scenario: Scenario) {
        activeScenario = scenario
        switch scenario {
        case .starter:
            let seed = Int(Date().timeIntervalSince1970) & 0x7fffffff
            bridge.resetWorld(withWidth: 168, height: 120, seed: seed, resourceDensity: 0.57)
        case .classicLife, .predatorPrey, .fragileEcosystem:
            bridge.loadScenario(scenario.rawValue)
        }
        isPaused = false
        refreshSnapshot()
    }

    func addSpecies() {
        let nextIndex = species.count + 1
        selectedSpeciesID = Int(bridge.addSpeciesNamed("Mobile Strain \(nextIndex)"))
        refreshSnapshot()
    }

    func selectSpecies(_ id: Int) {
        selectedSpeciesID = id
    }

    func updateBrushRadius(_ value: Double) {
        brushRadius = min(max(Int(value.rounded()), 1), 12)
    }

    func updateSpeed(_ value: Double) {
        speed = min(max(value, 0.35), 2.2)
    }

    func paint(at location: CGPoint, in rect: CGRect) {
        guard rect.width > 0, rect.height > 0 else {
            return
        }

        let normalizedX = (location.x - rect.minX) / rect.width
        let normalizedY = (location.y - rect.minY) / rect.height
        guard normalizedX >= 0, normalizedX <= 1, normalizedY >= 0, normalizedY <= 1 else {
            return
        }

        let cellX = min(max(Int((normalizedX * worldSize.width).rounded(.down)), 0), max(Int(worldSize.width) - 1, 0))
        let cellY = min(max(Int((normalizedY * worldSize.height).rounded(.down)), 0), max(Int(worldSize.height) - 1, 0))
        bridge.paint(atX: cellX, y: cellY, radius: brushRadius, speciesID: selectedSpeciesID)
        refreshSnapshot()
    }

    private func refreshSnapshot() {
        frameImage = makeFrameImage()

        if let snapshot = bridge.metricsSnapshot() {
            metrics = MetricStrip(
                tick: Int(snapshot.tick),
                aliveCells: Int(snapshot.aliveCells),
                battles: Int(snapshot.battlesThisTick),
                mutations: Int(snapshot.mutationsThisTick),
                occupancy: snapshot.occupancy,
                variants: Int(snapshot.totalVariants)
            )
        }

        let nextSpecies = (bridge.speciesSnapshot() as? [GGSpeciesRecord] ?? []).map {
            SpeciesChipModel(
                id: Int($0.speciesId),
                name: $0.name,
                population: Int($0.population),
                color: Color(rgba: $0.colorRGBA)
            )
        }
        species = nextSpecies

        if !nextSpecies.contains(where: { $0.id == selectedSpeciesID }) {
            selectedSpeciesID = nextSpecies.first?.id ?? 0
        }
    }

    private func makeFrameImage() -> CGImage? {
        let data = bridge.copyFrameRGBA()
        let width = max(bridge.worldWidth(), 1)
        let height = max(bridge.worldHeight(), 1)

        guard
            let provider = CGDataProvider(data: data as CFData),
            let colorSpace = CGColorSpace(name: CGColorSpace.sRGB)
        else {
            return nil
        }

        return CGImage(
            width: width,
            height: height,
            bitsPerComponent: 8,
            bitsPerPixel: 32,
            bytesPerRow: width * 4,
            space: colorSpace,
            bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedLast.rawValue),
            provider: provider,
            decode: nil,
            shouldInterpolate: false,
            intent: .defaultIntent
        )
    }
}

private extension Color {
    init(rgba: UInt32) {
        let red = Double((rgba >> 24) & 0xff) / 255.0
        let green = Double((rgba >> 16) & 0xff) / 255.0
        let blue = Double((rgba >> 8) & 0xff) / 255.0
        let alpha = Double(rgba & 0xff) / 255.0
        self.init(.sRGB, red: red, green: green, blue: blue, opacity: alpha)
    }
}
