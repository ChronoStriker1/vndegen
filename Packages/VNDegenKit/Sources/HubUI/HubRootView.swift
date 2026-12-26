import SwiftUI
import UniformTypeIdentifiers
import ControllerUI
import VNCore
import SaveSync
import ArchiveImport

/// The Big Picture-style hub: library, game pages, settings, and the player.
public struct HubRootView: View {
    @Bindable var hub: Hub
    // Owned here so the route and focus survive size changes, such as folding an iPhone Duo, and play sessions.
    @State private var nav: Navigator
    @Environment(\.scenePhase) private var scenePhase
    @State private var backgrounded = false
    @State private var windowControls = WindowControlsInsets()
    @State private var sideBar: SideBarPlacement?

    public init(hub: Hub) {
        self.hub = hub
        _nav = State(initialValue: Navigator(hub: hub))
    }

    private func metrics(_ geo: GeometryProxy) -> HubMetrics {
        let fold = geo.fold()
        return HubMetrics(size: geo.size, insets: geo.safeAreaInsets, windowControls: windowControls,
                          foldable: geo.fold(includingInactive: true) != nil,
                          foldGap: fold.map { $0.height >= $0.width ? $0.width : 0 } ?? 0,
                          occlusions: geo.occlusions().map { $0.offsetBy(dx: geo.safeAreaInsets.leading, dy: geo.safeAreaInsets.top) })
    }

    private func libraryMetrics(_ geo: GeometryProxy) -> HubMetrics {
        metrics(geo).withSideBar(sideBar)
    }

    public var body: some View {
        GeometryReader { geo in
            Group {
                switch hub.screen {
                // The player keeps the system's safe area, which its touch controls and game pane are laid out in.
                case .library: LibraryContainer().besideSideCamera(libraryMetrics(geo))
                case let .playing(_, session): PlayerView(hub: hub, session: session)
                }
                // The screenshot viewer covers the library from here rather than from the library's own overlay, since the
                // game page lays the library out wider than the safe area.
                ZStack {
                    if case .library = hub.screen {
                        switch nav.sheet {
                        case let .screenshots(viewer)?: ScreenshotViewerView(viewer: viewer).transition(.opacity)
                        case let .video(playback)?: VideoPlayerView(playback: playback).transition(.opacity)
                        default: EmptyView()
                        }
                    }
                }
                .animation(.easeOut(duration: 0.2), value: nav.sheet?.id)
            }
            .environment(\.hubMetrics, metrics(geo))
        }
        #if os(iOS)
        .background {
            WindowControlsReader { windowControls = $0 }
                .ignoresSafeArea()
                .accessibilityHidden(true)
            SideBarReader { sideBar = $0 }
                .ignoresSafeArea()
                .accessibilityHidden(true)
        }
        #endif
        .environment(hub)
        .environment(nav)
        .foregroundStyle(.white)
        .tint(Theme.accent)
        .preferredColorScheme(.dark)
        .background(Theme.background)
        .onChange(of: scenePhase) { _, phase in
            if phase == .background {
                backgrounded = true
                nav.relock()
                nav.discardInboxCopies()
                Task { await hub.library.flush() }
            }
            // Picks up games and archives the user copied in with Files or Finder meanwhile.
            if phase == .active, case .library = hub.screen {
                let fromBackground = backgrounded
                backgrounded = false
                if fromBackground { nav.rotateSplash() }
                Task { await hub.returnToApp(fromBackground: fromBackground) }
            }
        }
        .onChange(of: hub.screen.isPlaying) { wasPlaying, isPlaying in
            if wasPlaying, !isPlaying { nav.rotateSplash() }
        }
        .task { ArchiveImporter.discardStaleDropCopies() }
        .onOpenURL { url in
            if url.isFileURL { nav.openImport([url]) }
        }
    }
}

private struct LibraryContainer: View {
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    @Environment(Hub.self) private var hub
    @Environment(Navigator.self) private var nav
    @Environment(\.hubMetrics) private var metrics
    @State private var dropTargeted = false

    var body: some View {
        @Bindable var nav = nav
        ZStack {
            switch nav.route {
            case nil:
                if nav.visibleGames.isEmpty {
                    EmptyLibraryView()
                        .overlay(alignment: .top) { TopBar() }
                        .transition(.opacity)
                } else {
                    LibraryHomeView().transition(.opacity)
                }
            case let .game(id):
                if let game = hub.library.game(id) {
                    GamePageView(game: game).transition(.opacity.combined(with: .scale(scale: 1.03)))
                }
            case .settings:
                SettingsView().transition(.opacity.combined(with: .move(edge: .trailing)))
            }
        }
        .fileImporter(isPresented: $nav.pickingLibraryFolder, allowedContentTypes: [.folder]) { nav.addLibraryFolder($0) }
        .animation(reduceMotion ? nil : .smooth(duration: 0.35), value: nav.path)
        .overlay {
            if let placement = metrics.sideBar {
                HubSideBar(placement: placement)
            }
        }
        .onChange(of: metrics.sideBar != nil, initial: true) { _, vertical in nav.verticalBar = vertical }
        .overlay(alignment: .bottom) {
            if nav.checkingSaves != nil {
                Label("Checking for newer saves…", systemImage: "arrow.triangle.2.circlepath")
                    .font(.callout.weight(.semibold))
                    .padding(.horizontal, 18)
                    .padding(.vertical, 10)
                    .background(.ultraThinMaterial, in: Capsule(style: .circular))
                    .padding(.bottom, 32)
                    .transition(.opacity)
            }
        }
        .animation(reduceMotion ? nil : .smooth(duration: 0.2), value: nav.checkingSaves)
        .sheet(item: $nav.presentedSheet, onDismiss: { nav.sheetDismissed() }) { sheet in
            sheetContent(sheet)
                .sheetSideBar()
                .environment(hub)
                .environment(nav)
        }
        .alert(nav.errorTitle ?? "Can't launch", isPresented: Binding(get: { hub.launchError != nil }, set: { if !$0 { nav.closeError() } })) {
            Button("OK") {}
        } message: {
            // The alert's button shows no controller focus, so controller players get the buttons spelled out.
            Text((hub.launchError ?? "") + (hub.input.lastInputKind == .gamepad ? " Press A or B to close." : ""))
        }
        .onAppear {
            nav.attachInput()
            nav.revalidate()
            nav.sheetDismissed()
        }
        .onChange(of: hub.library.games) { nav.revalidate() }
        .onChange(of: hub.localArchives) { nav.revalidate() }
        .onChange(of: hub.lock.isUnlocked) { nav.revalidate() }
        // Archives dropped anywhere on the library open the import sheet with them chosen.
        .onArchiveDrop(isTargeted: { dropTargeted = $0 && nav.sheet == nil }) { nav.openImport($0) }
        .overlay {
            if dropTargeted {
                // Shown while dragging only. The drop itself lands on the container, so this one takes no hits.
                ArchiveDropTarget { _ in }
                    .frame(maxWidth: 460)
                    .padding(40)
                    .frame(maxWidth: .infinity, maxHeight: .infinity)
                    .background(Theme.background.opacity(0.75))
                    .allowsHitTesting(false)
                    .transition(.opacity)
            }
        }
        .animation(.easeOut(duration: 0.15), value: dropTargeted)
    }

    @ViewBuilder
    private func sheetContent(_ sheet: Navigator.Sheet) -> some View {
        switch sheet {
        case .unlock:
            // UnlockView brings its own backdrop and Cancel button, and calls onDone either way.
            nav.unlockView
                .presentationDetents([.large])
                #if os(macOS)
                .frame(minWidth: 560, minHeight: 600)
                #endif
        case let .engine(id):
            if let game = hub.library.game(id) {
                ChoiceSheet(sheet: sheet, title: "Engine", subtitle: hub.displayTitle(game),
                            footnote: "Only engines that run on this device are listed. A manual choice wins over detection until you switch back to Automatic.")
            }
        case let .variant(id):
            if let game = hub.library.game(id), let variants = nav.variants(id) {
                ChoiceSheet(sheet: sheet, title: variants.title, subtitle: hub.displayTitle(game),
                            footnote: "An advanced option. Automatic picks the right one for almost every game.")
            }
        case let .orientation(id):
            if let game = hub.library.game(id) {
                ChoiceSheet(sheet: sheet, title: "In-game orientation", subtitle: hub.displayTitle(game),
                            footnote: "Landscape keeps either landscape side and follows how you hold the device. Some mobile-style games are made for portrait.")
            }
        case let .controlMethod(id):
            if let game = hub.library.game(id) {
                ChoiceSheet(sheet: sheet, title: "Controls", subtitle: hub.displayTitle(game),
                            footnote: "The VNDegen menu switches the control method while you play, and the change stays with this game.")
            }
        case let .mapping(editor):
            ButtonMappingSheet(editor: editor)
        case let .artwork(editor):
            if let game = hub.library.game(editor.gameID) { ArtworkEditorSheet(game: game, editor: editor) }
        case let .metadata(search):
            if let game = hub.library.game(search.gameID) { MetadataSearchSheet(game: game, search: search) }
        case let .saves(model):
            if let game = hub.library.game(model.game) {
                SheetScaffold(title: "Saves", subtitle: hub.displayTitle(game), escapeCloses: true) {
                    GameSavesView(model: model) { nav.sheet = .settingsPage(.saves) }
                        .scrollContentBackground(.hidden)
                        .formBesideSideCamera(metrics)
                }
                .presentationDetents(model.service.server == nil && metrics.sideCamera == 0 ? [.medium] : [.large])
                #if os(macOS)
                .frame(minWidth: 520, minHeight: 560)
                #endif
            }
        case let .launchSaves(model):
            if let game = hub.library.game(model.game) {
                SheetScaffold(title: "Newer saves", subtitle: hub.displayTitle(game), escapeCloses: false) {
                    LaunchSavesView(model: model).scrollContentBackground(.hidden)
                }
                .presentationDetents(metrics.sideCamera > 0 ? [.large] : [.medium, .large])
                .interactiveDismissDisabled()
                #if os(macOS)
                .frame(minWidth: 480, minHeight: 380)
                #endif
            }
        case let .settingsPage(page):
            SettingsPageSheet(page: page)
        case let .importGame(model, initialSelection):
            ArchiveImportView(model: model, initialSelection: initialSelection) { nav.finishImport($0) }
        case let .gameMenu(id):
            if let game = hub.library.game(id) {
                ChoiceSheet(sheet: sheet, title: hub.displayTitle(game), subtitle: SettingsView.displayPath(hub.library.folder(for: id)),
                            footnote: "The same actions are on the game's page. A long press or a right click on a tile opens this menu too.")
            }
        case let .confirm(confirmation):
            ConfirmationSheet(confirmation: confirmation)
        // HubRootView shows the viewer instead.
        case .screenshots, .video:
            EmptyView()
        case let .license(request):
            RuntimeLicenseSheet(request: request)
                .presentationDetents([.large])
                .interactiveDismissDisabled()
                #if os(macOS)
                .frame(minWidth: 560, minHeight: 600)
                #endif
        }
    }
}

