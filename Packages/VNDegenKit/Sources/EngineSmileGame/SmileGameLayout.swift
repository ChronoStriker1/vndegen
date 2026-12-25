import Foundation
import VNCore

nonisolated struct SmileGameLayout: FolderLayout {
    static let package = "data.sgbpack"
    static let player = "sgb_rpgplayer.exe"
    static let magic = Data("YUKARPKG".utf8)

    let match: FolderMatch

    init?(_ probe: FolderProbe) {
        guard let match = probe.findRoot(marker: Self.package, maxDepth: 2, where: { folder, entry in
            probe.contains(Self.player, in: folder) && probe.read(entry, limit: Self.magic.count) == Self.magic
        }) else { return nil }
        self.match = match
    }

    static func saveDirectory(in root: URL) -> URL {
        FileCase.resolve("savedata", in: root)
    }
}
