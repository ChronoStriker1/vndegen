import Foundation
import VNCore

/// Where an NScripter game's files are in the folder the player copied: the folder holding its script, at the top or
/// up to two folders down.
nonisolated struct NScripterLayout: Equatable, Sendable {
    /// The folder holding the script, relative to the game folder, "" for the top.
    var root: String
    /// The file that identified the game, relative to the game folder.
    var evidence: String
    /// A Ponscripter game: its script is `0.utf`, in UTF-8.
    var ponscripter: Bool { evidence.lowercased().hasSuffix(".utf") }

    init?(_ probe: FolderProbe) {
        // Group the listing by folder, with lowercased names, as Windows compares them.
        var folders: [String: Set<String>] = [:]
        for entry in probe.entries {
            let parts = entry.split(separator: "/", omittingEmptySubsequences: false)
            guard parts.count <= 3 else { continue }
            let folder = parts.dropLast().joined(separator: "/")
            folders[folder, default: []].insert(parts.last!.lowercased())
        }
        var best: NScripterLayout?
        // Sorted, because a tie keeps the first found and a Dictionary's order changes per launch.
        for (folder, names) in folders.sorted(by: { $0.key < $1.key }) {
            guard let file = Self.match(names) else { continue }
            let candidate = NScripterLayout(root: folder, evidence: folder.isEmpty ? file : "\(folder)/\(file)")
            if let current = best,
               candidate.root.split(separator: "/").count >= current.root.split(separator: "/").count { continue }
            best = candidate
        }
        guard let best else { return nil }
        self = best
    }

    private init(root: String, evidence: String) {
        self.root = root
        self.evidence = evidence
    }

    /// The script file. An encoded nscript.dat is NScripter's own format. A numbered text
    /// script counts only beside an archive or the engine's settings file, since 0.txt alone could be anything.
    /// Ponscripter's `0.utf` comes first, as the runtime reads it first.
    private static func match(_ names: Set<String>) -> String? {
        let hasArchive = names.contains { $0.hasSuffix(".nsa") || $0.hasSuffix(".ns2") || $0.hasSuffix(".sar") }
        let companion = hasArchive || names.contains("envdata") || names.contains("nscr.exe") || names.contains("nslua.dll")
            || names.contains("nsogg2.dll") || names.contains("nspng.dll")
        for script in ["0.utf", "00.utf", "0.txt", "00.txt"] where names.contains(script) && companion {
            return script
        }
        if names.contains("nscript.dat") { return "nscript.dat" }
        return nil
    }

    /// The game's script folder.
    func url(in folder: URL) -> URL {
        root.isEmpty ? folder : folder.appendingPathComponent(root, isDirectory: true)
    }
}
