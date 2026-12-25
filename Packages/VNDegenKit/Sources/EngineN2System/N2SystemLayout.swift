import VNCore

nonisolated struct N2SystemLayout: FolderLayout {
    let match: FolderMatch

    init?(_ probe: FolderProbe) {
        guard let match = probe.findRoot(marker: "system.npa", maxDepth: 2, where: { folder, _ in
            probe.contains("nss.npa", in: folder)
        }) else { return nil }
        self.match = match
    }
}
