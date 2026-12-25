import Foundation
@testable import VNCore

public extension FolderProbe {
    init(_ entries: [String]) {
        self.init(root: URL(fileURLWithPath: "/game"), entries: Set(entries))
    }
}

public final class TempGameFolder: Sendable {
    public let root: URL

    public init(_ files: [String: Data], prefix: String = "game") throws {
        root = try TestFolders.folder(files, prefix: prefix)
    }

    deinit { try? FileManager.default.removeItem(at: root) }

    public var probe: FolderProbe { FolderProbe(scanning: root) }
}

public struct LibraryScratch: Sendable {
    public let base: URL
    public var paths: LibraryPaths { LibraryPaths(gamesRoot: base.appendingPathComponent("Games"), support: base.appendingPathComponent("Support")) }
    public var game: URL { paths.gamesRoot.appendingPathComponent("Game", isDirectory: true) }
    public let id = GameID("Game")

    public init() {
        base = TestFolders.root.appendingPathComponent(UUID().uuidString, isDirectory: true)
    }

    public func write(_ path: String, size: UInt64 = 1, in folder: URL? = nil) throws {
        let url = (folder ?? game).appendingPathComponent(path)
        try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
        FileManager.default.createFile(atPath: url.path, contents: nil)
        let handle = try FileHandle(forWritingTo: url)
        defer { try? handle.close() }
        try handle.truncate(atOffset: size)
    }

    public func exists(_ path: String) -> Bool {
        FileManager.default.fileExists(atPath: game.appendingPathComponent(path).path)
    }

    @MainActor public func library(_ plugin: any EnginePlugin) async -> LibraryStore {
        let library = LibraryStore(paths: paths, engines: [plugin])
        library.deletesToTrash = false
        await library.refresh()
        return library
    }
}

public enum TestBMP {
    public static func make(width: Int, height: Int, bgr: (Int, Int) -> [UInt8]) -> Data {
        let row = (width * 3 + 3) & ~3
        var d = Data("BM".utf8)
        func put(_ v: UInt32) { d.append(contentsOf: withUnsafeBytes(of: v.littleEndian, Array.init)) }
        put(UInt32(54 + row * height)); put(0); put(54)
        put(40); put(UInt32(width)); put(UInt32(height))
        d.append(contentsOf: [1, 0, 24, 0])
        put(0); put(UInt32(row * height)); put(0); put(0); put(0); put(0)
        let pad = Data(repeating: 0, count: row - width * 3)
        for y in (0..<height).reversed() {
            var line = Data()
            for x in 0..<width { line.append(contentsOf: bgr(x, y)) }
            line.append(pad)
            d.append(line)
        }
        return d
    }

    public static func solid(width: Int, height: Int, bgr: [UInt8]) -> Data {
        let row = (width * 3 + 3) & ~3
        var d = Data("BM".utf8)
        func put(_ v: UInt32) { d.append(contentsOf: withUnsafeBytes(of: v.littleEndian, Array.init)) }
        put(UInt32(54 + row * height)); put(0); put(54)
        put(40); put(UInt32(width)); put(UInt32(height))
        d.append(contentsOf: [1, 0, 24, 0])
        put(0); put(UInt32(row * height)); put(0); put(0); put(0); put(0)
        let line = Data((0..<width).flatMap { _ in bgr }) + Data(repeating: 0, count: row - width * 3)
        for _ in 0..<height { d.append(line) }
        return d
    }

    public static func solid(width: Int, height: Int, rgb: (UInt8, UInt8, UInt8)) -> Data {
        solid(width: width, height: height, bgr: [rgb.2, rgb.1, rgb.0])
    }
}
