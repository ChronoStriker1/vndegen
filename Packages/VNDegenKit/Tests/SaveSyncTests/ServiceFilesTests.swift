import Foundation
import TestSupport
import Testing
import VNCore
@testable import SaveSync

@MainActor
private func serviceFolder() async throws -> (library: LibraryStore, directory: URL) {
    let base = try temporaryDirectory()
    _ = try makeGame(in: base, saves: ["file1.rmmzsave": "one"])
    let library = LibraryStore(paths: LibraryPaths(gamesRoot: base.appendingPathComponent("Games"), support: base.appendingPathComponent("Support")),
                               engines: [])
    await library.refresh()
    let directory = library.paths.support.appendingPathComponent("SaveSync", isDirectory: true)
    try fm.createDirectory(at: directory, withIntermediateDirectories: true)
    return (library, directory)
}

private func fileNumber(_ url: URL) throws -> UInt64 {
    try #require(try fm.attributesOfItem(atPath: url.path)[.systemFileNumber] as? UInt64)
}

@MainActor
@Test func startingUpWritesTheSettingsOnlyWhenTheyChanged() async throws {
    let (library, directory) = try await serviceFolder()
    let settings = directory.appendingPathComponent("settings.json")
    #expect(!fm.fileExists(atPath: settings.path))
    let first = SaveSyncService(library: library, connector: nil, manifest: nil, configRetention: nil)
    let written = try Data(contentsOf: settings)
    let number = try fileNumber(settings)

    let second = SaveSyncService(library: library, connector: nil, manifest: nil, configRetention: nil)
    #expect(second.deviceID == first.deviceID)
    #expect(try fileNumber(settings) == number)
    #expect(try Data(contentsOf: settings) == written)

    try Data(#"{"autoBackup":true}"#.utf8).write(to: settings)
    let third = SaveSyncService(library: library, connector: nil, manifest: nil, configRetention: nil)
    #expect(third.autoBackup)
    #expect(try String(contentsOf: settings, encoding: .utf8).contains(third.deviceID))
    #expect(SaveSyncService(library: library, connector: nil, manifest: nil, configRetention: nil).deviceID == third.deviceID)
}

@MainActor
@Test(.timeLimit(.minutes(1))) func forgettingTheServerTakesItsCopyAwayAtOnce() async throws {
    let (library, directory) = try await serviceFolder()
    let service = SaveSyncService(library: library, connector: nil, manifest: nil, configRetention: nil)
    try service.setServer(host: "nas.example", port: 445, guest: true, username: "", password: "", path: "games/Ludusavi")
    let mirror = directory.appendingPathComponent("Store")
    func fill() throws {
        try fm.createDirectory(at: mirror.appendingPathComponent("G/backup-1/drive-0"), withIntermediateDirectories: true)
        try Data("name: G\ndrives: {}\nbackups: []\n".utf8).write(to: mirror.appendingPathComponent("G/mapping.yaml"))
    }
    func leftovers() throws -> [String] { try fm.contentsOfDirectory(atPath: directory.path).filter { $0.hasPrefix("Store") } }

    try fill()
    try service.setServer(host: "nas.example", port: 445, guest: true, username: "", password: "", path: "games/Ludusavi")
    #expect(fm.fileExists(atPath: mirror.path))
    try service.setServer(host: "other.example", port: 445, guest: true, username: "", password: "", path: "games/Ludusavi")
    #expect(!fm.fileExists(atPath: mirror.path))
    try fill()
    service.forgetServer()
    #expect(!fm.fileExists(atPath: mirror.path))
    while try !leftovers().isEmpty { try await Task.sleep(for: .milliseconds(10)) }

    try fm.createDirectory(at: directory.appendingPathComponent("Store-discarded-left/G"), withIntermediateDirectories: true)
    _ = SaveSyncService(library: library, connector: nil, manifest: nil, configRetention: nil)
    while try !leftovers().isEmpty { try await Task.sleep(for: .milliseconds(10)) }
}

@MainActor
@Test func unreadableSettingsAreKeptInPlaceAndReported() async throws {
    let (library, directory) = try await serviceFolder()
    try fm.createDirectory(at: directory, withIntermediateDirectories: true)
    let settings = directory.appendingPathComponent("settings.json")
    let broken = Data("{not valid json".utf8)
    try broken.write(to: settings)

    let service = SaveSyncService(library: library, connector: nil, manifest: nil, configRetention: nil)
    #expect(try Data(contentsOf: settings) == broken)
    if case let .failed(message) = service.connection {
        #expect(message.contains("settings"))
    } else {
        Issue.record("expected failed connection, got \(service.connection)")
    }
}
