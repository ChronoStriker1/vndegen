import SwiftUI
import ImageIO

enum MinervaSplash: String, CaseIterable, Identifiable, Hashable, Sendable {
    case twilightTerrace
    case gyaruNight
    case moonlitMage
    case lateNightCozy
    case guildCounter
    case cyberRooftop
    case moonlitOnsen
    case kitsuneShrine
    case gothicBallroom
    case twilightBeach

    static let storageKey = "hub.backgroundSplash"

    static var setting: MinervaSplash {
        UserDefaults.standard.string(forKey: storageKey).flatMap(Self.init(rawValue:)) ?? .twilightTerrace
    }

    var id: String { rawValue }

    var title: String {
        switch self {
        case .twilightTerrace: "Twilight Terrace"
        case .gyaruNight: "Gyaru Night"
        case .moonlitMage: "Moonlit Mage"
        case .lateNightCozy: "Late-Night Cozy"
        case .guildCounter: "Guild Counter"
        case .cyberRooftop: "Cyber Rooftop"
        case .moonlitOnsen: "Moonlit Onsen"
        case .kitsuneShrine: "Kitsune Shrine"
        case .gothicBallroom: "Gothic Ballroom"
        case .twilightBeach: "Twilight Beach"
        }
    }

    var resourceName: String {
        switch self {
        case .twilightTerrace: "MinervaSplash-TwilightTerrace"
        case .gyaruNight: "MinervaSplash-GyaruNight"
        case .moonlitMage: "MinervaSplash-MoonlitMage"
        case .lateNightCozy: "MinervaSplash-LateNightCozy"
        case .guildCounter: "MinervaSplash-GuildCounter"
        case .cyberRooftop: "MinervaSplash-CyberRooftop"
        case .moonlitOnsen: "MinervaSplash-MoonlitOnsen"
        case .kitsuneShrine: "MinervaSplash-KitsuneShrine"
        case .gothicBallroom: "MinervaSplash-GothicBallroom"
        case .twilightBeach: "MinervaSplash-TwilightBeach"
        }
    }

    var portraitFocusX: CGFloat {
        switch self {
        case .twilightTerrace: 0.68
        case .gyaruNight: 0.70
        case .moonlitMage: 0.70
        case .lateNightCozy: 0.73
        case .guildCounter: 0.70
        case .cyberRooftop: 0.69
        case .moonlitOnsen: 0.68
        case .kitsuneShrine: 0.70
        case .gothicBallroom: 0.70
        case .twilightBeach: 0.70
        }
    }

    var ultrawideFocusY: CGFloat { 0.25 }

    var resourceURL: URL? {
        Bundle.module.url(forResource: resourceName, withExtension: "jpg")
    }

    static func random(excluding current: MinervaSplash? = nil) -> MinervaSplash {
        let candidates = current.map { excluded in allCases.filter { $0 != excluded } } ?? allCases
        return candidates.randomElement() ?? current ?? .twilightTerrace
    }
}

enum LibraryBackgroundStyle: String, CaseIterable, Hashable, Sendable {
    case gameArt
    case rotating
    case single

    static let storageKey = "hub.libraryBackground"

    static var setting: LibraryBackgroundStyle {
        UserDefaults.standard.string(forKey: storageKey).flatMap(Self.init(rawValue:)) ?? .gameArt
    }

    var title: String {
        switch self {
        case .gameArt: "Game artwork"
        case .rotating: "Minerva (Rotating)"
        case .single: "Minerva (Single)"
        }
    }
}

@MainActor
enum HubBundleImages {
    private static let cache = NSCache<NSString, CGImage>()

    static var wordmarkBadge: CGImage? {
        guard let url = Bundle.module.url(forResource: "WordmarkBadge", withExtension: "png") else { return nil }
        return load(url)
    }

    static func splash(_ splash: MinervaSplash) -> CGImage? {
        guard let url = splash.resourceURL else { return nil }
        return load(url)
    }

    private static func load(_ url: URL) -> CGImage? {
        let key = url.path as NSString
        if let hit = cache.object(forKey: key) { return hit }
        guard let source = CGImageSourceCreateWithURL(url as CFURL, [kCGImageSourceShouldCache: false] as CFDictionary),
              let image = CGImageSourceCreateImageAtIndex(source, 0, [kCGImageSourceShouldCacheImmediately: true] as CFDictionary)
        else { return nil }
        cache.setObject(image, forKey: key)
        return image
    }
}

struct MinervaBackdrop: View {
    enum Emphasis {
        case empty
        case library
    }

    let splash: MinervaSplash
    var emphasis: Emphasis = .empty

    static func imageOffset(imageSize: CGSize, containerSize: CGSize, portraitFocusX: CGFloat, ultrawideFocusY: CGFloat = 0.25) -> CGSize {
        guard imageSize.width > 0, imageSize.height > 0, containerSize.width > 0, containerSize.height > 0 else { return .zero }
        let scale = max(containerSize.width / imageSize.width, containerSize.height / imageSize.height)
        let drawnWidth = imageSize.width * scale
        let drawnHeight = imageSize.height * scale
        let overflowX = max(0, drawnWidth - containerSize.width)
        let overflowY = max(0, drawnHeight - containerSize.height)
        let focusX: CGFloat = containerSize.height > containerSize.width ? portraitFocusX : 0.5
        let rawOffsetX = (0.5 - focusX) * drawnWidth
        let offsetX = min(overflowX / 2, max(-overflowX / 2, rawOffsetX))
        let rawOffsetY = (0.5 - ultrawideFocusY) * drawnHeight
        let offsetY = overflowY > 0 ? min(overflowY / 2, max(-overflowY / 2, rawOffsetY)) : 0
        return CGSize(width: offsetX, height: offsetY)
    }

    var body: some View {
        GeometryReader { geo in
            let isPortrait = geo.size.height > geo.size.width
            ZStack {
                Theme.background
                if let image = HubBundleImages.splash(splash) {
                    let imageSize = CGSize(width: image.width, height: image.height)
                    let scale = max(geo.size.width / imageSize.width, geo.size.height / imageSize.height)
                    let offset = Self.imageOffset(
                        imageSize: imageSize,
                        containerSize: geo.size,
                        portraitFocusX: splash.portraitFocusX,
                        ultrawideFocusY: splash.ultrawideFocusY
                    )
                    Image(decorative: image, scale: 1)
                        .resizable()
                        .frame(width: imageSize.width * scale, height: imageSize.height * scale)
                        .offset(offset)
                        .frame(width: geo.size.width, height: geo.size.height)
                        .clipped()
                        .id(splash.id)
                        .transition(.opacity)
                }
                scrim(size: geo.size, isPortrait: isPortrait)
            }
            .frame(width: geo.size.width, height: geo.size.height)
        }
        .animation(Theme.heroAnimation, value: splash)
        .ignoresSafeArea()
    }

    @ViewBuilder
    private func scrim(size: CGSize, isPortrait: Bool) -> some View {
        switch (emphasis, isPortrait) {
        case (.empty, false):
            ZStack {
                LinearGradient(
                    stops: [
                        .init(color: Theme.background.opacity(0.92), location: 0),
                        .init(color: Theme.background.opacity(0.76), location: 0.36),
                        .init(color: Theme.background.opacity(0.24), location: 0.62),
                        .init(color: .clear, location: 0.8),
                    ],
                    startPoint: .leading, endPoint: .trailing
                )
                LinearGradient(
                    stops: [
                        .init(color: Theme.background.opacity(0.65), location: 0),
                        .init(color: .clear, location: 0.22),
                        .init(color: .clear, location: 0.78),
                        .init(color: Theme.background.opacity(0.55), location: 1),
                    ],
                    startPoint: .top, endPoint: .bottom
                )
            }
        case (.empty, true):
            LinearGradient(
                stops: [
                    .init(color: Theme.background.opacity(0.68), location: 0),
                    .init(color: Theme.background.opacity(0.08), location: 0.18),
                    .init(color: Theme.background.opacity(0.18), location: 0.36),
                    .init(color: Theme.background.opacity(0.78), location: 0.56),
                    .init(color: Theme.background.opacity(0.94), location: 0.76),
                ],
                startPoint: .top, endPoint: .bottom
            )
        case (.library, false):
            ZStack {
                Theme.background.opacity(0.32)
                LinearGradient(
                    stops: [
                        .init(color: Theme.background.opacity(0.82), location: 0),
                        .init(color: Theme.background.opacity(0.56), location: 0.42),
                        .init(color: Theme.background.opacity(0.18), location: 0.74),
                        .init(color: .clear, location: 1),
                    ],
                    startPoint: .leading, endPoint: .trailing
                )
                LinearGradient(
                    stops: [
                        .init(color: Theme.background.opacity(0.55), location: 0),
                        .init(color: .clear, location: 0.22),
                        .init(color: Theme.background.opacity(0.45), location: 0.65),
                        .init(color: Theme.background.opacity(0.84), location: 1),
                    ],
                    startPoint: .top, endPoint: .bottom
                )
            }
        case (.library, true):
            ZStack {
                Theme.background.opacity(0.26)
                LinearGradient(
                    stops: [
                        .init(color: Theme.background.opacity(0.72), location: 0),
                        .init(color: Theme.background.opacity(0.24), location: 0.24),
                        .init(color: Theme.background.opacity(0.54), location: 0.6),
                        .init(color: Theme.background.opacity(0.86), location: 1),
                    ],
                    startPoint: .top, endPoint: .bottom
                )
            }
        }
    }
}
