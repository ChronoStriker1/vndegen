import VNCore

/// Where a NekoSDK game's files are in the folder the player copied: the folder holding `cfg.pak` and `scr.pak`, at the
/// top or up to two folders down. Every NekoSDK game in the library has both, and no other engine VNDegen knows uses them.
nonisolated struct NekoSDKLayout: FolderLayout {
    let match: FolderMatch
    var confidence: DetectionConfidence { .certain }

    init?(_ probe: FolderProbe) {
        guard let match = probe.findRoot(marker: "cfg.pak", maxDepth: 2, where: { folder, _ in
            probe.contains("scr.pak", in: folder)
        }) else { return nil }
        self.match = match
    }
}
