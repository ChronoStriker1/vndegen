import VNCore

nonisolated struct IPACLayout: FolderLayout {
    let match: FolderMatch

    init?(_ probe: FolderProbe) {
        guard let match = probe.findRoot(marker: "data/scr.pak", where: { folder, _ in
            probe.contains("data/parts.pak", in: folder)
        }) else { return nil }
        self.match = match
    }
}
