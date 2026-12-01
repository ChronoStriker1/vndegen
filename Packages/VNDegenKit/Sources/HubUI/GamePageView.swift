import SwiftUI
import VNCore
import ControllerUI
import GameInput

struct GamePageView: View {
    @Environment(Hub.self) private var hub
    @Environment(Navigator.self) private var nav
    @Environment(\.hubMetrics) private var metrics
    let game: Game
    /// What the engine calls Play for this game, such as "Play in CrossOver". Nil is "Play".
    @State private var playLabel: String?
    /// How far the page has scrolled, which fades in the band that keeps scrolled content from a side camera.
    @State private var scrolled: CGFloat = 0

    var body: some View {
        ScrollViewReader { proxy in
            ScrollView(.vertical) {
                VStack(alignment: .leading, spacing: 0) {
                    banner.id("banner")
                    VStack(alignment: .leading, spacing: 28) {
                        actions
                            .frame(maxWidth: .infinity, alignment: .leading)
                            .outOfFold(vertical: .leading)
                            // Read off the main thread, as the engine section reads its note, since it can list the
                            // game's folder. It follows the engine choice and the engine's options.
                            .task(id: "\(game.engine?.rawValue ?? "")|\(nav.variantRevision)") {
                                hub.layouts.prepareSuggestion(for: game, in: hub.library)
                                await nav.loadVariants(game.id)
                                let plugin = hub.library.plugin(for: game.engine)
                                let folder = hub.library.folder(for: game.id), data = hub.library.paths.dataDirectory(for: game.id)
                                playLabel = await Task.detached { [game] in plugin?.playLabel(for: game, folder: folder, dataDirectory: data) }.value
                            }
                        RuntimeSection(game: game)
                        if metrics.isCompact {
                            VStack(alignment: .leading, spacing: 28) {
                                about
                                details
                            }
                        } else {
                            HStack(alignment: .top, spacing: 40) {
                                about.frame(maxWidth: .infinity, alignment: .leading)
                                details.frame(width: min(380, metrics.size.width * 0.36))
                            }
                        }
                    }
                    .padding(.leading, metrics.leading)
                    .padding(.trailing, metrics.trailing)
                    .padding(.top, 22)
                    .padding(.bottom, 56)
                    .frame(maxWidth: 1400, alignment: .leading)
                }
            }
            .scrollIndicators(.hidden)
            .ignoresSafeArea(edges: [.horizontal, .top])
            .onScrollGeometryChange(for: CGFloat.self) { $0.contentOffset.y + $0.contentInsets.top } action: { _, offset in
                scrolled = offset
            }
            .overlay(alignment: .top) { cameraBand }
            .onChange(of: nav.focus) { _, focus in
                guard nav.focusMovedByController else { return }
                withAnimation(Theme.focusAnimation) {
                    if let focus, Self.scrollsToCenter(focus) {
                        proxy.scrollTo(focus, anchor: .center)
                    } else {
                        proxy.scrollTo("banner", anchor: .top)
                    }
                }
            }
        }
        // The game's engine decides which runtime packages it needs, and an install finishing changes which are missing.
        .task(id: "\(game.id)|\(game.engine?.rawValue ?? "")") { await nav.runtimes.refresh(game.id) }
        .task(id: game.id) { await hub.metadata.fillAbout(game.id, in: hub.library) }
        .task(id: game.id) { await hub.metadata.fillLogo(game.id, in: hub.library) }
        .runtimeFolderImporter(nav.runtimes, game: game.id)
        .background {
            GeometryReader { geo in
                GameArt(game: game, slots: [.hero, .header, .capsule], size: geo.size, blurred: true)
                    .opacity(0.3)
            }
            .background(Theme.background)
            .ignoresSafeArea()
        }
    }

    /// Beside a side camera, details scrolled up to the top would pass under it, cut by its edge. Once the banner's art
    /// has scrolled away, a band of the background fades in across the top, as tall as the camera, so they pass under
    /// that instead. It carries the back button and the game's name, which scrolled away with the banner.
    @ViewBuilder
    private var cameraBand: some View {
        if metrics.acrossSideCamera {
            let start = metrics.bannerHeight - metrics.cornerClearance - 48
            let shown = min(1, max(0, (scrolled - start) / 48))
            ZStack(alignment: .topLeading) {
                LinearGradient(stops: [.init(color: Theme.background, location: 0),
                                       .init(color: Theme.background, location: 0.8),
                                       .init(color: Theme.background.opacity(0), location: 1)],
                               startPoint: .top, endPoint: .bottom)
                    .allowsHitTesting(false)
                HStack(spacing: 14) {
                    HubButton(target: .back, kind: .icon) { Image(systemName: "chevron.left") }
                        .accessibilityLabel("Back")
                    Text(hub.displayTitle(game))
                        .font(.display(20))
                        .lineLimit(1)
                }
                .padding(.leading, metrics.topRowPadding(.leading))
                .padding(.trailing, metrics.topRowPadding(.trailing))
                .padding(.top, 10)
                .allowsHitTesting(shown > 0.5)
                .accessibilityHidden(shown < 0.5)
            }
            .frame(height: metrics.insets.top + metrics.cornerClearance + 20)
            .ignoresSafeArea()
            .opacity(shown)
        }
    }

    private var banner: some View {
        GameArt(game: game, slots: [.hero, .header, .capsule],
                size: CGSize(width: metrics.fullWidth, height: metrics.insets.top + metrics.bannerHeight))
            .overlay {
                LinearGradient(colors: [.black.opacity(0.45), .clear], startPoint: .top, endPoint: UnitPoint(x: 0.5, y: 0.3))
            }
            // Fade into the blurred page background instead of a solid color, so the banner has no bottom edge.
            .mask(LinearGradient(stops: [.init(color: .black, location: 0.72), .init(color: .clear, location: 1)],
                                 startPoint: .top, endPoint: .bottom))
            .overlay(alignment: .bottomLeading) {
                GameLogo(game: game, maxSize: metrics.pageLogoMaxSize)
                    .padding(.leading, metrics.leading)
                    .padding(.bottom, 8)
            }
            .overlay(alignment: .topLeading) {
                if metrics.sideBar == nil {
                    HubButton(target: .back, kind: .icon) { Image(systemName: "chevron.left") }
                        .accessibilityLabel("Back")
                        .padding(.leading, metrics.insets.leading + metrics.topRowPadding(.leading))
                        .padding(.top, metrics.insets.top + 10)
                        #if os(macOS)
                        .padding(.top, 18)
                        #endif
                }
            }
    }

    private var actions: some View {
        VStack(alignment: .leading, spacing: 16) {
            ViewThatFits(in: .horizontal) {
                // Every button named, where the row has room.
                HStack(spacing: 12) {
                    playButton
                    Spacer().frame(width: 4)
                    mainButtons(labels: true)
                    otherButtons(labels: true, short: true)
                }
                .onAppear { nav.pageActions = .row }
                // Still every button named, with the folder, engine files, and Remove buttons on a row of their own.
                VStack(alignment: .leading, spacing: 12) {
                    HStack(spacing: 12) {
                        playButton
                        Spacer().frame(width: 4)
                        mainButtons(labels: true)
                    }
                    HStack(spacing: 12) { otherButtons(labels: true) }
                }
                .onAppear { nav.pageActions = .split }
                HStack(spacing: 10) {
                    playButton
                    Spacer().frame(width: 4)
                    mainButtons(labels: false)
                    otherButtons(labels: false)
                }
                .onAppear { nav.pageActions = .row }
                // The narrowest windows put the other buttons under Play, with their names, in rows of two that controller
                // focus moves through as drawn. An odd one out at the end, Remove, takes the whole last row.
                VStack(alignment: .leading, spacing: 10) {
                    playButton.padding(.bottom, 2)
                    let lone = (otherButtonCount + Navigator.mainPageActions) % Navigator.stackedActionColumns == 1
                    LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 10, alignment: .leading),
                                             count: Navigator.stackedActionColumns),
                              alignment: .leading, spacing: 10) {
                        mainButtons(labels: true, fills: true)
                        otherButtons(labels: true, short: true, fills: true, includesRemove: !lone)
                    }
                    if lone { removeButton(labels: true, short: true, fills: true) }
                }
                .onAppear { nav.pageActions = .stacked }
            }
            HeroFacts(game: game)
            if let problem = hub.library.unavailableReason(game.id) {
                Label("\(hub.folderName(of: game.libraryFolder)) can't be reached. \(problem)", systemImage: "externaldrive.badge.xmark")
                    .font(.system(size: 14, weight: .semibold))
                    .foregroundStyle(Theme.accent)
                    .fixedSize(horizontal: false, vertical: true)
            }
        }
    }

    private var playButton: some View {
        let title = playLabel ?? "Play"
        return HubButton(target: .pagePlay, kind: .primary) { Label(title, systemImage: "play.fill").lineLimit(1) }
            .accessibilityLabel(title)
    }

    /// Artwork, metadata, saves, and hiding, the buttons that stay beside Play.
    @ViewBuilder
    private func mainButtons(labels: Bool, fills: Bool = false) -> some View {
        HubButton(target: .pageArtwork, kind: labels ? .secondary : .icon) {
            labeled("Artwork", "photo.on.rectangle", labels, fills: fills)
        }
        HubButton(target: .pageMetadata, kind: labels ? .secondary : .icon) {
            labeled("Find metadata", "text.magnifyingglass", labels, fills: fills)
        }
        HubButton(target: .pageSaves, kind: labels ? .secondary : .icon) {
            labeled("Saves", "externaldrive", labels, fills: fills)
        }
        HubButton(target: .pageLock, kind: labels ? .secondary : .icon) {
            labeled(game.isLocked ? "Hidden" : "Hide", game.isLocked ? "lock.fill" : "lock.open", labels, fills: fills)
        }
        .accessibilityValue(game.isLocked ? "Hidden" : "Visible")
    }

    private var otherButtonCount: Int { hub.library.offersEngineFiles(game.id) ? 3 : 2 }

    /// The folder, engine files, and Remove buttons. `short` names them briefly, where they share a row or a grid.
    @ViewBuilder
    private func otherButtons(labels: Bool, short: Bool = false, fills: Bool = false, includesRemove: Bool = true) -> some View {
        HubButton(target: .pageShowFolder, kind: labels ? .secondary : .icon) {
            labeled(FileBrowser.openTitle, "folder", labels, fills: fills)
        }
        if hub.library.offersEngineFiles(game.id) {
            HubButton(target: .pageEngineFiles, kind: labels ? .secondary : .icon) {
                labeled(short ? "Engine files" : "Remove engine files", "externaldrive.badge.minus", labels, fills: fills)
            }
            .accessibilityLabel("Remove engine files")
        }
        if includesRemove { removeButton(labels: labels, short: short, fills: fills) }
    }

    private func removeButton(labels: Bool, short: Bool, fills: Bool) -> some View {
        HubButton(target: .pageRemove, kind: labels ? .secondary : .icon) {
            labeled(short ? "Remove" : "Remove from library", "trash", labels, fills: fills)
        }
        .accessibilityLabel("Remove from library")
    }

    @ViewBuilder
    private func labeled(_ title: String, _ image: String, _ showTitle: Bool, fills: Bool = false) -> some View {
        if showTitle {
            Label(title, systemImage: image)
                .lineLimit(1)
                .frame(maxWidth: fills ? .infinity : nil, alignment: .leading)
        } else {
            Image(systemName: image).accessibilityLabel(title)
        }
    }

    @ViewBuilder
    private var about: some View {
        let metadata = game.metadata
        VStack(alignment: .leading, spacing: 14) {
            SectionLabel(text: "About")
            if let summary = metadata?.summary, !summary.isEmpty {
                Text(summary)
                    .font(.system(size: 16))
                    .lineSpacing(4)
                    .foregroundStyle(.white.opacity(0.86))
                    .fixedSize(horizontal: false, vertical: true)
            } else {
                Text("No description yet. Use Find metadata to match this game on VNDB, IGDB, or Steam.")
                    .font(.system(size: 15))
                    .foregroundStyle(Theme.tertiaryText)
            }
            if let genres = metadata?.genres, !genres.isEmpty {
                FlowTags(tags: genres)
            }
            let screenshots = metadata?.screenshots ?? [], videos = metadata?.videos ?? []
            if !screenshots.isEmpty || !videos.isEmpty {
                ScreenshotGrid(videos: videos, screenshots: screenshots)
                    .padding(.top, 6)
            }
        }
    }

    private var details: some View {
        let metadata = game.metadata
        return VStack(alignment: .leading, spacing: 0) {
            InfoRow(label: "Developer", value: metadata?.developers.joined(separator: ", "))
            InfoRow(label: "Publisher", value: metadata?.publishers.joined(separator: ", "))
            InfoRow(label: "Released", value: metadata?.releaseDate.map(Self.formatRelease))
            InfoRow(label: "Play time", value: game.playTime.playTimeText ?? "None")
            InfoRow(label: "Folder", value: game.folderName ?? game.id.rawValue)
            InfoRow(label: "Library folder", value: hub.library.folders.isEmpty ? nil : hub.folderName(of: game.libraryFolder))
            EngineSection(game: game)
                .padding(.top, 14)
            #if os(iOS)
            OrientationSection(game: game)
                .padding(.top, 18)
            #endif
            ControlsSection(game: game)
                .padding(.top, 18)
            if let cheats = game.cheats, cheats.isActive {
                CheatsSection(settings: cheats)
                    .padding(.top, 18)
            }
        }
        .padding(18)
        .background(Theme.surface, in: .rect(cornerRadius: 16, style: .continuous))
        .overlay { RoundedRectangle(cornerRadius: 16, style: .continuous).strokeBorder(Theme.stroke) }
    }

    /// Targets far enough down the page that a controller moving to one scrolls it to the middle. The rest scroll the
    /// banner back into view.
    static func scrollsToCenter(_ target: Navigator.Target) -> Bool {
        switch target {
        case .pageEngine, .pageVariant, .pageOrientation, .pageControls, .pageMapping, .pageScreenshot, .pageVideo, .pageScreenshotsMore: true
        // In a short window the actions can sit below the screen, so they scroll into view rather than to the banner.
        case .pageArtwork, .pageMetadata, .pageSaves, .pageLock, .pageShowFolder, .pageEngineFiles, .pageRemove: true
        default: false
        }
    }

    /// Metadata dates may be partial ("2024" or "2024-03").
    static func formatRelease(_ iso: String) -> String {
        let parts = iso.split(separator: "-").compactMap { Int($0) }
        var components = DateComponents()
        components.year = parts.first
        components.month = parts.count > 1 ? parts[1] : nil
        components.day = parts.count > 2 ? parts[2] : nil
        guard let date = Calendar(identifier: .gregorian).date(from: components) else { return iso }
        switch parts.count {
        case 1: return iso
        case 2: return date.formatted(.dateTime.month(.wide).year())
        default: return date.formatted(date: .long, time: .omitted)
        }
    }
}

private struct InfoRow: View {
    let label: String
    let value: String?

    var body: some View {
        if let value, !value.isEmpty {
            HStack(alignment: .firstTextBaseline) {
                Text(label).foregroundStyle(Theme.tertiaryText)
                Spacer(minLength: 16)
                Text(value).foregroundStyle(.white).multilineTextAlignment(.trailing)
            }
            .font(.system(size: 14))
            .padding(.vertical, 9)
            .overlay(alignment: .bottom) { Rectangle().fill(Theme.stroke).frame(height: 1) }
        }
    }
}

/// The game's in-game orientation and the button that opens its override.
private struct OrientationSection: View {
    let game: Game

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            SectionLabel(text: "In-game orientation", systemImage: "rotate.right")
            HStack(spacing: 12) {
                VStack(alignment: .leading, spacing: 4) {
                    Text((game.orientation ?? PlayOrientation.setting).title)
                        .font(.system(size: 17, weight: .bold))
                    Text(game.orientation == nil ? "Default from Settings" : "Set for this game")
                        .font(.system(size: 13))
                        .foregroundStyle(Theme.secondaryText)
                }
                Spacer()
                HubButton(target: .pageOrientation, kind: .secondary) { Text("Change") }
            }
        }
    }
}

/// The cheats that stay on for this game. They change in the Cheats page of the in-game menu.
private struct CheatsSection: View {
    let settings: CheatSettings

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            SectionLabel(text: "Cheats", systemImage: "wand.and.stars")
                .padding(.bottom, 6)
            Text("On: " + settings.summary.joined(separator: ", "))
                .font(.system(size: 17, weight: .bold))
                .fixedSize(horizontal: false, vertical: true)
            Text("Change them on the Cheats page of the VNDegen menu while the game plays.")
                .font(.system(size: 13))
                .foregroundStyle(Theme.secondaryText)
        }
    }
}

/// The game's control method on a touch device, its controller layout, and the buttons that change them.
private struct ControlsSection: View {
    @Environment(Hub.self) private var hub
    @Environment(Navigator.self) private var nav
    let game: Game

    var body: some View {
        let mapping = hub.layouts.mapping(for: game, in: hub.library)
        let remapped = mapping.changes(from: hub.layouts.defaultLayout(for: game, in: hub.library))
        VStack(alignment: .leading, spacing: 10) {
            SectionLabel(text: "Controls", systemImage: "gamecontroller")
            if nav.offersControlMethod(game.id) {
                HStack(spacing: 12) {
                    VStack(alignment: .leading, spacing: 4) {
                        Text((game.controlMethod ?? ControlMethod.setting).title)
                            .font(.system(size: 17, weight: .bold))
                        Text(game.controlMethod == nil ? "Default from Settings" : "Set for this game")
                            .font(.system(size: 13))
                            .foregroundStyle(Theme.secondaryText)
                    }
                    Spacer()
                    HubButton(target: .pageControls, kind: .secondary) { Text("Change") }
                }
            }
            HStack(spacing: 12) {
                VStack(alignment: .leading, spacing: 4) {
                    Text("Controller layout")
                        .font(.system(size: 17, weight: .bold))
                    Text(hub.layouts.shown(for: mapping, game: game, in: hub.library)?.name
                         ?? (remapped == 1 ? "1 button remapped" : "\(remapped) buttons remapped"))
                        .font(.system(size: 13))
                        .foregroundStyle(Theme.secondaryText)
                }
                Spacer()
                HubButton(target: .pageMapping, kind: .secondary) { Text("Edit") }
            }
        }
    }
}

/// The engine in use, how it was chosen, and the button that opens the manual override. Below them, what the engine
/// says about running this game here, and its advanced options.
private struct EngineSection: View {
    @Environment(Hub.self) private var hub
    @Environment(Navigator.self) private var nav
    let game: Game
    @State private var note: String?

    var body: some View {
        let plugin = hub.library.plugin(for: game.engine)
        VStack(alignment: .leading, spacing: 10) {
            SectionLabel(text: "Engine", systemImage: "cpu")
            HStack(alignment: .center, spacing: 12) {
                VStack(alignment: .leading, spacing: 4) {
                    Text(plugin?.descriptor.displayName ?? "No engine")
                        .font(.system(size: 17, weight: .bold))
                        .foregroundStyle(plugin == nil ? Theme.accent : .white)
                    Text(game.engineOverride == nil ? "Automatic" : "Chosen manually")
                        .font(.system(size: 13))
                        .foregroundStyle(Theme.secondaryText)
                }
                Spacer()
                HubButton(target: .pageEngine, kind: .secondary) { Text("Change") }
            }
            if let detected = game.detected {
                let name = hub.library.plugin(for: detected.engine)?.descriptor.displayName ?? detected.engine.rawValue
                VStack(alignment: .leading, spacing: 4) {
                    Text("Detected \(name), \(Self.confidence(detected.confidence)) match\(detected.version.map { ", version \($0)" } ?? "")")
                    Text(detected.evidence)
                        .font(.system(size: 12, design: .monospaced))
                        .foregroundStyle(.white.opacity(0.8))
                        .padding(.horizontal, 8)
                        .padding(.vertical, 4)
                        .background(.black.opacity(0.35), in: .rect(cornerRadius: 6))
                }
                .font(.system(size: 13))
                .foregroundStyle(Theme.secondaryText)
            } else {
                Text("No engine recognized this folder. Pick one to try it anyway.")
                    .font(.system(size: 13))
                    .foregroundStyle(Theme.secondaryText)
            }
            if let note {
                Text(note)
                    .font(.system(size: 13))
                    .foregroundStyle(Theme.secondaryText)
                    .fixedSize(horizontal: false, vertical: true)
            }
            if let variants = nav.variants(game.id) {
                HStack(alignment: .center, spacing: 12) {
                    VStack(alignment: .leading, spacing: 4) {
                        Text(variants.title).font(.system(size: 15, weight: .semibold))
                        Text(variants.options.first { $0.id == variants.selected }?.title ?? "Automatic, \(variants.automatic)")
                            .font(.system(size: 13))
                            .foregroundStyle(Theme.secondaryText)
                    }
                    Spacer()
                    HubButton(target: .pageVariant, kind: .secondary) { Text("Change") }
                }
                .padding(.top, 4)
            }
        }
        // The note can read the game's folder, so it is worked out off the main thread. It follows the engine choice,
        // the engine's options, and what the last play recorded once that play has finished closing.
        .task(id: "\(game.engine?.rawValue ?? "")|\(hub.closing.contains(game.id))|\(nav.variantRevision)") {
            let folder = hub.library.folder(for: game.id), data = hub.library.paths.dataDirectory(for: game.id)
            note = await Task.detached { [game] in plugin?.compatibilityNote(for: game, folder: folder, dataDirectory: data) }.value
        }
    }

    static func confidence(_ value: DetectionConfidence) -> String {
        switch value {
        case .weak: "weak"
        case .likely: "likely"
        case .certain: "certain"
        }
    }
}

private struct FlowTags: View {
    let tags: [String]

    var body: some View {
        FlowLayout(spacing: 8) {
            ForEach(tags, id: \.self) { Tag(text: $0) }
        }
    }
}

/// Wraps children onto new lines, for genre tags.
struct FlowLayout: Layout {
    var spacing: CGFloat

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        let rows = arrange(subviews, width: proposal.width ?? .infinity)
        return CGSize(width: rows.map(\.width).max() ?? 0, height: rows.last.map { $0.y + $0.height } ?? 0)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        for row in arrange(subviews, width: bounds.width) {
            var x = bounds.minX
            for index in row.indices {
                let size = subviews[index].sizeThatFits(.unspecified)
                subviews[index].place(at: CGPoint(x: x, y: bounds.minY + row.y), proposal: .unspecified)
                x += size.width + spacing
            }
        }
    }

    private struct Row { var indices: [Int] = []; var width: CGFloat = 0; var height: CGFloat = 0; var y: CGFloat = 0 }

    private func arrange(_ subviews: Subviews, width: CGFloat) -> [Row] {
        var rows = [Row()]
        for index in subviews.indices {
            let size = subviews[index].sizeThatFits(.unspecified)
            if !rows[rows.count - 1].indices.isEmpty, rows[rows.count - 1].width + spacing + size.width > width {
                let last = rows[rows.count - 1]
                rows.append(Row(y: last.y + last.height + spacing))
            }
            var row = rows[rows.count - 1]
            row.width += (row.indices.isEmpty ? 0 : spacing) + size.width
            row.height = max(row.height, size.height)
            row.indices.append(index)
            rows[rows.count - 1] = row
        }
        return rows
    }
}
