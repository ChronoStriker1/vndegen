import Foundation
import TestSupport
import Testing
@testable import WebRuntime

@Test func storageKeepsEveryKeyInsideItsDirectory() throws {
    let base = TestFolders.root.appendingPathComponent("vndegen-storage-\(UUID().uuidString)", isDirectory: true)
    defer { try? FileManager.default.removeItem(at: base) }
    let storage = WebStorage(directory: base.appendingPathComponent("localStorage"))
    #expect(try storage.load().isEmpty)

    let keys = ["testgame03_sf", "../../escape", "a/b", "セーブ", "", "with space.and.dots"]
    for (index, key) in keys.enumerated() { try storage.set(key, "value \(index)") }
    try storage.set("testgame03_sf", "%7B%22a%22%3A1%7D")
    let loaded = try storage.load()
    #expect(loaded.count == keys.count)
    #expect(loaded["testgame03_sf"] == "%7B%22a%22%3A1%7D")
    #expect(loaded["../../escape"] == "value 1")
    #expect(loaded["セーブ"] == "value 3")
    #expect(try FileManager.default.contentsOfDirectory(atPath: base.path) == ["localStorage"])

    try storage.remove("a/b")
    try storage.remove("never set")
    #expect(try storage.load()["a/b"] == nil)
    try storage.clear()
    #expect(try storage.load().isEmpty)
}

@Test func storageRequestsDecodeAndReply() throws {
    func decode(_ json: String) throws -> BridgeRequest { try JSONDecoder().decode(BridgeRequest.self, from: Data(json.utf8)) }
    #expect(try decode(#"{"op":"storageLoad"}"#) == .storageLoad)
    #expect(try decode(#"{"op":"storageSet","key":"k","value":"v"}"#) == .storageSet(key: "k", value: "v"))
    #expect(try decode(#"{"op":"storageRemove","key":"k"}"#) == .storageRemove(key: "k"))
    #expect(try decode(#"{"op":"storageClear"}"#) == .storageClear)
    #expect(BridgeReply.value(.dictionary(["k": "v"])).json == #"{"value":{"k":"v"}}"#)
}

@Test func keysThatDifferOnlyInCaseKeepSeparateFiles() throws {
    let base = TestFolders.root.appendingPathComponent("vndegen-storage-\(UUID().uuidString)", isDirectory: true)
    defer { try? FileManager.default.removeItem(at: base) }
    let storage = WebStorage(directory: base)
    try storage.set("Save1", "upper")
    try storage.set("save1", "lower")
    try storage.set("SAVE1", "shout")
    #expect(try storage.load() == ["Save1": "upper", "save1": "lower", "SAVE1": "shout"])
    try storage.remove("save1")
    #expect(try storage.load() == ["Save1": "upper", "SAVE1": "shout"])
    for name in try FileManager.default.contentsOfDirectory(atPath: base.path) {
        #expect(name.replacingOccurrences(of: #"%[0-9A-F]{2}"#, with: "", options: .regularExpression) == name.lowercased()
            .replacingOccurrences(of: #"%[0-9a-f]{2}"#, with: "", options: .regularExpression), "\(name)")
    }
}

@Test func filesNamedTheOldWayMoveToTheirNewNames() throws {
    let fm = FileManager.default
    let base = TestFolders.root.appendingPathComponent("vndegen-storage-\(UUID().uuidString)", isDirectory: true)
    defer { try? fm.removeItem(at: base) }
    try fm.createDirectory(at: base, withIntermediateDirectories: true)
    let storage = WebStorage(directory: base)
    try Data("old".utf8).write(to: base.appendingPathComponent("TestGame01_sf.value"))
    try Data("kept".utf8).write(to: base.appendingPathComponent("lower_only.value"))
    // Restores that brought back a file under its old name beside a current one: the newer file wins.
    try storage.set("Config", "current")
    try Data("stale".utf8).write(to: base.appendingPathComponent("Config.value"))
    try fm.setAttributes([.modificationDate: Date(timeIntervalSinceNow: -3600)], ofItemAtPath: base.appendingPathComponent("Config.value").path)
    try storage.set("Other", "older")
    try fm.setAttributes([.modificationDate: Date(timeIntervalSinceNow: -3600)], ofItemAtPath: base.appendingPathComponent("%4Fther.value").path)
    try Data("restored".utf8).write(to: base.appendingPathComponent("Other.value"))

    #expect(try storage.load() == ["TestGame01_sf": "old", "lower_only": "kept", "Config": "current", "Other": "restored"])
    #expect(try Set(fm.contentsOfDirectory(atPath: base.path)) == ["%54est%47ame01_sf.value", "lower_only.value", "%43onfig.value", "%4Fther.value"])
    #expect(try storage.value(for: "TestGame01_sf") == "old")
    #expect(try storage.value(for: "missing") == nil)
}

@Test func aFileWhoseOldNameIsItsCurrentNameInAnotherCaseIsKept() throws {
    let fm = FileManager.default
    let base = TestFolders.root.appendingPathComponent("vndegen-storage-\(UUID().uuidString)", isDirectory: true)
    defer { try? fm.removeItem(at: base) }
    try fm.createDirectory(at: base, withIntermediateDirectories: true)
    let storage = WebStorage(directory: base)
    #expect(WebStorage.fileName(for: "a/b") == "a%2Fb.value")
    let lower = base.appendingPathComponent("a%2fb.value"), current = base.appendingPathComponent("a%2Fb.value")
    try Data("save".utf8).write(to: lower)
    if !fm.fileExists(atPath: current.path) { try fm.linkItem(at: lower, to: current) }

    #expect(try storage.load() == ["a/b": "save"])
    #expect(try storage.value(for: "a/b") == "save")
    #expect(try fm.contentsOfDirectory(atPath: base.path).contains("a%2Fb.value"))
    #expect(try storage.load() == ["a/b": "save"])
}

@MainActor @Test func pageStorageChangesMemoryOnlyAfterTheDisk() async throws {
    let base = TestFolders.root.appendingPathComponent("vndegen-storage-\(UUID().uuidString)", isDirectory: true)
    defer { try? FileManager.default.removeItem(at: base) }
    let storage = WebStorage(directory: base)
    try storage.set("a", "1")
    try storage.set("b", "2")
    try storage.set("c", "3")
    var failing = false
    let page = try PageHarness { request in
        guard failing else { return storage.handle(request) }
        switch request {
        case .storageRemove, .storageSet: return .failure(BridgeError(code: "EIO", message: "disk full"))
        case .storageClear:
            // Removes one file, then fails, as a clear interrupted part way would.
            try? storage.remove("a")
            return .failure(BridgeError(code: "EIO", message: "disk full"))
        default: return storage.handle(request)
        }
    }
    try await page.load("<html><body></body></html>")
    #expect(try await page.run("return localStorage.length") as? Int == 3)

    failing = true
    let afterRemove = try await page.run("""
        let threw = false;
        try { localStorage.removeItem('b'); } catch (e) { threw = true; }
        return [threw, localStorage.getItem('b')];
        """) as? [Any]
    #expect(afterRemove?.first as? Bool == true && afterRemove?.last as? String == "2")

    let afterClear = try await page.run("""
        let threw = false;
        try { localStorage.clear(); } catch (e) { threw = true; }
        return [threw, localStorage.length, localStorage.getItem('a'), localStorage.getItem('c')];
        """) as? [Any]
    #expect(afterClear?[0] as? Bool == true && afterClear?[1] as? Int == 2)
    #expect(afterClear?[2] is NSNull && afterClear?[3] as? String == "3")
    #expect(try storage.load() == ["b": "2", "c": "3"])

    failing = false
    #expect(try await page.run("localStorage.removeItem('b'); localStorage.clear(); return localStorage.length") as? Int == 0)
    #expect(try storage.load().isEmpty)
}

@Test func storageReportsAFolderItCannotRead() throws {
    let base = TestFolders.root.appendingPathComponent("vndegen-storage-\(UUID().uuidString)", isDirectory: true)
    let directory = base.appendingPathComponent("localStorage")
    defer {
        try? FileManager.default.setAttributes([.posixPermissions: 0o755], ofItemAtPath: directory.path)
        try? FileManager.default.removeItem(at: base)
    }
    let storage = WebStorage(directory: directory)
    try storage.set("save", "kept")
    try FileManager.default.setAttributes([.posixPermissions: 0o000], ofItemAtPath: directory.path)
    #expect(throws: (any Error).self) { try storage.load() }
    #expect(throws: (any Error).self) { try storage.clear() }
}

@Test func storageSkipsAValueFileItCannotDecode() throws {
    let base = TestFolders.root.appendingPathComponent("vndegen-storage-\(UUID().uuidString)", isDirectory: true)
    defer { try? FileManager.default.removeItem(at: base) }
    let storage = WebStorage(directory: base)
    try storage.set("save1", "kept")
    try Data([0x7B, 0x22, 0xE3, 0x81]).write(to: base.appendingPathComponent(WebStorage.fileName(for: "save2")))
    #expect(try storage.load() == ["save1": "kept"])
}

@MainActor @Test func pageWhoseStorageCannotLoadKeepsTheShimAndRefusesStorage() async throws {
    let page = try PageHarness { request in
        request == .storageLoad ? .failure(BridgeError(code: "EIO", message: "unreadable")) : .value(.null)
    }
    try await page.load("<html><body></body></html>")
    let result = try await page.run("""
        let name = null;
        try { localStorage.setItem('k', 'v'); } catch (e) { name = e.name; }
        return [typeof window.__vndegen, name];
        """) as? [Any]
    #expect(result?.first as? String == "object" && result?.last as? String == "SecurityError")
}
