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

private final class RetryNetwork: Sendable {
    private let details = Mutex<[String]>([])
    private let healed = Mutex(false)

    var asked: [String] { details.withLock { $0 } }
    func heal() { healed.withLock { $0 = true } }

    var http: HTTP {
        HTTP(send: { [self] request in
            let url = request.url!
            if url.path.contains("appdetails") {
                details.withLock { $0.append(url.query ?? "") }
                if !healed.withLock({ $0 }) { throw URLError(.timedOut) }
                let body = Data(#"{"1":{"success":true,"data":{"name":"One","steam_appid":1}},"2":{"success":true,"data":{"name":"Two","steam_appid":2}}}"#.utf8)
                return (body, HTTPURLResponse(url: url, statusCode: 200, httpVersion: nil, headerFields: ["Content-Type": "application/json"])!)
            }
            return (Data(), HTTPURLResponse(url: url, statusCode: 404, httpVersion: nil, headerFields: nil)!)
        }, health: HostHealth(retry: .milliseconds(10)))
    }
}

private final class NoKeys: CredentialStore {
    func read(_ credential: Credential) -> String? { nil }
    func write(_ credential: Credential, _ value: String?) throws {}
}

@MainActor
@Test func aRescanRetriesInterruptedMatchesAndStopsAtTheFirstWhileTheSourceIsStillDown() async throws {
    let base = TestFolders.root.appendingPathComponent("interrupted-\(UUID().uuidString)", isDirectory: true)
    let paths = LibraryPaths(gamesRoot: base.appendingPathComponent("Games"), support: base.appendingPathComponent("Support"))
    for name in ["One", "Two", "Three"] {
        try FileManager.default.createDirectory(at: paths.gamesRoot.appendingPathComponent(name), withIntermediateDirectories: true)
    }
    let library = LibraryStore(paths: paths, engines: [])
    await library.refresh()
    for (name, app) in ["One": "1", "Two": "2", "Three": "3"] {
        library.update(GameID(name)) {
            $0.metadata = GameMetadata(refs: [ExternalRef(source: .steam, id: app)])
            $0.interruptedArtwork = name == "Three" ? nil : [:]
        }
    }
    let network = RetryNetwork()
    let hub = Hub(library: library, metadata: MetadataService(credentials: NoKeys(), http: network.http), input: InputHub(),
                  lock: LockService(keychainService: "vndegen-tests-\(UUID().uuidString)", defaults: UserDefaults(suiteName: UUID().uuidString)!),
                  saveSync: SaveSyncService(library: library))

    await hub.refreshLibrary()
    await hub.retrying?.value
    #expect(network.asked.count == 1)
    #expect(library.games.count { $0.interruptedArtwork != nil } == 2)

    network.heal()
    try await Task.sleep(for: .milliseconds(100))
    await hub.refreshLibrary()
    await hub.retrying?.value
    #expect(network.asked.count == 3)
    #expect(library.games.count { $0.interruptedArtwork != nil } == 0)
}
