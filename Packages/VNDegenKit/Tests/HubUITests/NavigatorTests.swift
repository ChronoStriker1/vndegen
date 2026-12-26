import Foundation
import TestSupport
import GameInput
import Lock
import Metadata
import SaveSync
import Testing
import VNCore
@testable import HubUI

private struct TestPlugin: EnginePlugin {
    var descriptor: EngineDescriptor {
        EngineDescriptor(id: EngineID("test"), displayName: "Test", shortName: "Test", platforms: Set(Platform.allCases))
    }

    func detect(_ probe: FolderProbe) -> EngineMatch? {
        probe.contains("game.txt") ? EngineMatch(engine: descriptor.id, confidence: .certain, evidence: "game.txt") : nil
    }

    @MainActor func makeSession(_ launch: GameLaunch) throws -> any EngineSession { throw CancellationError() }

    func saveLocations(folder: URL, dataDirectory: URL) -> [SaveLocation] { [] }

    func variants(for game: Game, folder: URL, dataDirectory: URL) -> EngineVariants? {
        guard FileManager.default.fileExists(atPath: folder.appendingPathComponent("variants.txt").path) else { return nil }
        return EngineVariants(title: "Runtime", options: [EngineVariants.Option(id: "old", title: "Old runtime")], selected: nil,
                              automatic: "the new runtime")
    }
}

/// A hub with one game, Test Game, and a navigator on its page.
@MainActor
private func makeNavigator(games: [String] = ["Test Game"]) async throws -> (Navigator, GameID) {
    let base = TestFolders.root.appendingPathComponent("nav-\(UUID().uuidString)", isDirectory: true)
    let paths = LibraryPaths(gamesRoot: base.appendingPathComponent("Games"), support: base.appendingPathComponent("Support"))
    for game in games {
        try FileManager.default.createDirectory(at: paths.gamesRoot.appendingPathComponent(game), withIntermediateDirectories: true)
        try Data().write(to: paths.gamesRoot.appendingPathComponent("\(game)/game.txt"))
    }
    let library = LibraryStore(paths: paths, engines: [TestPlugin()])
    await library.refresh()
    let hub = makeHub(library, prefix: "nav")
    let nav = Navigator(hub: hub)
    let id = GameID("Test Game")
    nav.push(.game(id))
    return (nav, id)
}

@MainActor
private func press(_ nav: Navigator, _ buttons: VirtualButton...) {
    for button in buttons { nav.handle(.button(button, pressed: true)) }
}

@MainActor
@Test func emptyLibraryOffersImportAndFoldersBeforeManualCopyControls() async throws {
    let (nav, _) = try await makeNavigator(games: [])
    nav.back()
    #expect(nav.rows().suffix(3).map(\.items) == [[.addGame], [.addLibraryFolder], [.manualHelp]])
    nav.select(.manualHelp)
    #expect(nav.rows().suffix(2).map(\.items) == [[.openFolder], [.rescan]])
    nav.select(.manualHelp)
    #expect(nav.rows().last?.items == [.manualHelp])
    nav.select(.addLibraryFolder)
    #expect(nav.pickingLibraryFolder)
}

@MainActor
@Test func aSheetThatReplacesAnotherStartsOnItsOwnDefaultAndClosingReturnsToTheOpener() async throws {
    let (nav, id) = try await makeNavigator()
    nav.setFocus(.pageArtwork)
    nav.activate(.pageArtwork)
    #expect(nav.focus == .artworkSlot(.capsule))
    // Another sheet replaces the artwork editor, as a runtime license asked for meanwhile does.
    nav.sheet = .engine(id)
    #expect(nav.focus == .engineOption(nil))
    press(nav, .cancel)
    #expect(nav.sheet == nil)
    #expect(nav.focus == .pageArtwork)
}

@MainActor
@Test func engineOptionsShowOnceTheyAreReadOffTheMainActor() async throws {
    let (nav, id) = try await makeNavigator()
    try Data().write(to: nav.hub.library.folder(for: id).appendingPathComponent("variants.txt"))
    #expect(nav.variants(id) == nil)
    #expect(!nav.rows().map(\.id).contains("page-variant"))

    await nav.loadVariants(id)
    #expect(nav.variants(id)?.options.map(\.id) == ["old"])
    #expect(nav.rows().map(\.id).contains("page-variant"))
    #expect(nav.choices(for: .variant(id)).map(\.title) == ["Automatic", "Old runtime"])

    nav.hub.library.update(id) { $0.engineOverride = EngineID("other") }
    #expect(nav.variants(id) == nil)
}

@MainActor
@Test func aOrBClosesTheLaunchAlertWithoutLeavingTheScreenBehindIt() async throws {
    let (nav, id) = try await makeNavigator()
    nav.hub.launchError = "Test Game failed to start."
    press(nav, .down, .cancel)
    #expect(nav.hub.launchError == nil)
    #expect(nav.route == .game(id))
    #expect(nav.focus == .pagePlay)
    nav.hub.launchError = "Again."
    press(nav, .confirm)
    #expect(nav.hub.launchError == nil)
    #expect(nav.sheet == nil)
}

@MainActor
@Test func aControllerTypesTheMetadataSearchOnTheOnScreenKeyboard() async throws {
    let (nav, _) = try await makeNavigator()
    nav.hub.input.noteInput(.gamepad)
    nav.activate(.pageMetadata)
    guard case let .metadata(search)? = nav.sheet else { Issue.record("no metadata sheet"); return }
    search.query = ""
    press(nav, .confirm)
    #expect(search.keyboard != nil)
    #expect(!search.editingQuery)
    // The keyboard takes every button: these type q and w, delete the w, and type the s under it.
    press(nav, .confirm, .right, .confirm, .dash, .down, .confirm)
    #expect(search.query == "qs")
    press(nav, .cancel)
    #expect(search.keyboard == nil)
    #expect(nav.sheet != nil)
    #expect(nav.focus == .metadataQuery)
}

@MainActor
@Test func touchFocusesTheMetadataSearchFieldInstead() async throws {
    let (nav, _) = try await makeNavigator()
    nav.activate(.pageMetadata)
    guard case let .metadata(search)? = nav.sheet else { Issue.record("no metadata sheet"); return }
    nav.select(.metadataQuery)
    #expect(search.keyboard == nil)
    #expect(search.editingQuery)
}

@MainActor
@Test func theNavigatorSendsButtonsToTheLayoutNameKeyboard() async throws {
    let (nav, id) = try await makeNavigator()
    nav.hub.library.update(id) { $0.buttonMapping = [.a: .nothing] }
    nav.activate(.pageMapping)
    guard case let .mapping(editor)? = nav.sheet else { Issue.record("no mapping sheet"); return }
    editor.select(.saveNew)
    #expect(nav.keyboard === editor.keyboard && editor.keyboard != nil)
    press(nav, .confirm, .menu)
    #expect(nav.hub.layouts.saved.map(\.name) == ["q"])
    #expect(editor.keyboard == nil)
    press(nav, .cancel)
    #expect(nav.sheet == nil)
}

@MainActor
@Test func theMappingEditorResetsJumpsGroupsAndStillWorksWithEveryButtonMappedToNothing() async throws {
    let (nav, id) = try await makeNavigator()
    let library = nav.hub.library
    library.update(id) { $0.buttonMapping = Dictionary(uniqueKeysWithValues: ControlInput.allCases.map { ($0, ControlAction.nothing) }) }
    // The hub reads controllers through the navigation layout whatever the game's mapping says.
    nav.attachInput()
    #expect(nav.hub.input.buttonMapping == nil)
    for element in GamepadElement.allCases {
        #expect(element.action(in: nav.hub.input.buttonMapping) != .nothing || element.control?.virtualButton == nil)
    }
    nav.activate(.pageMapping)
    guard case let .mapping(editor)? = nav.sheet else { Issue.record("no mapping sheet"); return }
    #expect(editor.mapping.action(for: .a) == .nothing)

    // RB jumps from the layouts to the buttons, and LB back.
    press(nav, .down, .pageDown)
    #expect(editor.focus == .input(.a))
    press(nav, .pageUp)
    #expect(editor.focus == .layouts)

    // Reset sits beside Save under the layout and puts back the engine's layout.
    #expect(editor.rows()[1] == [.saveNew, .reset])
    press(nav, .down, .right)
    #expect(editor.focus == .reset)
    press(nav, .confirm)
    #expect(library.game(id)?.buttonMapping == nil)
    #expect(editor.mapping == ButtonMapping())

    // Picking an action: RB jumps between kinds of action, B goes back to the button list, and B again closes.
    press(nav, .pageDown, .confirm)
    #expect(editor.picking == .a)
    press(nav, .pageDown)
    #expect(editor.focus == .action(ControlAction.keyChoices[0]))
    press(nav, .cancel)
    #expect(editor.picking == nil)
    press(nav, .cancel)
    #expect(nav.sheet == nil)
}

@MainActor
@Test func licensePagesTakeScrollButtonsAndEachSheetGetsItsOwnPager() async throws {
    let (nav, _) = try await makeNavigator()
    nav.activate(.settingsPage(.licenses))
    let pager = nav.pager
    // Directions and shoulder buttons scroll rather than move a focus the page doesn't have. The pager's own tests check
    // where they land.
    press(nav, .down, .pageDown)
    #expect(nav.sheet != nil)
    #expect(nav.focus == nil)
    press(nav, .cancel)
    #expect(nav.sheet == nil)
    #expect(nav.pager !== pager)
}

@MainActor
@Test func settingsPagesOpenFreshExceptLudusaviWhichKeepsWhatWasTyped() async throws {
    let (nav, _) = try await makeNavigator()
    nav.activate(.settingsPage(.metadata))
    let metadata = nav.metadataSettings
    press(nav, .cancel)
    nav.activate(.settingsPage(.metadata))
    #expect(nav.metadataSettings !== metadata)

    nav.hub.input.noteInput(.gamepad)
    press(nav, .cancel)
    nav.activate(.settingsPage(.saves))
    let saves = nav.saveSettings
    press(nav, .down, .down, .confirm)
    #expect(nav.keyboard != nil)
    // Closing the page under its keyboard, as a swipe does, drops the keyboard.
    nav.sheet = nil
    #expect(saves.keyboard == nil)
    nav.activate(.settingsPage(.saves))
    #expect(nav.saveSettings === saves)
}

@MainActor
@Test func splitPageActionsPutTheFolderButtonsOnARowUnderPlay() async throws {
    let (nav, _) = try await makeNavigator()
    nav.pageActions = .split
    // Hide ends the first row, so Right stays there, and Down reaches the folder button drawn under Play.
    nav.setFocus(.pageLock)
    press(nav, .right)
    #expect(nav.focus == .pageLock)
    nav.setFocus(.pagePlay)
    press(nav, .down)
    #expect(nav.focus == .pageShowFolder)
    press(nav, .right)
    #expect(nav.focus != .pageShowFolder)
}

@MainActor
@Test func stackedPageActionsTakeTheirOwnRowUnderPlay() async throws {
    let (nav, _) = try await makeNavigator()
    nav.setFocus(.pagePlay)
    press(nav, .right)
    #expect(nav.focus == .pageArtwork)
    // A narrow window puts Artwork and the rest under Play, so Down reaches them and Right has nowhere to go.
    nav.pageActions = .stacked
    nav.setFocus(.pagePlay)
    press(nav, .right)
    #expect(nav.focus == .pagePlay)
    press(nav, .down)
    #expect(nav.focus == .pageArtwork)
    // They sit two to a row, as the page draws them, so Right and Down move as they look.
    press(nav, .right)
    #expect(nav.focus == .pageMetadata)
    press(nav, .down)
    #expect(nav.focus == .pageLock)
    press(nav, .up, .up)
    #expect(nav.focus == .pagePlay)
}

@MainActor
@Test func eachLibraryLayoutHasItsOwnHomeRowsAndTheViewButtonStepsThroughThem() async throws {
    let (nav, id) = try await makeNavigator()
    nav.hub.library.update(id) { $0.lastPlayedAt = .now }
    nav.back()
    #expect(nav.focus == .tile(.recent, id) || nav.focus == .tile(.all, id))
    // One played game shows in the hero and at the top of All games, so it gets no Recently played shelf of its own.
    nav.layout = .featured
    #expect(nav.rows().map(\.id) == ["bar", "hero", "all"])
    nav.layout = .capsules
    #expect(nav.rows().map(\.id) == ["bar", "all"])
    // The header list leaves out Recently played, which would repeat the top of All games.
    nav.layout = .headers
    #expect(nav.rows().map(\.id) == ["bar", "all-0"])
    #expect(nav.rows().first?.items == [.addGame, .layoutButton, .lockButton, .settingsButton])
    nav.setFocus(.layoutButton)
    press(nav, .confirm)
    #expect(nav.layout == .grid)
    // The grid leaves out Recently played too, and lays its shelves out in rows of the grid's columns.
    #expect(nav.rows().map(\.id) == ["bar", "all-0"])
    press(nav, .down)
    #expect(nav.focus == .tile(.all, id))
    nav.setFocus(.layoutButton)
    press(nav, .confirm)
    #expect(nav.layout == .featured)
    #expect(nav.focus == .layoutButton)
    #expect(UserDefaults.standard.string(forKey: LibraryLayout.storageKey) == LibraryLayout.featured.rawValue)
}

@MainActor
@Test func recentlyPlayedShowsOnceTwoGamesHaveBeenPlayed() async throws {
    let (nav, id) = try await makeNavigator(games: ["Test Game", "Other Game"])
    nav.back()
    nav.layout = .capsules
    nav.hub.library.update(id) { $0.lastPlayedAt = .now }
    #expect(!nav.rows().map(\.id).contains("recent"))
    nav.hub.library.update(GameID("Other Game")) { $0.lastPlayedAt = .now }
    #expect(nav.rows().map(\.id) == ["bar", "recent", "all"])
    // The header list and the grid never show it.
    nav.layout = .grid
    #expect(!nav.rows().map(\.id).contains("recent"))
}

/// A layout stored by an earlier version must still load, so the raw values never change.
@Test func storedLibraryLayoutsKeepTheirRawValues() {
    #expect(LibraryLayout.allCases.map(\.rawValue) == ["featured", "capsules", "headers", "grid"])
}

@MainActor
@Test func xOpensTheFocusedTilesMenuWithTheGamePagesActions() async throws {
    let (nav, id) = try await makeNavigator()
    nav.back()
    nav.layout = .capsules
    nav.setFocus(.tile(.all, id))
    press(nav, .dash)
    guard case .gameMenu(id)? = nav.sheet else { Issue.record("no game menu"); return }
    let actions: [Navigator.GameAction] = [.play, .openPage, .artwork, .metadata, .hide, .showFolder, .remove]
    #expect(nav.rows().flatMap(\.items) == actions.map { .gameAction($0) })
    #expect(nav.focus == .gameAction(.play))
    press(nav, .down, .confirm)
    #expect(nav.sheet == nil && nav.route == .game(id))
    nav.back()
    #expect(nav.focus == .tile(.all, id))
    press(nav, .dash, .down, .down, .confirm)
    guard case .artwork? = nav.sheet else { Issue.record("no artwork editor"); return }
    press(nav, .cancel)
    #expect(nav.sheet == nil && nav.focus == .tile(.all, id))
    // X does nothing where no game has focus.
    nav.setFocus(.settingsButton)
    press(nav, .dash)
    #expect(nav.sheet == nil)
}

@MainActor
@Test func removingAGameAsksFirstWithCancelFocused() async throws {
    let (nav, id) = try await makeNavigator()
    nav.perform(.remove, on: id)
    guard case .confirm? = nav.sheet else { Issue.record("no confirmation"); return }
    #expect(nav.focus == .confirmCancel)
    #expect(nav.rows().flatMap(\.items) == [.confirmAction, .confirmCancel])
    press(nav, .confirm)
    #expect(nav.sheet == nil)
    #expect(FileManager.default.fileExists(atPath: nav.hub.library.folder(for: id).path))
    #expect(nav.hub.library.games.map(\.id) == [id])
}

@MainActor
@Test func stackedConfirmationButtonsMoveUpAndDown() async throws {
    let (nav, id) = try await makeNavigator()
    nav.confirmationStacked = true
    nav.perform(.remove, on: id)
    guard case .confirm? = nav.sheet else { Issue.record("no confirmation"); return }
    // Drawn one above the other, as on the folded iPhone Duo, so Up reaches the action and Down comes back to Cancel.
    #expect(nav.focus == .confirmCancel)
    press(nav, .up)
    #expect(nav.focus == .confirmAction)
    press(nav, .down)
    #expect(nav.focus == .confirmCancel)
    press(nav, .cancel)
    #expect(nav.sheet == nil)
}

@MainActor
@Test func settingsListsEachAddedFolderWithItsButtons() async throws {
    let (nav, _) = try await makeNavigator()
    let added = nav.hub.library.paths.gamesRoot.deletingLastPathComponent().appendingPathComponent("Added", isDirectory: true)
    try FileManager.default.createDirectory(at: added, withIntermediateDirectories: true)
    try await nav.hub.addLibraryFolder(added)
    let folder = try #require(nav.hub.library.folders.first)
    nav.back()
    nav.push(.settings)
    let items = nav.rows().map(\.items)
    #expect(items.prefix(4) == [[.back], [.openFolder], [.showLibraryFolder(folder.id), .removeLibraryFolder(folder.id)], [.addLibraryFolder]])
    nav.activate(.removeLibraryFolder(folder.id))
    guard case let .confirm(confirmation)? = nav.sheet else { Issue.record("no confirmation"); return }
    // What Remove folder runs, awaited here rather than in the task the button starts.
    nav.sheet = nil
    await confirmation.perform()
    #expect(nav.hub.library.folders.isEmpty)
    #expect(FileManager.default.fileExists(atPath: added.path))
}

@MainActor
@Test func screenshotTilesAreAGridUnderTheActionsAndTheViewerReturnsFocusToTheLastOneShown() async throws {
    let (nav, id) = try await makeNavigator()
    let shots = (0..<10).map { Screenshot(url: URL(string: "https://example.com/\($0).jpg")!, thumbnail: URL(string: "https://example.com/\($0)-t.jpg")!) }
    nav.hub.library.update(id) { $0.metadata = GameMetadata(screenshots: shots) }
    nav.screenshotColumns = 3

    // Ten don't fit three rows of three, so the grid shows two rows and a Show all button, then the engine row.
    press(nav, .down)
    #expect(nav.focus == .pageScreenshot(0))
    press(nav, .right, .down)
    #expect(nav.focus == .pageScreenshot(4))
    press(nav, .down)
    #expect(nav.focus == .pageScreenshotsMore)
    press(nav, .confirm)
    #expect(nav.showsAllScreenshots)
    press(nav, .up)
    #expect(nav.focus == .pageScreenshot(9))
    press(nav, .down, .down)
    #expect(nav.focus == .pageEngine)
    press(nav, .up, .confirm)
    #expect(!nav.showsAllScreenshots)

    // The viewer takes left and right, and B returns focus to the screenshot it showed last, opening the grid for it.
    nav.select(.pageScreenshot(1))
    guard case let .screenshots(viewer)? = nav.sheet else { Issue.record("no screenshot viewer"); return }
    #expect(nav.presentedSheet == nil, "the viewer is an overlay, not a presented sheet")
    nav.hover(.pageScreenshot(2))
    #expect(nav.focus != .pageScreenshot(2), "tiles behind the viewer can't take focus")
    press(nav, .right, .right, .right, .right, .right, .right, .right, .right, .right)
    #expect(viewer.index == 9)
    press(nav, .left, .left)
    #expect(viewer.index == 7)
    press(nav, .cancel)
    #expect(nav.sheet == nil)
    #expect(nav.showsAllScreenshots)
    #expect(nav.focus == .pageScreenshot(7))

    // A narrower window that collapses the grid to fewer tiles shows all of them rather than hide the focused one.
    nav.showsAllScreenshots = false
    nav.screenshotColumns = 4
    nav.setFocus(.pageScreenshot(8))
    nav.screenshotColumns = 3
    #expect(nav.showsAllScreenshots)
    #expect(nav.focus == .pageScreenshot(8))

    // A metadata match applied while the viewer shows finds the last screenshot again by URL, or falls back to the first.
    nav.select(.pageScreenshot(5))
    nav.hub.library.update(id) { $0.metadata?.screenshots = Array(shots[4...6]) }
    press(nav, .cancel)
    #expect(nav.focus == .pageScreenshot(1))
    nav.select(.pageScreenshot(2))
    nav.hub.library.update(id) { $0.metadata?.screenshots = Array(shots[0...1]) }
    press(nav, .confirm)
    #expect(nav.focus == .pageScreenshot(0))
    nav.hub.library.update(id) { $0.metadata?.screenshots = shots }

    // The window can resize under another sheet. Closing it brings focus back to a screenshot the grid shows, and a Show
    // all button that went away hands focus to the last screenshot.
    nav.showsAllScreenshots = false
    nav.screenshotColumns = 4
    nav.setFocus(.pageScreenshot(8))
    nav.activate(.pageEngine)
    nav.screenshotColumns = 3
    press(nav, .cancel)
    #expect(nav.showsAllScreenshots)
    #expect(nav.focus == .pageScreenshot(8))
    nav.showsAllScreenshots = false
    nav.setFocus(.pageScreenshotsMore)
    nav.activate(.pageEngine)
    nav.screenshotColumns = 4
    press(nav, .cancel)
    #expect(nav.focus == .pageScreenshot(9))

    // A shorter list shows every screenshot without the button.
    nav.hub.library.update(id) { $0.metadata?.screenshots = Array(shots.prefix(9)) }
    nav.push(.game(id))
    #expect(!nav.showsAllScreenshots)
    #expect(!nav.rows().contains { $0.items.contains(.pageScreenshotsMore) })
    #expect(nav.rows().flatMap(\.items).filter { if case .pageScreenshot = $0 { true } else { false } }.count == 9)
}

@MainActor
@Test func videosLeadTheMediaGridAndTheirPlayerTogglesOnConfirmAndStopsWhenClosed() async throws {
    let (nav, id) = try await makeNavigator()
    let shots = (0..<4).map { Screenshot(url: URL(string: "https://example.com/\($0).jpg")!, thumbnail: URL(string: "https://example.com/\($0)-t.jpg")!) }
    let videos = (0..<2).map {
        Video(title: "Trailer \($0)", url: URL(filePath: "/nonexistent/\($0).mp4"), thumbnail: URL(string: "https://example.com/v\($0).jpg")!)
    }
    nav.hub.library.update(id) { $0.metadata = GameMetadata(screenshots: shots, videos: videos) }
    nav.screenshotColumns = 3

    press(nav, .down)
    #expect(nav.focus == .pageVideo(0))
    press(nav, .right, .right)
    #expect(nav.focus == .pageScreenshot(0))
    press(nav, .down)
    #expect(nav.focus == .pageScreenshot(3))
    press(nav, .up, .left)
    #expect(nav.focus == .pageVideo(1))

    press(nav, .confirm)
    guard case let .video(playback)? = nav.sheet else { Issue.record("no video player"); return }
    #expect(playback.video == videos[1])
    #expect(nav.presentedSheet == nil, "the player is an overlay, not a presented sheet")
    #expect(playback.isPlaying)
    press(nav, .confirm)
    #expect(!playback.isPlaying)
    press(nav, .confirm)
    #expect(playback.isPlaying)
    nav.hover(.pageScreenshot(0))
    #expect(nav.focus != .pageScreenshot(0), "tiles behind the player can't take focus")

    press(nav, .cancel)
    #expect(nav.sheet == nil)
    #expect(playback.player.currentItem == nil)
    #expect(!playback.isPlaying)
    #expect(nav.focus == .pageVideo(1))

    nav.select(.pageVideo(0))
    guard case let .video(replaced)? = nav.sheet else { Issue.record("no video player"); return }
    nav.activate(.pageEngine)
    #expect(replaced.player.currentItem == nil, "a sheet that replaces the player stops it too")

    nav.back()
    nav.hub.library.update(id) { $0.metadata?.videos = nil }
    #expect(nav.focus == .pageVideo(0))
    nav.screenshotColumns = 2
    #expect(nav.focus == .pageScreenshot(3), "a video that went away hands focus to the last tile")
}

@MainActor
@Test func aVerticalBarStacksItsButtonsSoUpAndDownMoveThroughThem() async throws {
    let (nav, id) = try await makeNavigator()
    nav.back()
    nav.layout = .headers
    nav.verticalBar = true
    #expect(nav.rows().map(\.id) == ["bar-addGame", "bar-layoutButton", "bar-lockButton", "bar-settingsButton", "all-0"])
    nav.setFocus(.addGame)
    press(nav, .down)
    #expect(nav.focus == .layoutButton)
    press(nav, .down, .down, .down)
    #expect(nav.focus == .tile(.all, id))
    press(nav, .up)
    #expect(nav.focus == .settingsButton)
    nav.verticalBar = false
    #expect(nav.rows().map(\.id) == ["bar", "all-0"])
}

@MainActor
@Test func runtimeLicensesQueueBehindAnImportOrAnotherLicense() async throws {
    let (nav, _) = try await makeNavigator()
    let url = try #require(URL(string: "https://example.com/rtp.zip"))
    let pkg1 = RuntimePackage(id: "rtp1", name: "RTP 1", download: url, sha256: "0", size: 1,
                              installer: .innoSetup(path: nil), licensePage: url)
    let pkg2 = RuntimePackage(id: "rtp2", name: "RTP 2", download: url, sha256: "0", size: 1,
                              installer: .innoSetup(path: nil), licensePage: url)
    let pkg3 = RuntimePackage(id: "rtp3", name: "RTP 3", download: url, sha256: "0", size: 1,
                              installer: .innoSetup(path: nil), licensePage: url)
    var answers: [String: Bool] = [:]
    let first = LicenseRequest(package: pkg1, text: "License 1") { answers["rtp1"] = $0 }
    let second = LicenseRequest(package: pkg2, text: "License 2") { answers["rtp2"] = $0 }
    let third = LicenseRequest(package: pkg3, text: "License 3") { answers["rtp3"] = $0 }

    nav.openImport()
    guard case .importGame = nav.sheet else { Issue.record("expected import sheet"); return }

    nav.runtimes.onLicense?(first)
    guard case .importGame = nav.sheet else { Issue.record("license replaced import sheet"); return }
    #expect(answers.isEmpty)

    nav.sheet = nil
    #expect(nav.sheet == nil)
    #expect(nav.presentedSheet == nil)

    nav.runtimes.onLicense?(second)
    #expect(nav.sheet == nil)
    #expect(answers.isEmpty)

    nav.sheetDismissed()
    guard case let .license(shownFirst)? = nav.sheet else { Issue.record("expected first license"); return }
    #expect(shownFirst.id == "rtp1")
    #expect(answers.isEmpty)

    nav.runtimes.onLicense?(third)
    guard case let .license(stillFirst)? = nav.sheet else { Issue.record("third license replaced first"); return }
    #expect(stillFirst.id == "rtp1")
    #expect(answers.isEmpty)

    nav.activate(.licenseAccept)
    #expect(answers["rtp1"] == true)
    #expect(nav.sheet == nil)

    nav.sheetDismissed()
    guard case let .license(shownSecond)? = nav.sheet else { Issue.record("expected second license"); return }
    #expect(shownSecond.id == "rtp2")

    nav.activate(.licenseDecline)
    #expect(answers["rtp2"] == false)
    #expect(nav.sheet == nil)

    nav.sheetDismissed()
    guard case let .license(shownThird)? = nav.sheet else { Issue.record("expected third license"); return }
    #expect(shownThird.id == "rtp3")

    nav.activate(.licenseAccept)
    #expect(answers["rtp3"] == true)
    #expect(nav.sheet == nil)

    nav.sheetDismissed()
    #expect(nav.sheet == nil)

    let fourth = LicenseRequest(package: pkg1, text: "License 4") { answers["rtp4"] = $0 }
    nav.setFocus(.pageArtwork)
    nav.activate(.pageArtwork)
    nav.runtimes.onLicense?(fourth)
    #expect(nav.sheet == nil)
    #expect(answers["rtp4"] == nil)

    nav.sheetDismissed()
    guard case let .license(shownFourth)? = nav.sheet else { Issue.record("expected fourth license"); return }
    #expect(shownFourth.id == "rtp1")
    nav.activate(.licenseAccept)
    #expect(answers["rtp4"] == true)
    #expect(nav.sheet == nil)
    #expect(nav.focus == .pageArtwork)
    nav.sheetDismissed()

    let immediate = LicenseRequest(package: pkg2, text: "License 5") { answers["rtp5"] = $0 }
    nav.runtimes.onLicense?(immediate)
    guard case let .license(shownImmediate)? = nav.sheet else { Issue.record("expected immediate license"); return }
    #expect(shownImmediate.id == "rtp2")
    nav.activate(.licenseDecline)
    #expect(answers["rtp5"] == false)
}

@MainActor
@Test func leavingSettingsOpenedOverAGamePageFocusesTheGamePage() async throws {
    let (nav, id) = try await makeNavigator()
    nav.push(.settings)
    nav.back()
    #expect(nav.route == .game(id))
    #expect(nav.focus == .pagePlay)
}
