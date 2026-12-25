import VNCore

nonisolated struct IkuraLayout: FolderLayout {
    let match: FolderMatch

    init?(_ probe: FolderProbe) {
        guard let match = probe.findRoot(marker: "snr", maxDepth: 2, where: { folder, _ in
            probe.contains("grp", in: folder)
        }) else { return nil }
        self.match = match
    }
}
