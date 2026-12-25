import SwiftUI
import ControllerUI
import FontPack
import VNCore
import Metadata
import GameInput
import Lock
import SaveSync
import UniformTypeIdentifiers
#if canImport(UIKit)
import UIKit
#else
import AppKit
#endif

/// The settings screen's header: back button and a title.
private struct ScreenHeader: View {
    @Environment(\.hubMetrics) private var metrics
    let title: String
    var detail: String?

    var body: some View {
        HStack(spacing: 16) {
            if metrics.sideBar == nil {
                HubButton(target: .back, kind: .icon) { Image(systemName: "chevron.left") }
                    .accessibilityLabel("Back")
            }
            Text(title).font(.display(metrics.isCompact ? 24 : 30))
            if let detail {
                Text(detail).font(.system(size: 15, weight: .semibold)).foregroundStyle(Theme.tertiaryText)
            }
            Spacer()
        }
        .padding(.leading, metrics.topRowPadding(.leading))
        .padding(.trailing, metrics.topRowPadding(.trailing))
        .padding(.top, 10)
        // The list below starts under a side camera rather than beside it, so nothing scrolls past the camera.
        .frame(minHeight: metrics.acrossSideCamera ? metrics.cornerClearance : 0, alignment: .top)
        #if os(macOS)
        .padding(.top, 18)
        #endif
    }
}

struct SettingsView: View {
    @Environment(Hub.self) private var hub
    @Environment(Navigator.self) private var nav
    @Environment(\.hubMetrics) private var metrics
    @AppStorage(LibraryBackgroundStyle.storageKey) private var backgroundStyle = LibraryBackgroundStyle.gameArt
    @AppStorage(MinervaSplash.storageKey) private var backgroundSplash = MinervaSplash.twilightTerrace
    #if os(iOS)
    @AppStorage(ControlMethod.storageKey) private var controlMethod = ControlMethod.automatic
    @AppStorage(PlayOrientation.storageKey) private var orientation = PlayOrientation.landscape
    @AppStorage(SideCameraPicture.storageKey) private var picture = SideCameraPicture.fullWidth
    #endif

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            ScreenHeader(title: "Settings")
            ScrollViewReader { proxy in
                Form {
                    Section {
                        builtInFolderRow
                        ForEach(hub.library.folders) { folderRow($0) }
                        Button("Add folder…", systemImage: "folder.badge.plus") { nav.select(.addLibraryFolder) }
                            .focusRow(.addLibraryFolder, nav)
                            .fileImporter(isPresented: Binding(get: { nav.pickingLibraryFolder }, set: { nav.pickingLibraryFolder = $0 }),
                                          allowedContentTypes: [.folder]) { nav.addLibraryFolder($0) }
                        Button("Rescan library", systemImage: "arrow.clockwise") { nav.select(.rescan) }
                            .disabled(nav.rescanning)
                            .focusRow(.rescan, nav)
                    } header: {
                        Text("Library folders")
                    } footer: {
                        Text(FileBrowser.instructions)
                    }

                    Section {
                        Picker("Library background", selection: Binding(
                            get: { backgroundStyle },
                            set: { nav.setLibraryBackgroundStyle($0) }
                        )) {
                            ForEach(LibraryBackgroundStyle.allCases, id: \.self) { Text($0.title).tag($0) }
                        }
                        .focusRow(.libraryBackground, nav)
                        if backgroundStyle == .single {
                            Picker("Background artwork", selection: $backgroundSplash) {
                                ForEach(MinervaSplash.allCases) { Text($0.title).tag($0) }
                            }
                            .focusRow(.backgroundSplash, nav)
                        }
                    } header: {
                        Text("Appearance")
                    } footer: {
                        Text("The empty library always shows Minerva. Choose whether other library views use game artwork or Minerva backgrounds.")
                    }

                    Section("Sources and privacy") {
                        pageRow("Metadata sources", systemImage: "text.magnifyingglass",
                                value: hub.metadata.activeSources.map(\.displayName).formatted(.list(type: .and)), page: .metadata)
                        pageRow("Hidden games", systemImage: "lock",
                                value: hub.lock.hasPasscode ? "Passcode set" : "No passcode", page: .lock)
                    }

                    Section {
                        pageRow("Ludusavi backups", systemImage: "externaldrive", value: savesSummary, page: .saves)
                    } header: {
                        Text("Saves")
                    } footer: {
                        Text("Back up and restore game saves through Ludusavi.")
                    }

                    #if os(iOS)
                    Section {
                        Picker("Control method", selection: Binding(get: { controlMethod.kind }, set: { nav.setControlMethod(ControlMethod($0)) })) {
                            ForEach(ControlMethod.Kind.allCases, id: \.self) { Text($0.title).tag($0) }
                        }
                        .focusRow(.controlMethod, nav)
                        if controlMethod.kind == .controller {
                            Toggle("Mouse", isOn: Binding(get: { controlMethod.mouse != nil }, set: { _ in nav.setControlMethod(controlMethod.togglingMouse) }))
                                .focusRow(.controllerMouse, nav)
                        }
                        if let mouse = controlMethod.mouse {
                            Picker("Mouse style", selection: Binding(get: { mouse }, set: { nav.setControlMethod(controlMethod.with(mouse: $0)) })) {
                                ForEach(MouseStyle.allCases, id: \.self) { Text($0.title).tag($0) }
                            }
                            .focusRow(.mouseStyle, nav)
                        }
                        Picker("In-game orientation", selection: $orientation) {
                            ForEach(PlayOrientation.allCases, id: \.self) { Text($0.title).tag($0) }
                        }
                        .focusRow(.playOrientation, nav)
                    } header: {
                        Text("Controls")
                    } footer: {
                        Text("Each game's page can change these for that game, and the VNDegen menu switches the method while you play.")
                    }
                    if metrics.landscapeSideCamera != nil {
                        Section {
                            Picker("Game picture", selection: $picture) {
                                ForEach(SideCameraPicture.allCases, id: \.self) { Text($0.title).tag($0) }
                            }
                            .focusRow(.sideCameraPicture, nav)
                        } footer: {
                            Text("Full width lets the camera cover a corner of the game. Clear of the camera fits it below or beside the camera, whichever shows it larger. The VNDegen menu switches this while you play.")
                        }
                    }
                    #endif

                    Section("Engines") {
                        pageRow("Plugins", systemImage: "puzzlepiece.extension", value: "\(hub.library.engines.count) built in", page: .plugins)
                    }

                    Section {
                        ForEach(FontPack.packages) { fontRow($0) }
                    } header: {
                        Text("Fonts")
                    } footer: {
                        Text("Western and Japanese fonts are built in. Chinese and Korean games need these free downloads.")
                    }

                    Section {
                        soundFontRow
                        if nav.soundFontName != nil {
                            Button("Use the built-in SoundFont", systemImage: "arrow.uturn.backward") { nav.select(.soundFontReset) }
                                .focusRow(.soundFontReset, nav)
                        }
                    } header: {
                        Text("MIDI music")
                    } footer: {
                        Text("Older RPG Maker, Wolf RPG and System 3 games play MIDI music with this. Choose an .sf2 or .sf3 file to replace it.")
                    }

                    Section {
                        Button("Clear video cache", systemImage: "trash") { nav.select(.clearVideoCache) }
                            .focusRow(.clearVideoCache, nav)
                    } footer: {
                        Text("Up to 512 MB of prepared movies, made again when needed.")
                    }

                    Section {
                        LabeledContent("Version", value: Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "")
                        pageRow("Licenses", systemImage: "doc.text", value: "", page: .licenses)
                    }
                }
                .formStyle(.grouped)
                .scrollContentBackground(.hidden)
                .formBesideSideCamera(metrics)
                // Its help text reads in lines of a comfortable length on a wide screen.
                .frame(maxWidth: 640)
                .frame(maxWidth: .infinity)
                .outOfFold(vertical: .leading)
                .onChange(of: nav.focus) { _, focus in
                    guard nav.focusMovedByController, let focus else { return }
                    withAnimation(Theme.focusAnimation) { proxy.scrollTo(focus, anchor: .center) }
                }
            }
        }
        .balancedHorizontalSafeArea(metrics)
        .background { Theme.background.ignoresSafeArea() }
        #if os(iOS)
        .onChange(of: metrics.landscapeSideCamera != nil, initial: true) { _, offers in nav.offersSideCameraPicture = offers }
        #endif
    }

    /// The built-in games folder, which can't be removed.
    private var builtInFolderRow: some View {
        let root = hub.library.paths.gamesRoot
        return HStack(spacing: 12) {
            folderSummary(name: root.lastPathComponent, path: Self.displayPath(root),
                          status: "Built in · \(gameCount(nil))")
            Spacer()
            Button(FileBrowser.openTitle) { nav.select(.openFolder) }
                .buttonStyle(.borderless)
                .focusRow(.openFolder, nav)
        }
    }

    /// A folder the player added: where it is, how many games it holds or why it can't be reached, and its buttons.
    private func folderRow(_ folder: LibraryFolder) -> some View {
        let problem = hub.library.folderProblems[folder.id]
        return HStack(spacing: 12) {
            folderSummary(name: folder.name, path: Self.displayPath(folder.url),
                          status: problem.map { "Unavailable. \($0) \(gameCount(folder.id)) still listed." } ?? gameCount(folder.id),
                          unavailable: problem != nil)
            Spacer()
            Button(FileBrowser.openTitle) { nav.select(.showLibraryFolder(folder.id)) }
                .buttonStyle(.borderless)
                .disabled(problem != nil)
                .focusRow(.showLibraryFolder(folder.id), nav)
            Button("Remove", role: .destructive) { nav.select(.removeLibraryFolder(folder.id)) }
                .buttonStyle(.borderless)
                .focusRow(.removeLibraryFolder(folder.id), nav)
        }
    }

    private func folderSummary(name: String, path: String, status: String, unavailable: Bool = false) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            Label(name, systemImage: unavailable ? "externaldrive.badge.exclamationmark" : "folder")
                .foregroundStyle(.white)
            Text(path)
                .font(.system(size: 12, design: .monospaced))
                .foregroundStyle(Theme.secondaryText)
                .textSelection(.enabled)
                .lineLimit(2)
                .truncationMode(.middle)
            Text(status)
                .font(.footnote)
                .foregroundStyle(unavailable ? Theme.accent : Theme.tertiaryText)
                .fixedSize(horizontal: false, vertical: true)
        }
    }

    private func gameCount(_ folder: LibraryFolderID?) -> String {
        let count = hub.library.games.filter { $0.libraryFolder == folder }.count
        return count == 1 ? "1 game" : "\(count) games"
    }

    /// The SoundFont in use, and the row that opens the file picker for another.
    private var soundFontRow: some View {
        Button { nav.select(.soundFont) } label: {
            VStack(alignment: .leading, spacing: 6) {
                HStack {
                    Label("SoundFont", systemImage: "pianokeys").foregroundStyle(.white)
                    Spacer()
                    Text("Choose…").foregroundStyle(Theme.accent)
                }
                Text(nav.soundFontError ?? nav.soundFontName ?? "Built-in: FluidR3 Mono")
                    .font(.footnote).foregroundStyle(Theme.secondaryText).fixedSize(horizontal: false, vertical: true)
            }
            .contentShape(.rect)
        }
        .buttonStyle(.plain)
        .focusRow(.soundFont, nav)
        .fileImporter(isPresented: Binding(get: { nav.pickingSoundFont }, set: { nav.pickingSoundFont = $0 }),
                      allowedContentTypes: MIDISoundFont.fileExtensions.compactMap { UTType(filenameExtension: $0) }) {
            nav.installSoundFont($0)
        }
    }

    private var savesSummary: String {
        switch hub.saveSync.connection {
        case .notSetUp: hub.saveSync.server == nil ? "Not set up" : "Not tested"
        case .checking: "Connecting…"
        case .connected: hub.saveSync.server?.remote.host ?? "Connected"
        case .failed: "Can't connect"
        }
    }

    /// A font package: its state, and what pressing the row does, which is download, cancel, or remove.
    private func fontRow(_ package: RuntimePackage) -> some View {
        let target = Navigator.Target.fontPackage(package.id)
        let phase = nav.runtimes.phases[package.id]
        let installed = nav.runtimes.installedFonts.contains(package.id)
        let size = RuntimeSection.size(package.size)
        let (state, action): (String, String) = switch phase {
        case let .running(progress)?: (RuntimeSection.status(progress), "Cancel")
        case let .failed(message)?: (message, "Download")
        case nil: installed ? ("Installed", "Remove") : ("Not installed · \(size)", "Download")
        }
        // "Chinese fonts (Source Han Sans CN)" shows as "Chinese fonts", with the typeface under it, so it fits a narrow row.
        let name = package.name.split(separator: " (", maxSplits: 1).map(String.init)
        let typeface = name.count == 2 ? String(name[1].dropLast()) + " · " : ""
        return Button { nav.select(target) } label: {
            VStack(alignment: .leading, spacing: 6) {
                HStack {
                    Label(name[0], systemImage: "textformat").foregroundStyle(.white)
                    Spacer()
                    Text(action).foregroundStyle(Theme.accent)
                }
                Text(typeface + state).font(.footnote).foregroundStyle(Theme.secondaryText).fixedSize(horizontal: false, vertical: true)
                if case let .running(progress)? = phase {
                    ProgressView(value: RuntimeSection.fraction(progress, package)).tint(Theme.accent)
                }
            }
            .contentShape(.rect)
        }
        .buttonStyle(.plain)
        .focusRow(target, nav)
    }

    /// A row that opens a settings page. It is a focus target, so a controller can reach it.
    private func pageRow(_ title: String, systemImage: String, value: String, page: Navigator.SettingsPage) -> some View {
        let target = Navigator.Target.settingsPage(page)
        return Button { nav.select(target) } label: {
            HStack {
                Label(title, systemImage: systemImage).foregroundStyle(.white)
                Spacer()
                Text(value).foregroundStyle(Theme.secondaryText).lineLimit(1)
                Image(systemName: "chevron.right").font(.footnote.weight(.semibold)).foregroundStyle(Theme.tertiaryText)
            }
            .contentShape(.rect)
        }
        .buttonStyle(.plain)
        .focusRow(target, nav)
    }

    static func displayPath(_ url: URL) -> String {
        let path = url.path
        #if os(macOS)
        let home = FileManager.default.homeDirectoryForCurrentUser.path
        if path == home { return "~" }
        return path.hasPrefix(home + "/") ? "~" + path.dropFirst(home.count) : path
        #else
        // The app's own Documents folder is On My iPhone or iPad, VNDegen, and the Files app's local storage is On My
        // iPhone or iPad. A drive or a server connected in Files lives under LiveFiles, in a folder named for its
        // provider and then the volume. Anything else shows its path.
        func plain(_ url: URL) -> String {
            let path = url.standardizedFileURL.path
            return path.hasPrefix("/private/") ? String(path.dropFirst("/private".count)) : path
        }
        let full = plain(url)
        let device = "On My \(UIDevice.current.localizedModel)"
        let documents = plain(URL.documentsDirectory) + "/"
        func trail(_ rest: Substring) -> String { rest.split(separator: "/").joined(separator: " › ") }
        if full.hasPrefix(documents) { return "\(device) › VNDegen › " + trail(full.dropFirst(documents.count)) }
        if let range = full.range(of: "/File Provider Storage/") { return "\(device) › " + trail(full[range.upperBound...]) }
        if let range = full.range(of: "/LiveFiles/") {
            // Drops the provider's folder, such as com.apple.filesystems.userfsd, which names no place the player knows.
            return trail(full[range.upperBound...].drop { $0 != "/" })
        }
        return path
        #endif
    }
}

extension View {
    /// Makes a form row a focus target: pointer hover focuses it, and focus draws the hub's ring around the row.
    func focusRow(_ target: Navigator.Target, _ nav: Navigator) -> some View {
        onHover { if $0 { nav.hover(target) } }
            .focusRow(nav.isFocused(target), id: target)
    }
}

/// A settings page that is a whole form of its own, in a sheet over the settings screen.
struct SettingsPageSheet: View {
    @Environment(Hub.self) private var hub
    @Environment(Navigator.self) private var nav
    @Environment(\.hubMetrics) private var metrics
    let page: Navigator.SettingsPage

    var body: some View {
        Group {
            switch page {
            case .metadata:
                SheetScaffold(title: "Metadata sources", escapeCloses: true) {
                    MetadataSettingsView(model: nav.metadataSettings).scrollContentBackground(.hidden).formBesideSideCamera(metrics)
                }
            case .lock:
                SheetScaffold(title: "Hidden games") {
                    LockSettingsView(model: nav.lockSettings).scrollContentBackground(.hidden).formBesideSideCamera(metrics)
                }
            case .saves:
                SheetScaffold(title: "Ludusavi backups", escapeCloses: true) {
                    SaveSyncSettingsView(model: nav.saveSettings).scrollContentBackground(.hidden).formBesideSideCamera(metrics)
                }
            case .plugins:
                SheetScaffold(title: "Plugins", subtitle: "Engines built into VNDegen", escapeCloses: true) {
                    PluginsView()
                }
            case .licenses:
                SheetScaffold(title: "Licenses", subtitle: "Third-party code in VNDegen", escapeCloses: true) {
                    LicensesView()
                }
            }
        }
        .presentationDetents([.large])
        #if os(macOS)
        .frame(minWidth: 520, minHeight: 560)
        #endif
    }
}

/// Opening the games folder in the system file browser, and how to add games there.
enum FileBrowser {
    #if os(macOS)
    static let openTitle = "Show in Finder"
    static let instructions = "Copy each game into its own folder in ~/Games/VNDegen. Archives copied there show up under Ready to import."
    /// Shows `url` in Finder. `create` makes it first, for VNDegen's own games folder. Other folders are never made, so
    /// a folder on a drive that went away isn't made again on the disk under it.
    static func open(_ url: URL, create: Bool = false) {
        if create { try? FileManager.default.createDirectory(at: url, withIntermediateDirectories: true) }
        NSWorkspace.shared.activateFileViewerSelecting([url])
    }
    #else
    static let openTitle = "Open in Files"
    static let instructions = "Copy each game into its own folder in Files, under On My \(UIDevice.current.localizedModel) › VNDegen › Games. Archives copied there show up under Ready to import."
    /// Opens `url` in the Files app. `create` makes it first, for VNDegen's own games folder.
    static func open(_ url: URL, create: Bool = false) {
        if create { try? FileManager.default.createDirectory(at: url, withIntermediateDirectories: true) }
        // The Files app opens a folder in an app's container through the shareddocuments scheme.
        // Built from components, so a # or ? in a folder name stays part of the path.
        var files = URLComponents()
        files.scheme = "shareddocuments"
        files.host = ""
        files.path = url.path
        if let files = files.url { UIApplication.shared.open(files) }
    }
    #endif
}

struct EmptyLibraryView: View {
    @Environment(Hub.self) private var hub
    @Environment(Navigator.self) private var nav
    @Environment(\.hubMetrics) private var metrics
    @AppStorage(LibraryBackgroundStyle.storageKey) private var backgroundStyle = LibraryBackgroundStyle.gameArt
    @AppStorage(MinervaSplash.storageKey) private var backgroundSplash = MinervaSplash.twilightTerrace

    private var steps: [String] {
        #if os(macOS)
        ["Open the Games folder in Finder.",
         "Copy each game into its own folder, for example Games/No Socks RPG. Or copy in a zip, RAR, 7z, or ISO file, or a GOG installer.",
         "Come back here. VNDegen adds game folders and lists archives under Ready to import."]
        #else
        let device = UIDevice.current.localizedModel
        return ["Open the Files app and go to On My \(device), then VNDegen.",
                "Copy each game folder into Games, for example Games/No Socks RPG. Or copy a zip, RAR, 7z, or ISO file, or a GOG installer, into VNDegen or Games.",
                "Come back here. VNDegen adds game folders and lists archives under Ready to import."]
        #endif
    }

    private var activeSplash: MinervaSplash {
        backgroundStyle == .single ? backgroundSplash : nav.activeSplash
    }

    var body: some View {
        let isPortrait = metrics.size.height > metrics.size.width
        let topPadding: CGFloat = isPortrait ? max(180, metrics.size.height * 0.34) : (metrics.isShort ? 72 : 104)
        ScrollView {
            VStack(alignment: .leading, spacing: 20) {
                Text("Add your first game").font(.display(metrics.isCompact ? 28 : 36))
                if !hub.localArchives.isEmpty {
                    ReadyToImportList(archives: hub.localArchives)
                }
                VStack(alignment: .leading, spacing: 12) {
                    HubButton(target: .addGame, kind: .primary) { Label("Add game", systemImage: "plus").fixedSize() }
                    HStack(spacing: 12) {
                        HubButton(target: .openFolder) { Label(FileBrowser.openTitle, systemImage: "folder.fill").fixedSize() }
                        HubButton(target: .rescan) { Label("Rescan", systemImage: "arrow.clockwise").fixedSize() }
                            .disabled(nav.rescanning)
                    }
                }
                VStack(alignment: .leading, spacing: 14) {
                    ForEach(Array(steps.enumerated()), id: \.offset) { index, step in
                        HStack(alignment: .firstTextBaseline, spacing: 12) {
                            Text("\(index + 1)")
                                .font(.system(size: 13, weight: .heavy).width(.expanded))
                                .frame(width: 26, height: 26)
                                .background(Theme.accent.opacity(0.9), in: .circle)
                            Text(step).font(.system(size: 16)).foregroundStyle(.white.opacity(0.9))
                                .fixedSize(horizontal: false, vertical: true)
                        }
                    }
                }
                .padding(.top, 6)
                Text("Add game unpacks a zip, RAR, 7z, or ISO file, or a GOG installer, into the library.")
                    .font(.system(size: 14))
                    .foregroundStyle(Theme.secondaryText)
            }
            .frame(maxWidth: isPortrait ? 520 : min(500, metrics.size.width * 0.54), alignment: .leading)
            .frame(maxWidth: .infinity, alignment: isPortrait ? .center : .leading)
            .padding(.horizontal, metrics.padding)
            .padding(.top, topPadding)
            .padding(.bottom, isPortrait ? 44 : 80)
            .frame(maxWidth: .infinity, minHeight: metrics.size.height, alignment: isPortrait ? .bottom : .center)
        }
        .scrollIndicators(.hidden)
        .balancedHorizontalSafeArea(metrics)
        .refreshable { await hub.refreshLibrary() }
        .background {
            MinervaBackdrop(splash: activeSplash, emphasis: .empty)
        }
    }
}
