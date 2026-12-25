import VNCore

nonisolated struct ExHibitLayout: FolderLayout {
    let match: FolderMatch

    init?(_ probe: FolderProbe) {
        guard let match = probe.findRoot(marker: "exhibit.ini", where: { folder, _ in
            probe.contains("resident.dll", in: folder) && probe.contains("rld/start.rld", in: folder)
        }) else { return nil }
        self.match = match
    }
}
