import SwiftUI

struct ContentView: View {
    @StateObject private var store = SimulationStore()

    var body: some View {
        ZStack {
            LinearGradient(
                colors: [
                    Color(red: 0.03, green: 0.08, blue: 0.10),
                    Color(red: 0.05, green: 0.17, blue: 0.16),
                    Color(red: 0.16, green: 0.13, blue: 0.08)
                ],
                startPoint: .topLeading,
                endPoint: .bottomTrailing
            )
            .ignoresSafeArea()

            VStack(spacing: 14) {
                header
                worldPanel
                controlPanel
            }
            .padding(.horizontal, 16)
            .padding(.top, 12)
            .padding(.bottom, 18)
        }
    }

    private var header: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .top) {
                VStack(alignment: .leading, spacing: 4) {
                    Text("Genesis Grid Mobile")
                        .font(.system(size: 28, weight: .black, design: .rounded))
                        .foregroundStyle(.white)

                    Text("A compact iPhone build tuned for touch-driven sandbox play.")
                        .font(.system(size: 13, weight: .medium, design: .rounded))
                        .foregroundStyle(.white.opacity(0.72))
                }

                Spacer()

                Button(store.isPaused ? "Resume" : "Pause") {
                    store.togglePause()
                }
                .buttonStyle(CapsuleActionButtonStyle(fill: Color(red: 0.93, green: 0.49, blue: 0.28)))
            }

            ScrollView(.horizontal, showsIndicators: false) {
                HStack(spacing: 8) {
                    MetricBadge(title: "Tick", value: "\(store.metrics.tick)")
                    MetricBadge(title: "Alive", value: "\(store.metrics.aliveCells)")
                    MetricBadge(title: "Battles", value: "\(store.metrics.battles)")
                    MetricBadge(title: "Mutations", value: "\(store.metrics.mutations)")
                    MetricBadge(title: "Coverage", value: "\(Int(store.metrics.occupancy * 100))%")
                    MetricBadge(title: "Variants", value: "\(store.metrics.variants)")
                }
            }
        }
    }

    private var worldPanel: some View {
        VStack(spacing: 12) {
            WorldViewport(
                image: store.frameImage,
                background: store.worldBackground,
                onPaint: store.paint(at:in:),
                worldSize: store.worldSize
            )
            .frame(maxWidth: .infinity)
            .frame(height: 360)
            .background(
                RoundedRectangle(cornerRadius: 30, style: .continuous)
                    .fill(store.cardBackground)
                    .overlay(
                        RoundedRectangle(cornerRadius: 30, style: .continuous)
                            .stroke(store.cardStroke, lineWidth: 1)
                    )
            )

            ScrollView(.horizontal, showsIndicators: false) {
                HStack(spacing: 10) {
                    ForEach(store.species) { chip in
                        SpeciesChip(
                            label: chip.name,
                            population: chip.population,
                            color: chip.color,
                            isSelected: chip.id == store.selectedSpeciesID
                        ) {
                            store.selectSpecies(chip.id)
                        }
                    }
                }
                .padding(.horizontal, 2)
            }
        }
    }

    private var controlPanel: some View {
        VStack(alignment: .leading, spacing: 14) {
            Text("Field Kit")
                .font(.system(size: 18, weight: .bold, design: .rounded))
                .foregroundStyle(.white)

            ScrollView(.horizontal, showsIndicators: false) {
                HStack(spacing: 10) {
                    ForEach(SimulationStore.Scenario.allCases) { scenario in
                        Button(scenario.title) {
                            store.loadScenario(scenario)
                        }
                        .buttonStyle(ScenarioPillStyle(isActive: store.activeScenario == scenario))
                    }
                }
            }

            HStack(spacing: 10) {
                Button("Step") {
                    store.stepOnce()
                }
                .buttonStyle(CapsuleActionButtonStyle(fill: Color(red: 0.17, green: 0.58, blue: 0.74)))

                Button("New Species") {
                    store.addSpecies()
                }
                .buttonStyle(CapsuleActionButtonStyle(fill: Color(red: 0.31, green: 0.68, blue: 0.40)))
            }

            VStack(alignment: .leading, spacing: 8) {
                LabeledValue(label: "Brush Radius", value: "\(store.brushRadius)")
                Slider(
                    value: Binding(
                        get: { Double(store.brushRadius) },
                        set: { store.updateBrushRadius($0) }
                    ),
                    in: 1...12,
                    step: 1
                )
                .tint(Color(red: 0.45, green: 0.86, blue: 0.69))
            }

            VStack(alignment: .leading, spacing: 8) {
                LabeledValue(label: "Simulation Speed", value: String(format: "%.2fx", store.speed))
                Slider(
                    value: Binding(
                        get: { store.speed },
                        set: { store.updateSpeed($0) }
                    ),
                    in: 0.35...2.2
                )
                .tint(Color(red: 0.95, green: 0.71, blue: 0.28))
            }
        }
        .padding(18)
        .background(
            RoundedRectangle(cornerRadius: 28, style: .continuous)
                .fill(store.cardBackground)
                .overlay(
                    RoundedRectangle(cornerRadius: 28, style: .continuous)
                        .stroke(store.cardStroke, lineWidth: 1)
                )
        )
    }
}

private struct WorldViewport: View {
    let image: CGImage?
    let background: Color
    let onPaint: (CGPoint, CGRect) -> Void
    let worldSize: CGSize

    var body: some View {
        GeometryReader { proxy in
            let rect = fittedRect(content: worldSize, inside: proxy.size)

            ZStack {
                RoundedRectangle(cornerRadius: 24, style: .continuous)
                    .fill(background)

                if let image {
                    Image(decorative: image, scale: 1, orientation: .up)
                        .resizable()
                        .interpolation(.none)
                        .frame(width: rect.width, height: rect.height)
                        .position(x: rect.midX, y: rect.midY)
                        .shadow(color: .black.opacity(0.35), radius: 16, y: 8)
                } else {
                    ProgressView()
                        .tint(.white)
                }
            }
            .contentShape(Rectangle())
            .gesture(
                DragGesture(minimumDistance: 0)
                    .onChanged { gesture in
                        onPaint(gesture.location, rect)
                    }
            )
        }
        .padding(14)
    }

    private func fittedRect(content: CGSize, inside bounds: CGSize) -> CGRect {
        guard content.width > 0, content.height > 0, bounds.width > 0, bounds.height > 0 else {
            return .zero
        }

        let scale = min(bounds.width / content.width, bounds.height / content.height)
        let size = CGSize(width: content.width * scale, height: content.height * scale)
        let origin = CGPoint(x: (bounds.width - size.width) * 0.5, y: (bounds.height - size.height) * 0.5)
        return CGRect(origin: origin, size: size)
    }
}

private struct MetricBadge: View {
    let title: String
    let value: String

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title.uppercased())
                .font(.system(size: 10, weight: .bold, design: .rounded))
                .foregroundStyle(.white.opacity(0.58))

            Text(value)
                .font(.system(size: 16, weight: .heavy, design: .rounded))
                .foregroundStyle(.white)
        }
        .padding(.horizontal, 12)
        .padding(.vertical, 10)
        .background(
            RoundedRectangle(cornerRadius: 18, style: .continuous)
                .fill(Color.white.opacity(0.08))
        )
    }
}

private struct SpeciesChip: View {
    let label: String
    let population: Int
    let color: Color
    let isSelected: Bool
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            HStack(spacing: 10) {
                Circle()
                    .fill(color)
                    .frame(width: 12, height: 12)

                VStack(alignment: .leading, spacing: 2) {
                    Text(label)
                        .font(.system(size: 14, weight: .bold, design: .rounded))
                    Text("\(population) cells")
                        .font(.system(size: 11, weight: .medium, design: .rounded))
                        .foregroundStyle(.white.opacity(0.68))
                }
                .foregroundStyle(.white)
            }
            .padding(.horizontal, 14)
            .padding(.vertical, 10)
            .background(
                RoundedRectangle(cornerRadius: 18, style: .continuous)
                    .fill(isSelected ? color.opacity(0.38) : Color.white.opacity(0.08))
                    .overlay(
                        RoundedRectangle(cornerRadius: 18, style: .continuous)
                            .stroke(isSelected ? color.opacity(0.95) : Color.white.opacity(0.07), lineWidth: 1)
                    )
            )
        }
        .buttonStyle(.plain)
    }
}

private struct LabeledValue: View {
    let label: String
    let value: String

    var body: some View {
        HStack {
            Text(label)
                .font(.system(size: 13, weight: .bold, design: .rounded))
                .foregroundStyle(.white.opacity(0.72))
            Spacer()
            Text(value)
                .font(.system(size: 13, weight: .black, design: .rounded))
                .foregroundStyle(.white)
        }
    }
}

private struct CapsuleActionButtonStyle: ButtonStyle {
    let fill: Color

    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(.system(size: 14, weight: .bold, design: .rounded))
            .foregroundStyle(.white)
            .padding(.horizontal, 16)
            .padding(.vertical, 11)
            .background(
                Capsule(style: .continuous)
                    .fill(fill.opacity(configuration.isPressed ? 0.72 : 1.0))
            )
            .scaleEffect(configuration.isPressed ? 0.98 : 1.0)
            .animation(.easeOut(duration: 0.12), value: configuration.isPressed)
    }
}

private struct ScenarioPillStyle: ButtonStyle {
    let isActive: Bool

    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(.system(size: 13, weight: .bold, design: .rounded))
            .foregroundStyle(.white)
            .padding(.horizontal, 14)
            .padding(.vertical, 10)
            .background(
                Capsule(style: .continuous)
                    .fill(isActive ? Color(red: 0.28, green: 0.78, blue: 0.74) : Color.white.opacity(0.08))
            )
            .overlay(
                Capsule(style: .continuous)
                    .stroke(Color.white.opacity(isActive ? 0.0 : 0.09), lineWidth: 1)
            )
            .scaleEffect(configuration.isPressed ? 0.97 : 1.0)
            .animation(.easeOut(duration: 0.12), value: configuration.isPressed)
    }
}
