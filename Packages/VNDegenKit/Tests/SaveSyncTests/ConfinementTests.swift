import Foundation
import TestSupport
import Testing
import VNCore
@testable import SaveSync

private let recorded = "/home/deck/Game/save/file1.rmmzsave"

private func mappingText(backup: String = "backup-1", drive: String = "drive-0", file: String = recorded, content: String = "one",
                         registry: String? = nil) -> String {
    let quoted = { (text: String) in text.replacingOccurrences(of: "\\", with: "\\\\") }
    return """
    name: G
    drives:
      "\(quoted(drive))": ""
    backups:
      - name: "\(quoted(backup))"
        when: "2026-01-01T00:00:00Z"
        files:
          "\(quoted(file))":
            hash: \(sha1(content))
            size: \(content.utf8.count)
        registry:
          hash: \(registry ?? "~")
        children: []

    """
}

private struct Store {
    let base: URL
    let store: LudusaviStore
    let gameDir: URL
    let locations: [SaveLocation]
    let snapshot: URL

    init(saves: [String: String] = ["file1.rmmzsave": "mine"]) throws {
        base = try TestFolders.make("savesync")
        store = LudusaviStore(root: base.appendingPathComponent("store/backups"))
        gameDir = store.root.appendingPathComponent("G")
        try fm.createDirectory(at: gameDir, withIntermediateDirectories: true)
        locations = try makeGame(in: base, saves: saves)
        snapshot = base.appendingPathComponent("snapshot")
    }

    func writeMapping(_ text: String) throws {
        try Data(text.utf8).write(to: gameDir.appendingPathComponent("mapping.yaml"))
    }

    func put(_ content: String, at relative: String) throws {
        let url = gameDir.appendingPathComponent(relative)
        try fm.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
        try Data(content.utf8).write(to: url)
    }

    func restore() throws -> RestoreReport {
        try store.restore(folder: "G", backup: nil, locations: locations, snapshot: snapshot)
    }

    func backUp(_ retention: Retention? = nil) throws -> BackupReport {
        try store.backUp(folder: "G", title: "G", game: GameID("G"), locations: locations, retention: retention, os: "mac", comment: nil)
    }
}

@Test func aSoundMappingStillRestores() throws {
    let setup = try Store()
    try setup.writeMapping(mappingText())
    try setup.put("one", at: "backup-1/drive-0/home/deck/Game/save/file1.rmmzsave")
    #expect(try setup.restore().restored == ["file1.rmmzsave"])
    #expect(try contents(of: setup.locations[0]) == ["file1.rmmzsave": "one"])
}

@Test(arguments: ["..", "../outside", "a/b", "a\\b", "", "/abs"])
func aBackupNameThatIsNoFolderNameMakesTheMappingUnreadable(name: String) throws {
    #expect(throws: YAMLError.self) { try LudusaviMapping(yaml: mappingText(backup: name)) }
    let diff = """
    name: G
    drives:
      drive-0: ""
    backups:
      - name: backup-1
        when: "2026-01-01T00:00:00Z"
        files: {}
        registry:
          hash: ~
        children:
          - name: "\(name.replacingOccurrences(of: "\\", with: "\\\\"))"
            when: "2026-01-02T00:00:00Z"
            files: {}
            registry: ~

    """
    #expect(throws: YAMLError.self) { try LudusaviMapping(yaml: diff) }
}

@Test func onlyAFullBackupMayBeTheGameFolderItself() throws {
    #expect(try LudusaviMapping(yaml: mappingText(backup: ".")).backups.first?.name == ".")
    let diff = mappingText().replacingOccurrences(of: "children: []", with: """
    children:
          - name: "."
            when: "2026-01-02T00:00:00Z"
            files: {}
            registry: ~
    """)
    #expect(throws: YAMLError.self) { try LudusaviMapping(yaml: diff) }
}

@Test(arguments: ["..", ".", "../../outside", "drive-0/x", "drive\\0", ""])
func aDriveFolderThatIsNoFolderNameMakesTheMappingUnreadable(drive: String) {
    #expect(throws: YAMLError.self) { try LudusaviMapping(yaml: mappingText(drive: drive)) }
}

@Test func storedPathsNeverLeaveTheBackupFolder() {
    let mapping = LudusaviMapping(name: "G", drives: ["drive-0": ""])
    #expect(mapping.storedPath(of: "/home/deck/a.sav", in: "backup-1") == "backup-1/drive-0/home/deck/a.sav")
    #expect(mapping.storedPath(of: "/home/deck/a.sav", in: ".") == "drive-0/home/deck/a.sav")
    #expect(mapping.storedPath(of: "C:/Users/a.sav", in: "backup-1") == "backup-1/drive-C/Users/a.sav")
    #expect(mapping.storedPath(of: "/home/../../../etc/a.sav", in: "backup-1") == nil)
    #expect(mapping.storedPath(of: "/..", in: "backup-1") == nil)
    #expect(mapping.storedPath(of: "/home/deck/a\0.sav", in: "backup-1") == nil)
    #expect(mapping.storedPath(of: "/", in: "backup-1") == nil)
    for backup in ["..", "../x", "a/b", "a\\b", "", "a\0b"] {
        #expect(mapping.storedPath(of: "/home/deck/a.sav", in: backup) == nil, "\(backup)")
    }
    for drive in ["..", ".", "../x", "a/b", ""] {
        #expect(LudusaviMapping(name: "G", drives: [drive: ""]).storedPath(of: "/home/deck/a.sav", in: "backup-1") == nil, "\(drive)")
    }
}

@Test func restoreNeverReadsAFilePathThatClimbsOutOfTheStore() throws {
    let setup = try Store()
    let climbing = "/home/deck/../../../../../../outside/save/file1.rmmzsave"
    try #require(LudusaviStore.claim(climbing, setup.locations)?.1 == "file1.rmmzsave")
    try setup.writeMapping(mappingText(file: climbing, content: "stolen"))
    let outside = setup.base.appendingPathComponent("store/outside/save/file1.rmmzsave")
    try fm.createDirectory(at: outside.deletingLastPathComponent(), withIntermediateDirectories: true)
    try Data("stolen".utf8).write(to: outside)
    try fm.createDirectory(at: setup.gameDir.appendingPathComponent("backup-1/drive-0/home/deck"), withIntermediateDirectories: true)

    #expect(throws: SaveSyncError.unsupportedPath(climbing)) { try setup.restore() }
    #expect(try contents(of: setup.locations[0]) == ["file1.rmmzsave": "mine"])
    #expect(!fm.fileExists(atPath: setup.snapshot.path))
}

@Test func aBackupNeverCarriesAFilePathThatClimbsOutOfTheStore() throws {
    let setup = try Store()
    let climbing = "/home/deck/../../../../../../outside/other/settings.ini"
    try setup.writeMapping(mappingText(file: climbing, content: "stolen"))
    let outside = setup.base.appendingPathComponent("store/outside/other/settings.ini")
    try fm.createDirectory(at: outside.deletingLastPathComponent(), withIntermediateDirectories: true)
    try Data("stolen".utf8).write(to: outside)
    let before = try String(contentsOf: setup.gameDir.appendingPathComponent("mapping.yaml"), encoding: .utf8)

    #expect(throws: SaveSyncError.unsupportedPath(climbing)) { try setup.backUp(Retention(full: 2, differential: 0)) }
    #expect(try String(contentsOf: setup.gameDir.appendingPathComponent("mapping.yaml"), encoding: .utf8) == before)
    #expect(try fm.contentsOfDirectory(atPath: setup.gameDir.path) == ["mapping.yaml"])
    #expect(try fm.contentsOfDirectory(atPath: setup.base.appendingPathComponent("store").path).sorted() == ["backups", "outside"])
}

@Test func aMappingThatNamesAFolderOutsideTheGameIsNeverPrunedOrRead() throws {
    let setup = try Store()
    let victim = setup.base.appendingPathComponent("store/victim")
    try fm.createDirectory(at: victim, withIntermediateDirectories: true)
    try Data("keep".utf8).write(to: victim.appendingPathComponent("precious.txt"))
    try Data("Windows Registry Editor Version 5.00\r\n".utf8).write(to: victim.appendingPathComponent("registry.reg"))
    try setup.writeMapping(mappingText(backup: "../../victim", registry: sha1("r")))

    #expect(throws: YAMLError.self) { try setup.backUp(Retention(full: 1, differential: 0)) }
    #expect(throws: YAMLError.self) { try setup.restore() }
    #expect(throws: YAMLError.self) { try setup.store.preview(folder: "G", backup: nil, locations: setup.locations) }
    #expect(try fm.contentsOfDirectory(atPath: victim.path).sorted() == ["precious.txt", "registry.reg"])
    #expect(try fm.contentsOfDirectory(atPath: setup.gameDir.path) == ["mapping.yaml"])
}

@Test func aGameFolderNameNeverLeavesTheStore() throws {
    let setup = try Store()
    try Data(mappingText().utf8).write(to: setup.base.appendingPathComponent("store/mapping.yaml"))
    for folder in ["..", ".", "../store", "G/..", ""] {
        #expect(throws: SaveSyncError.unsupportedPath(folder)) { try setup.store.mapping(folder) }
        #expect(throws: SaveSyncError.unsupportedPath(folder)) {
            try setup.store.backUp(folder: folder, title: "G", game: GameID("G"), locations: setup.locations, retention: nil, os: "mac",
                                   comment: nil)
        }
    }
    #expect(try fm.contentsOfDirectory(atPath: setup.base.appendingPathComponent("store").path).sorted() == ["backups", "mapping.yaml"])
}

@Test func restoreNeverReadsThroughALinkOutOfTheStore() throws {
    let setup = try Store()
    try setup.writeMapping(mappingText(content: "stolen"))
    let outside = setup.base.appendingPathComponent("outside")
    try fm.createDirectory(at: outside.appendingPathComponent("home/deck/Game/save"), withIntermediateDirectories: true)
    try Data("stolen".utf8).write(to: outside.appendingPathComponent("home/deck/Game/save/file1.rmmzsave"))
    try fm.createDirectory(at: setup.gameDir.appendingPathComponent("backup-1"), withIntermediateDirectories: true)
    try fm.createSymbolicLink(at: setup.gameDir.appendingPathComponent("backup-1/drive-0"), withDestinationURL: outside)

    let source = setup.gameDir.appendingPathComponent("backup-1/drive-0/home/deck/Game/save/file1.rmmzsave")
    #expect(throws: SaveSyncError.outsideBackupFolder(source.path)) { try setup.restore() }
    #expect(try contents(of: setup.locations[0]) == ["file1.rmmzsave": "mine"])
}

@Test func aBackupNeverCopiesThroughALinkOutOfTheStore() throws {
    let setup = try Store()
    try setup.writeMapping(mappingText(file: "/home/deck/Game/other/settings.ini", content: "stolen"))
    let outside = setup.base.appendingPathComponent("outside")
    try fm.createDirectory(at: outside.appendingPathComponent("home/deck/Game/other"), withIntermediateDirectories: true)
    try Data("stolen".utf8).write(to: outside.appendingPathComponent("home/deck/Game/other/settings.ini"))
    try fm.createDirectory(at: setup.gameDir.appendingPathComponent("backup-1"), withIntermediateDirectories: true)
    try fm.createSymbolicLink(at: setup.gameDir.appendingPathComponent("backup-1/drive-0"), withDestinationURL: outside)

    #expect(throws: SaveSyncError.self) { try setup.backUp(Retention(full: 2, differential: 0)) }
    #expect(try fm.contentsOfDirectory(atPath: setup.gameDir.path).sorted() == ["backup-1", "mapping.yaml"])
}

@Test func pruningNeverFollowsALinkOutOfTheStore() throws {
    let setup = try Store()
    try setup.writeMapping(mappingText(backup: "backup-old", file: "/VNDegen/G/save/file1.rmmzsave", content: "mine"))
    let outside = setup.base.appendingPathComponent("outside")
    try fm.createDirectory(at: outside.appendingPathComponent("drive-0/VNDegen/G/save"), withIntermediateDirectories: true)
    try Data("mine".utf8).write(to: outside.appendingPathComponent("drive-0/VNDegen/G/save/file1.rmmzsave"))
    try Data("keep".utf8).write(to: outside.appendingPathComponent("precious.txt"))
    try fm.createSymbolicLink(at: setup.gameDir.appendingPathComponent("backup-old"), withDestinationURL: outside)
    try write(["file1.rmmzsave": "newer"], to: setup.locations[0])

    let report = try setup.backUp(Retention(full: 1, differential: 0))
    #expect(report.pruned == ["backup-old"])
    #expect(try String(contentsOf: outside.appendingPathComponent("precious.txt"), encoding: .utf8) == "keep")
    #expect(try String(contentsOf: outside.appendingPathComponent("drive-0/VNDegen/G/save/file1.rmmzsave"), encoding: .utf8) == "mine")
    #expect(try setup.store.mapping("G").backups.map(\.name) == [try #require(report.backup)])
}

@Test func aRegistryIsNeverReadOrCopiedFromOutsideTheGameFolder() throws {
    let setup = try Store()
    let reg = "Windows Registry Editor Version 5.00\r\n\r\n[HKEY_CURRENT_USER\\Software\\Other]\r\n\"secret\"=\"1\"\r\n"
    let outside = setup.base.appendingPathComponent("outside")
    try fm.createDirectory(at: outside, withIntermediateDirectories: true)
    try Data(reg.utf8).write(to: outside.appendingPathComponent("registry.reg"))
    try Data(reg.utf8).write(to: setup.store.root.appendingPathComponent("registry.reg"))
    try fm.createSymbolicLink(at: setup.gameDir.appendingPathComponent("backup-1"), withDestinationURL: outside)
    let mapping = try LudusaviMapping(yaml: mappingText(file: "/VNDegen/G/save/file1.rmmzsave", content: "mine", registry: sha1("r")))

    #expect(LudusaviStore.stored(sha1("r"), in: "backup-1", gameDir: setup.gameDir) == nil)
    #expect(LudusaviStore.stored(sha1("r"), in: "..", gameDir: setup.gameDir) == nil)
    #expect(LudusaviStore.latestRegistry(mapping, in: setup.gameDir) == nil)
    #expect(LudusaviStore.unreadableRegistry(mapping, in: setup.gameDir) == nil)
    let held = LudusaviStore.StoredRegistry(hash: sha1("r"), backup: "..", files: ["registry.reg"])
    #expect(LudusaviStore.registryData(held, in: setup.gameDir) == nil)
    #expect(throws: SaveSyncError.self) { try LudusaviStore.registryFile("registry.reg", of: "backup-1", in: setup.gameDir) }
    #expect(throws: SaveSyncError.self) { try LudusaviStore.registryFile("registry.reg", of: "..", in: setup.gameDir) }

    try fm.removeItem(at: setup.gameDir.appendingPathComponent("backup-1"))
    try setup.put(reg, at: "backup-1/registry.reg")
    #expect(LudusaviStore.stored(sha1("r"), in: "backup-1", gameDir: setup.gameDir)?.files == ["registry.reg"])
}

@Test func aDeviceNameThatIsNoFolderNameNeverNamesABackup() throws {
    let setup = try Store()
    for device in ["../../escape", "a/b", ".."] {
        #expect(throws: SaveSyncError.unsupportedPath(device)) {
            try setup.store.backUp(folder: "G", title: "G", game: GameID("G"), locations: setup.locations, retention: nil, device: device,
                                   os: "mac", comment: nil)
        }
    }
    #expect(try fm.contentsOfDirectory(atPath: setup.store.root.path) == ["G"])
    #expect(try fm.contentsOfDirectory(atPath: setup.gameDir.path).isEmpty)
}

@Test func aDanglingLinkOutOfTheFolderIsOutside() throws {
    let base = try TestFolders.make("savesync")
    let directory = base.appendingPathComponent("save")
    try fm.createDirectory(at: directory.appendingPathComponent("sub"), withIntermediateDirectories: true)
    let gone = base.appendingPathComponent("gone/target").path
    try fm.createSymbolicLink(atPath: directory.appendingPathComponent("absolute").path, withDestinationPath: gone)
    try fm.createSymbolicLink(atPath: directory.appendingPathComponent("relative").path, withDestinationPath: "../gone/target")
    try fm.createSymbolicLink(atPath: directory.appendingPathComponent("sub/deep").path, withDestinationPath: "../../gone")
    try fm.createSymbolicLink(atPath: directory.appendingPathComponent("within").path, withDestinationPath: "sub/later")
    try fm.createSymbolicLink(atPath: directory.appendingPathComponent("slash").path, withDestinationPath: "sub/")
    try fm.createSymbolicLink(atPath: directory.appendingPathComponent("loop-a").path, withDestinationPath: "loop-b")
    try fm.createSymbolicLink(atPath: directory.appendingPathComponent("loop-b").path, withDestinationPath: "loop-a")
    try #require(!fm.fileExists(atPath: directory.appendingPathComponent("absolute").path))

    for outside in ["absolute", "absolute/file.sav", "relative", "relative/file.sav", "sub/deep/file.sav", "loop-a", "loop-a/file.sav",
                    "sub/../../gone/file.sav"] {
        let target = directory.appendingPathComponent(outside)
        #expect(throws: SaveSyncError.outsideSaveFolder(target.path), "\(outside)") { try LudusaviStore.requireInside(directory, target) }
    }
    for inside in ["new.sav", "sub/new.sav", "missing/new.sav", "within", "within/new.sav", "slash/new.sav"] {
        #expect(throws: Never.self, "\(inside)") { try LudusaviStore.requireInside(directory, directory.appendingPathComponent(inside)) }
    }
    #expect(LudusaviStore.resolvedComponents(directory.appendingPathComponent("within/new.sav"))?.suffix(4) == ["save", "sub", "later", "new.sav"])
    #expect(LudusaviStore.resolvedComponents(directory.appendingPathComponent("absolute/x"))?.suffix(3) == ["gone", "target", "x"])
    #expect(LudusaviStore.resolvedComponents(directory.appendingPathComponent("loop-a")) == nil)
}

@Test func restoreNeverWritesThroughADanglingLinkOutOfTheSaveFolder() throws {
    let setup = try Store(saves: [:])
    try setup.writeMapping(mappingText())
    try setup.put("one", at: "backup-1/drive-0/home/deck/Game/save/file1.rmmzsave")
    let outside = setup.base.appendingPathComponent("elsewhere/file1.rmmzsave")
    try fm.createDirectory(at: setup.locations[0].directory, withIntermediateDirectories: true)
    try fm.createSymbolicLink(atPath: setup.locations[0].directory.appendingPathComponent("file1.rmmzsave").path, withDestinationPath: outside.path)

    let target = setup.locations[0].directory.appendingPathComponent("file1.rmmzsave")
    #expect(throws: SaveSyncError.outsideSaveFolder(target.path)) { try setup.restore() }
    #expect(!fm.fileExists(atPath: outside.path))
    #expect(!fm.fileExists(atPath: outside.deletingLastPathComponent().path))
    #expect((try? fm.destinationOfSymbolicLink(atPath: target.path)) == outside.path)
}
