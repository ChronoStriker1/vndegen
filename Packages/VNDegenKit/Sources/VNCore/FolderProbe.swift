import Foundation

/// A read-only listing of a game folder that detection runs against.
public struct FolderProbe: Sendable {
    public let root: URL
    /// Relative paths with forward slashes, in their on-disk case. Directories have no trailing slash.
    public let entries: Set<String>
    private let folded: Set<String>
    private let directories: Set<String>?

    public init(root: URL, entries: Set<String>) {
        self.init(root: root, entries: entries, directories: nil)
    }

    private init(root: URL, entries: Set<String>, directories: Set<String>?) {
        self.root = root
        self.entries = entries
        self.folded = Set(entries.map { $0.lowercased() })
        self.directories = directories
    }

    /// Walks `root` to `maxDepth` levels. Deep enough for `www/js/rpg_core.js` and `game/script.rpy`.
    public init(scanning root: URL, maxDepth: Int = 3) {
        var found = Set<String>(), directories = Set<String>()
        func walk(_ dir: URL, prefix: String, depth: Int) {
            guard depth < maxDepth, let contents = Self.contents(of: dir) else { return }
            for (name, isDirectory) in contents where !name.hasPrefix(".") {
                let rel = prefix.isEmpty ? name : "\(prefix)/\(name)"
                found.insert(rel)
                guard isDirectory else { continue }
                directories.insert(rel)
                walk(dir.appendingPathComponent(name, isDirectory: true), prefix: rel, depth: depth + 1)
            }
        }
        walk(root, prefix: "", depth: 0)
        self.init(root: root, entries: found, directories: directories)
    }

    public func isDirectory(_ path: String) -> Bool {
        if let directories, entries.contains(path) { return directories.contains(path) }
        return Self.isDirectory(root.appendingPathComponent(path))
    }

    public static func contents(of folder: URL) -> [(name: String, isDirectory: Bool)]? {
        let keys: [URLResourceKey] = [.isDirectoryKey, .isSymbolicLinkKey]
        let list = { (url: URL) in try? FileManager.default.contentsOfDirectory(at: url, includingPropertiesForKeys: keys) }
        guard let urls = list(folder) ?? list(folder.resolvingSymlinksInPath()) else { return nil }
        return urls.map { url in
            let values = try? url.resourceValues(forKeys: Set(keys))
            let isDirectory = if let values, values.isSymbolicLink == false, let isDirectory = values.isDirectory {
                isDirectory
            } else {
                Self.isDirectory(url)
            }
            return (url.lastPathComponent, isDirectory)
        }
    }

    private static func isDirectory(_ url: URL) -> Bool {
        var isDirectory: ObjCBool = false
        return FileManager.default.fileExists(atPath: url.path, isDirectory: &isDirectory) && isDirectory.boolValue
    }

    /// Case-insensitive, because Windows games are inconsistent about case.
    public func contains(_ path: String) -> Bool { folded.contains(path.lowercased()) }

    /// Paths whose extension matches, case-insensitively, such as `entries(withExtension: "rpy")`.
    public func entries(withExtension ext: String) -> [String] {
        let suffix = "." + ext.lowercased()
        return entries.filter { $0.lowercased().hasSuffix(suffix) }.sorted()
    }

    /// The size of a file in the folder, from its metadata, so a file not downloaded yet stays that way. Nil when missing.
    public func size(_ path: String) -> Int64? {
        // The exact name first, since a disk that minds case can hold two files whose names differ only in case.
        let actual = entries.contains(path) ? path : entries.first { $0.lowercased() == path.lowercased() } ?? path
        let values = try? FileManager.default.attributesOfItem(atPath: root.appendingPathComponent(actual).path)
        return (values?[.size] as? NSNumber)?.int64Value
    }

    public static func name(_ path: String) -> String {
        path.split(separator: "/").last.map(String.init) ?? path
    }

    public static func parent(_ path: String) -> String {
        guard let slash = path.lastIndex(of: "/") else { return "" }
        return String(path[..<slash])
    }

    /// Reads up to `limit` bytes of a file in the folder.
    public func read(_ path: String, limit: Int = 1 << 20) -> Data? {
        let actual = entries.contains(path) ? path : entries.first { $0.lowercased() == path.lowercased() } ?? path
        guard let handle = try? FileHandle(forReadingFrom: root.appendingPathComponent(actual)) else { return nil }
        defer { try? handle.close() }
        return try? handle.read(upToCount: limit)
    }
}
