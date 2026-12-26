import SwiftUI
import VNCore

struct LibraryHomeView: View {
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    @Environment(Hub.self) private var hub
    @Environment(Navigator.self) private var nav
    @Environment(\.hubMetrics) private var metrics
    @AppStorage(LibraryBackgroundStyle.storageKey) private var backgroundStyle = LibraryBackgroundStyle.gameArt
    @AppStorage(MinervaSplash.storageKey) private var backgroundSplash = MinervaSplash.twilightTerrace

    /// Room above the first row for the top bar, which floats over the content, in the layouts without a hero.
    private var barClearance: CGFloat {
        #if os(macOS)
        88
        #else
        70 + TopBar.lowered(metrics)
        #endif
    }

    /// The capsule rows' art, grown when a short library would leave the lower part of a wide screen empty, so its
    /// shelves fill the height. Never smaller than the metrics' size, and with room for a few capsules across.
    private func capsuleWidth(shelves: Int) -> CGFloat {
        let base = metrics.largeTileWidth
        guard shelves > 0 else { return base }
        // Each shelf's heading, the focus padding around its capsules, and the space between shelves.
        let perShelf: CGFloat = 60 + (metrics.isShort ? 18 : 30)
        let free = metrics.size.height - barClearance - 48 - CGFloat(shelves) * perShelf
        return max(base, min(free / CGFloat(shelves) / 1.5, metrics.size.width / 3.4, 300))
    }

    var body: some View {
        let hero = nav.heroGame
        let layout = nav.layout
        ZStack {
            switch backgroundStyle {
            case .gameArt:
                switch layout {
                case .featured: HeroBackdrop(game: hero)
                case .capsules: HeroBackdrop(game: hero, sharp: false)
                case .headers, .grid: Theme.background.ignoresSafeArea()
                }
            case .rotating:
                MinervaBackdrop(splash: nav.activeSplash, emphasis: .library)
            case .single:
                MinervaBackdrop(splash: backgroundSplash, emphasis: .library)
            }
            ScrollViewReader { proxy in
                ScrollView(.vertical) {
                    VStack(alignment: .leading, spacing: metrics.isShort ? 18 : 30) {
                        if layout == .featured {
                            HeroStage(game: hero)
                                .frame(height: metrics.stageHeight)
                                .id("stage")
                        } else {
                            Color.clear.frame(height: barClearance).id("stage")
                        }
                        if !hub.localArchives.isEmpty {
                            ReadyToImportRow(archives: hub.localArchives)
                        }
                        ForEach(nav.shelves, id: \.shelf) { shelf in
                            switch layout {
                            case .headers: HeaderShelf(shelf: shelf.shelf, games: shelf.games)
                            case .grid: GridShelf(shelf: shelf.shelf, games: shelf.games)
                            case .featured, .capsules:
                                ShelfRow(shelf: shelf.shelf, games: shelf.games,
                                         tileWidth: layout == .capsules ? capsuleWidth(shelves: nav.shelves.count) : metrics.tileWidth)
                            }
                        }
                    }
                    .padding(.bottom, 48)
                }
                .scrollIndicators(.hidden)
                // Shelves run to the screen edges. Content is inset by hand with metrics.leading and trailing.
                .ignoresSafeArea(edges: .horizontal)
                .onChange(of: nav.focus) { _, focus in
                    guard nav.focusMovedByController else { return }
                    withAnimation(reduceMotion ? nil : Theme.focusAnimation) { reveal(focus, layout, proxy) }
                }
                .onChange(of: nav.revealRequest) { _, target in
                    guard let target else { return }
                    nav.revealRequest = nil
                    withAnimation(reduceMotion ? nil : Theme.focusAnimation) { reveal(target, layout, proxy) }
                }
                // Back from a game page rebuilds this screen at the top, while focus is already on the game's tile.
                .onAppear {
                    let target = nav.revealRequest ?? (nav.focusMovedByController ? nav.focus : nil)
                    guard let target else { return }
                    nav.revealRequest = nil
                    Task { reveal(target, layout, proxy) }
                }
            }
            // A new layout starts at the top rather than at the old one's scroll offset.
            .id(layout)
            .transition(.opacity)
        }
        .animation(reduceMotion ? nil : .smooth(duration: 0.3), value: layout)
        .onChange(of: metrics.headerColumns, initial: true) { _, columns in nav.headerColumns = columns }
        .onChange(of: metrics.gridColumns, initial: true) { _, columns in nav.gridColumns = columns }
        .overlay(alignment: .top) { TopBar() }
    }

    private func reveal(_ focus: Navigator.Target?, _ layout: LibraryLayout, _ proxy: ScrollViewProxy) {
        let row: String? = switch focus {
        case let .tile(shelf, _)?: shelf.rawValue
        case .importArchive?: Navigator.archivesRowID
        default: nil
        }
        if layout == .headers || layout == .grid, case .tile? = focus {
            proxy.scrollTo(focus, anchor: .center)
        } else if let row {
            // Nested scroll views: scroll the page to the row, then the row to the focused item.
            proxy.scrollTo(row, anchor: .bottom)
            proxy.scrollTo(focus, anchor: UnitPoint(x: 0.35, y: 0.5))
        } else {
            proxy.scrollTo("stage", anchor: .top)
        }
    }
}

/// The focused game's art behind the whole home screen: a sharp hero across the top that fades into a blurred,
/// dimmed wash of the same image, so foreground text stays readable on any art.
struct HeroBackdrop: View {
    @Environment(\.hubMetrics) private var metrics
    let game: Game?
    /// Without the sharp hero, only the blurred wash shows, for layouts that put art at the top instead.
    var sharp = true

    var body: some View {
        GeometryReader { geo in
            ZStack(alignment: .top) {
                Theme.background
                if let game {
                    ZStack(alignment: .top) {
                        GameArt(game: game, slots: [.hero, .header, .capsule], size: geo.size, blurred: true)
                            .opacity(0.45)
                        if sharp {
                            GameArt(game: game, slots: [.hero, .header, .capsule],
                                    size: CGSize(width: geo.size.width, height: metrics.insets.top + metrics.stageHeight * 1.08))
                                .mask(LinearGradient(stops: [.init(color: .black, location: 0.55), .init(color: .clear, location: 1)],
                                                     startPoint: .top, endPoint: .bottom))
                        }
                    }
                    .id(game.id)
                    .transition(.opacity)
                }
                // Holds dark across the text column and fades out past it, so bright art stays bright on the right.
                LinearGradient(stops: [.init(color: Theme.background.opacity(0.9), location: 0),
                                       .init(color: Theme.background.opacity(0.75), location: 0.4),
                                       .init(color: Theme.background.opacity(0.3), location: 0.72),
                                       .init(color: .clear, location: 1)],
                               startPoint: .leading, endPoint: .trailing)
                    .frame(width: geo.size.width * (metrics.isCompact ? 1 : 0.75))
                    .frame(maxWidth: .infinity, alignment: .leading)
                LinearGradient(stops: [.init(color: .clear, location: 0.2),
                                       .init(color: Theme.background.opacity(0.45), location: 0.5),
                                       .init(color: Theme.background.opacity(0.92), location: 0.78)],
                               startPoint: .top, endPoint: .bottom)
            }
            .frame(width: geo.size.width, height: geo.size.height)
        }
        .animation(Theme.heroAnimation, value: game?.id)
        .ignoresSafeArea()
    }
}

struct TopBar: View {
    @Environment(Hub.self) private var hub
    @Environment(Navigator.self) private var nav
    @Environment(\.hubMetrics) private var metrics

    /// Icon buttons in the bar over a library with games. The empty library shows only Lock and Settings.
    static let libraryButtons = 4

    /// How far the bar over a library with games moves down to clear window controls it can't fit beside.
    static func lowered(_ metrics: HubMetrics) -> CGFloat {
        metrics.topBarFitsBesideControls(buttons: libraryButtons) ? 0 : metrics.cornerClearance
    }

    var body: some View {
        let besideControls = metrics.topBarFitsBesideControls(buttons: nav.visibleGames.isEmpty ? 2 : Self.libraryButtons)
        HStack(spacing: metrics.topBarSpacing) {
            // A narrow iPad window has no room for the name beside the buttons, and less still beside its window controls.
            ViewThatFits(in: .horizontal) {
                Wordmark()
                Wordmark(showsName: false)
                Color.clear.frame(width: 0, height: 0)
            }
            .layoutPriority(1)
            // The stack's own spacing keeps the name off the buttons, so it may use all the room up to them.
            Spacer(minLength: 0)
            if metrics.sideBar == nil {
                // The empty library has its own, larger Add game button.
                if !nav.visibleGames.isEmpty {
                    HubButton(target: .addGame, kind: .icon) { Image(systemName: "plus") }
                        .help("Add game")
                        .accessibilityLabel("Add game")
                    // Shows the current layout. Pressing it moves to the next.
                    HubButton(target: .layoutButton, kind: .icon) { Image(systemName: nav.layout.systemImage) }
                        .help("Change library view")
                        .accessibilityHint("Cycles through library layouts")
                        .accessibilityLabel("Library view")
                        .accessibilityValue(nav.layout.title)
                }
                HubButton(target: .lockButton, kind: .icon) {
                    Image(systemName: hub.lock.isUnlocked ? "lock.open.fill" : "lock.fill")
                }
                .help(hub.lock.isUnlocked ? "Hide hidden games" : "Show hidden games")
                .accessibilityLabel(hub.lock.isUnlocked ? "Hide hidden games" : "Show hidden games")
                HubButton(target: .settingsButton, kind: .icon) { Image(systemName: "gearshape.fill") }
                    .help("Settings")
                    .accessibilityLabel("Settings")
            }
        }
        .padding(.leading, besideControls ? metrics.topRowPadding(.leading) : metrics.padding)
        .padding(.trailing, besideControls ? metrics.topRowPadding(.trailing) : metrics.padding)
        .padding(.top, 10 + (besideControls ? 0 : metrics.cornerClearance))
        #if os(macOS)
        .padding(.top, 18)
        #endif
        .padding(.bottom, 28)
        .background {
            // Content scrolls under the bar, so it fades out before it meets the buttons, solidly enough that bright art
            // never shows through behind them.
            LinearGradient(stops: [.init(color: Theme.background, location: 0),
                                   .init(color: Theme.background.opacity(0.95), location: 0.7),
                                   .init(color: .clear, location: 1)],
                           startPoint: .top, endPoint: .bottom)
                .ignoresSafeArea(edges: [.top, .horizontal])
        }
    }
}

struct Wordmark: View {
    var showsName = true

    var body: some View {
        HStack(spacing: 8) {
            if let badge = HubBundleImages.wordmarkBadge {
                Image(decorative: badge, scale: 1)
                    .resizable()
                    .interpolation(.high)
                    .aspectRatio(contentMode: .fill)
                    .frame(width: 26, height: 26)
                    .clipShape(.rect(cornerRadius: 7, style: .continuous))
            }
            if showsName {
                Text("VNDEGEN")
                    .font(.display(15, weight: .black))
                    .tracking(2)
                    .foregroundStyle(.white)
                    .fixedSize()
            }
        }
        .accessibilityElement(children: .ignore)
        .accessibilityLabel("VNDegen")
    }
}

private struct HeroStage: View {
    @Environment(Hub.self) private var hub
    @Environment(Navigator.self) private var nav
    @Environment(\.hubMetrics) private var metrics
    let game: Game?
    /// What the engine calls Play for the game, such as "Play in CrossOver", as on its page. Nil is "Play".
    @State private var playLabel: String?

    var body: some View {
        VStack(alignment: .leading, spacing: metrics.isShort ? 10 : 16) {
            Spacer(minLength: 64 + TopBar.lowered(metrics))
            if let game {
                VStack(alignment: .leading, spacing: metrics.isShort ? 10 : 16) {
                    GameLogo(game: game, maxSize: metrics.logoMaxSize)
                    HeroFacts(game: game)
                    if !metrics.isShort, !metrics.isCompact, let summary = game.metadata?.summary {
                        Text(summary)
                            .font(.system(size: 15))
                            .foregroundStyle(Theme.secondaryText)
                            .lineLimit(2)
                            .frame(maxWidth: 520, alignment: .leading)
                    }
                    HStack(spacing: 12) {
                        HubButton(target: .play, kind: .primary) {
                            Label(playLabel ?? "Play", systemImage: "play.fill").lineLimit(1)
                        }
                        .accessibilityLabel(playLabel ?? "Play")
                        HubButton(target: .details, kind: .secondary) {
                            Label("Details", systemImage: "info.circle")
                        }
                    }
                }
                .id(game.id)
                .transition(.asymmetric(insertion: .opacity.combined(with: .offset(x: 18)), removal: .opacity))
                // Read off the main thread, as the game page reads it.
                .task(id: "\(game.id.rawValue)|\(game.engine?.rawValue ?? "")|\(nav.variantRevision)") {
                    playLabel = nil
                    let plugin = hub.library.plugin(for: game.engine)
                    let folder = hub.library.folder(for: game.id), data = hub.library.paths.dataDirectory(for: game.id)
                    let label = await Task.detached { [game] in plugin?.playLabel(for: game, folder: folder, dataDirectory: data) }.value
                    if !Task.isCancelled { playLabel = label }
                }
                .task(id: game.id) { await hub.metadata.fillLogo(game.id, in: hub.library) }
            }
        }
        .animation(Theme.heroAnimation, value: game?.id)
        .padding(.leading, metrics.leading)
        .padding(.trailing, metrics.trailing)
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}

/// Engine, playtime, and last played on one line.
struct HeroFacts: View {
    @Environment(Hub.self) private var hub
    let game: Game

    var body: some View {
        HStack(spacing: 10) {
            if let engine = hub.library.plugin(for: game.engine) {
                Tag(text: engine.descriptor.shortName, prominent: true)
            }
            Group {
                if let lastPlayed = game.lastPlayedAt {
                    Text("Played \(lastPlayed.formatted(.relative(presentation: .named)))")
                } else {
                    Text("Not played yet")
                }
                if let playTime = game.playTime.playTimeText {
                    Text("·")
                    Text(playTime)
                }
            }
            .font(.system(size: 14, weight: .medium))
            .foregroundStyle(Theme.secondaryText)
            .lineLimit(1)
        }
    }
}

private struct ShelfRow: View {
    @Environment(\.hubMetrics) private var metrics
    let shelf: Navigator.Shelf
    let games: [Game]
    let tileWidth: CGFloat

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            SectionLabel(text: shelf.title, systemImage: shelf == .hidden ? "lock.open.fill" : nil)
                .padding(.leading, metrics.leading)
            ScrollView(.horizontal) {
                LazyHStack(spacing: metrics.tileSpacing) {
                    ForEach(games) { game in
                        GameTile(game: game, target: .tile(shelf, game.id), width: tileWidth)
                    }
                }
                .padding(.leading, metrics.leading)
                .padding(.trailing, metrics.trailing)
                // Room for the focused tile's scale and glow.
                .padding(.vertical, 14)
            }
            .scrollIndicators(.hidden)
            .scrollClipDisabled()
        }
        .id(shelf.rawValue)
    }
}

/// A shelf as header art stacked in columns, for the header list layout.
private struct HeaderShelf: View {
    @Environment(\.hubMetrics) private var metrics
    let shelf: Navigator.Shelf
    let games: [Game]

    var body: some View {
        let width = metrics.headerWidth
        VStack(alignment: .leading, spacing: 12) {
            SectionLabel(text: shelf.title, systemImage: shelf == .hidden ? "lock.open.fill" : nil)
            LazyVGrid(columns: metrics.gridItems(columns: metrics.headerColumns, width: width),
                      alignment: .leading, spacing: metrics.tileSpacing) {
                ForEach(games) { game in
                    HeaderTile(game: game, target: .tile(shelf, game.id), width: width)
                }
            }
        }
        .padding(.leading, metrics.leading)
        .padding(.trailing, metrics.trailing)
        // With its padding the grid is as wide as the screen, wider than the safe area the scroll view is first offered.
        // A rigid width there would widen the whole screen, top bar included.
        .frame(minWidth: 0, maxWidth: .infinity, alignment: .leading)
        .id(shelf.rawValue)
    }
}

/// A shelf as a dense grid of capsules, for the grid layout. The All games shelf shows how many games it holds.
private struct GridShelf: View {
    @Environment(\.hubMetrics) private var metrics
    let shelf: Navigator.Shelf
    let games: [Game]

    var body: some View {
        let width = metrics.gridTileWidth
        VStack(alignment: .leading, spacing: 12) {
            HStack(spacing: 8) {
                SectionLabel(text: shelf.title, systemImage: shelf == .hidden ? "lock.open.fill" : nil)
                if shelf == .all {
                    Text("\(games.count)")
                        .font(.system(size: 12, weight: .bold))
                        .foregroundStyle(Theme.tertiaryText)
                }
            }
            LazyVGrid(columns: metrics.gridItems(columns: metrics.gridColumns, width: width),
                      alignment: .leading, spacing: metrics.tileSpacing + 8) {
                ForEach(games) { game in
                    GameTile(game: game, target: .tile(shelf, game.id), width: width)
                }
            }
        }
        .padding(.leading, metrics.leading)
        .padding(.trailing, metrics.trailing)
        // As in the header list, a rigid width here would widen the whole screen.
        .frame(minWidth: 0, maxWidth: .infinity, alignment: .leading)
        .id(shelf.rawValue)
    }
}
