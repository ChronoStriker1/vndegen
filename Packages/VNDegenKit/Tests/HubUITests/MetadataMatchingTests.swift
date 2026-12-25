import Foundation
import GameInput
import Lock
import SaveSync
import Synchronization
import TestSupport
import Testing
import VNCore
@testable import HubUI
@testable import Metadata

private final class Gate: Sendable {
    private let state = Mutex<(open: Bool, waiting: [CheckedContinuation<Void, Never>])>((false, []))

    func wait() async {
        await withCheckedContinuation { continuation in
            let open = state.withLock { state in
                if !state.open { state.waiting.append(continuation) }
                return state.open
            }
            if open { continuation.resume() }
        }
    }

    func open() {
        state.withLock { state in
            state.open = true
            defer { state.waiting = [] }
            return state.waiting
        }.forEach { $0.resume() }
    }
}

private final class SearchNetwork: Sendable {
    private let titles = Mutex<[String]>([])
    let gate = Gate()
    let held: String?

    init(holding held: String? = nil) { self.held = held }

    var searched: [String] { titles.withLock { $0 } }

    var http: HTTP {
        HTTP { [self] request in
            let url = request.url!
            if url.path.contains("storesearch") {
                let term = URLComponents(url: url, resolvingAgainstBaseURL: false)?.queryItems?.first { $0.name == "term" }?.value ?? ""
                titles.withLock { $0.append(term) }
                if term == held { await gate.wait() }
            }
            return (Data(), HTTPURLResponse(url: url, statusCode: 404, httpVersion: nil, headerFields: nil)!)
        }
    }
}

private final class NoKeys: CredentialStore {
    func read(_ credential: Credential) -> String? { nil }
    func write(_ credential: Credential, _ value: String?) throws {}
}

private let earlier = try! Date("2025-01-01T00:00:00Z", strategy: .iso8601)

@MainActor
private struct Scenario {
    let base = TestFolders.root.appendingPathComponent("matching-\(UUID().uuidString)", isDirectory: true)
    var paths: LibraryPaths { LibraryPaths(gamesRoot: base.appendingPathComponent("Games"), support: base.appendingPathComponent("Support")) }
    let library: LibraryStore
    let network: SearchNetwork
    let hub: Hub

    init(old: [String], holding held: String? = nil, folders: [String: [String]] = [:]) async throws {
        let paths = LibraryPaths(gamesRoot: base.appendingPathComponent("Games"), support: base.appendingPathComponent("Support"))
        for name in old { try FileManager.default.createDirectory(at: paths.gamesRoot.appendingPathComponent(name), withIntermediateDirectories: true) }
        library = LibraryStore(paths: paths, engines: [])
        await library.refresh()
        for (folder, names) in folders.sorted(by: { $0.key < $1.key }) {
            let root = base.appendingPathComponent(folder, isDirectory: true)
            for name in names { try FileManager.default.createDirectory(at: root.appendingPathComponent(name), withIntermediateDirectories: true) }
            try await library.addFolder(root)
        }
        for game in library.games { library.update(game.id) { $0.addedAt = earlier } }
        network = SearchNetwork(holding: held)
        hub = Self.hub(library, network)
    }

    static func hub(_ library: LibraryStore, _ network: SearchNetwork) -> Hub {
        Hub(library: library, metadata: MetadataService(credentials: NoKeys(), http: network.http), input: InputHub(),
            lock: LockService(keychainService: "vndegen-tests-\(UUID().uuidString)", defaults: UserDefaults(suiteName: UUID().uuidString)!),
            saveSync: SaveSyncService(library: library))
    }

    func add(_ name: String, in folder: String? = nil) throws {
        let root = folder.map { base.appendingPathComponent($0, isDirectory: true) } ?? paths.gamesRoot
        try FileManager.default.createDirectory(at: root.appendingPathComponent(name), withIntermediateDirectories: true)
    }

    func started() async {
        for _ in 0..<500 where network.searched.isEmpty { try? await Task.sleep(for: .milliseconds(10)) }
    }

    func finish() async {
        network.gate.open()
        await hub.matching?.value
    }
}

@MainActor
@Test func aGameAddedWhileAPassRunsIsMatchedNextAndOnce() async throws {
    let scenario = try await Scenario(old: ["Alpha", "Bravo", "Charlie"], holding: "Alpha")
    await scenario.hub.refreshLibrary()
    await scenario.started()
    try scenario.add("Zulu")
    await scenario.hub.refreshLibrary()
    await scenario.hub.refreshLibrary()
    await scenario.finish()

    #expect(scenario.network.searched == ["Alpha", "Zulu", "Bravo", "Charlie"])
}

@MainActor
@Test func gamesAddedOneAfterAnotherDuringAPassAreMatchedNewestFirst() async throws {
    let scenario = try await Scenario(old: ["Alpha", "Bravo"], holding: "Alpha")
    await scenario.hub.refreshLibrary()
    await scenario.started()
    try scenario.add("Yankee")
    await scenario.hub.refreshLibrary()
    scenario.library.update(GameID("Yankee")) { $0.addedAt = try! Date("2026-12-24T12:00:00Z", strategy: .iso8601) }
    try scenario.add("Xray")
    await scenario.hub.refreshLibrary()
    scenario.library.update(GameID("Xray")) { $0.addedAt = try! Date("2026-12-24T12:01:00Z", strategy: .iso8601) }
    await scenario.finish()

    #expect(scenario.network.searched == ["Alpha", "Xray", "Yankee", "Bravo"])
}

@MainActor
@Test func newGamesComeBeforeOlderUnmatchedOnesAndGamesAddedTogetherKeepLibraryOrder() async throws {
    let scenario = try await Scenario(old: ["Alpha", "Bravo"])
    for name in ["Zulu", "Yankee", "Xray"] { try scenario.add(name) }
    await scenario.library.refresh()
    let together = ["Zulu": "2026-12-24T12:00:01Z", "Yankee": "2026-12-24T12:00:02Z", "Xray": "2026-12-24T12:00:59Z"]
    for (name, date) in together { scenario.library.update(GameID(name)) { $0.addedAt = try! Date(date, strategy: .iso8601) } }
    await scenario.hub.refreshLibrary()
    await scenario.finish()

    #expect(scenario.network.searched == ["Xray", "Yankee", "Zulu", "Alpha", "Bravo"])
}

@MainActor
@Test func aWholeLibraryScannedAtOnceIsMatchedInLibraryOrder() async throws {
    let scenario = try await Scenario(old: [])
    for name in ["Charlie", "Alpha", "Bravo"] { try scenario.add(name) }
    await scenario.hub.refreshLibrary()
    await scenario.finish()

    #expect(scenario.network.searched == ["Alpha", "Bravo", "Charlie"])
}

@MainActor
@Test func lockedGamesAreMatchedLikeAnyOther() async throws {
    let scenario = try await Scenario(old: ["Alpha", "Bravo"])
    try scenario.add("Zulu")
    await scenario.library.refresh()
    for name in ["Bravo", "Zulu"] { scenario.library.update(GameID(name)) { $0.isLocked = true } }
    await scenario.hub.refreshLibrary()
    await scenario.finish()

    #expect(scenario.network.searched == ["Zulu", "Alpha", "Bravo"])
}

@MainActor
@Test func gamesInAFolderThatBecomesUnreachableDuringAPassAreStillMatched() async throws {
    let scenario = try await Scenario(old: ["Alpha", "Bravo"], holding: "Alpha", folders: ["External": ["Far One", "Far Two"]])
    let external = scenario.base.appendingPathComponent("External", isDirectory: true)
    defer { try? FileManager.default.setAttributes([.posixPermissions: 0o755], ofItemAtPath: external.path) }
    await scenario.hub.refreshLibrary()
    await scenario.started()
    try FileManager.default.setAttributes([.posixPermissions: 0], ofItemAtPath: external.path)
    await scenario.hub.refreshLibrary()
    #expect(scenario.library.unavailableReason(GameID("Far One")) != nil)
    await scenario.finish()

    #expect(scenario.network.searched == ["Alpha", "Bravo", "Far One", "Far Two"])
}

@MainActor
@Test func aGameWhoseFolderIsDeletedDuringAPassIsNotSearched() async throws {
    let scenario = try await Scenario(old: ["Alpha", "Bravo", "Charlie"], holding: "Alpha")
    await scenario.hub.refreshLibrary()
    await scenario.started()
    try FileManager.default.removeItem(at: scenario.paths.gamesRoot.appendingPathComponent("Bravo"))
    await scenario.hub.refreshLibrary()
    await scenario.finish()

    #expect(scenario.network.searched == ["Alpha", "Charlie"])
}

@MainActor
@Test func aFolderAddedDuringAPassHasItsGamesMatchedNext() async throws {
    let scenario = try await Scenario(old: ["Alpha", "Bravo"], holding: "Alpha")
    await scenario.hub.refreshLibrary()
    await scenario.started()
    let external = scenario.base.appendingPathComponent("External", isDirectory: true)
    for name in ["Yankee", "Xray"] { try scenario.add(name, in: "External") }
    try await scenario.hub.addLibraryFolder(external)
    await scenario.finish()

    #expect(scenario.network.searched == ["Alpha", "Xray", "Yankee", "Bravo"])
}

@MainActor
@Test func aNewGameStillComesFirstAfterQuittingBeforeItWasMatched() async throws {
    let scenario = try await Scenario(old: ["Alpha", "Bravo"], holding: "Zulu")
    try scenario.add("Zulu")
    await scenario.hub.refreshLibrary()
    await scenario.started()
    await scenario.hub.prepareToQuit()
    #expect(scenario.network.searched == ["Zulu"])

    let reopened = LibraryStore(paths: scenario.paths, engines: [])
    let network = SearchNetwork()
    let hub = Scenario.hub(reopened, network)
    await hub.refreshLibrary()
    await hub.matching?.value
    scenario.network.gate.open()

    #expect(network.searched == ["Zulu", "Alpha", "Bravo"])
}
