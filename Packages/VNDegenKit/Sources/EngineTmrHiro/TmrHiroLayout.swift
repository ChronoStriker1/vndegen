import VNCore

nonisolated struct TmrHiroLayout: FolderLayout {
    let match: FolderMatch

    init?(_ probe: FolderProbe) {
        guard let match = probe.findRoot(marker: "srp.pac", maxDepth: 2, where: { folder, _ in
            probe.contains("agrd.pac", in: folder)
        }) else { return nil }
        self.match = match
    }
}
