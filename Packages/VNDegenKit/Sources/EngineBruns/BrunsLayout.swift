import VNCore

nonisolated struct BrunsLayout: FolderLayout {
    let match: FolderMatch

    init?(_ probe: FolderProbe) {
        guard let match = probe.findRoot(marker: "ams.cfg", where: { folder, _ in
            probe.contains("binary/bruns.exe", in: folder) && probe.contains("scene/brs009000.bso", in: folder)
        }) else { return nil }
        self.match = match
    }
}
