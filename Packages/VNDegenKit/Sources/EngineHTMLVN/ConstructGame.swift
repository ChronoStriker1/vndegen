import Foundation
import VNCore
import WebRuntime

nonisolated struct ConstructGame: Equatable, Sendable {
    let root: String
    let webRoot: String

    static let runtimeFile = "scripts/c3runtime.js"
    static let webRoots = ["www", "", "package.nw"]
    private static let rootMarkers: Set<String> = ["www", "index.html", "data.json"]

    var evidence: String {
        [root, webRoot, Self.runtimeFile].filter { !$0.isEmpty }.joined(separator: "/")
    }
}

nonisolated extension ConstructGame {
    init?(_ probe: FolderProbe) {
        guard let found = findHTMLVNRoot(
            in: probe,
            markers: Self.rootMarkers,
            webRoots: Self.webRoots,
            required: ["/index.html", "/data.json", "/" + Self.runtimeFile]
        ) else { return nil }
        self.init(root: found.root, webRoot: found.webRoot)
    }

    init?(folder: URL) {
        self.init(FolderProbe(scanning: folder))
    }

    func folder(in copied: URL) -> URL {
        root.isEmpty ? copied : copied.appendingPathComponent(root, isDirectory: true)
    }
}

nonisolated func findHTMLVNRoot(
    in probe: FolderProbe,
    markers: Set<String>,
    webRoots: [String],
    required: [String]
) -> (root: String, webRoot: String, web: GameFolder)? {
    let candidates = Set(probe.entries.compactMap { entry -> String? in
        let parts = entry.split(separator: "/")
        guard parts.count <= 3, markers.contains(parts.last!.lowercased()) else { return nil }
        return parts.dropLast().joined(separator: "/")
    }).union([""])
    let roots = candidates.sorted { ($0.split(separator: "/").count, $0) < ($1.split(separator: "/").count, $1) }
    for root in roots {
        let folder = root.isEmpty ? probe.root : probe.root.appendingPathComponent(root, isDirectory: true)
        for webRoot in webRoots {
            let web = GameFolder(root: folder, webRoot: webRoot)
            guard required.allSatisfy({ web.read(servedPath: $0, limit: 1) != nil }) else { continue }
            return (root, webRoot, web)
        }
    }
    return nil
}
