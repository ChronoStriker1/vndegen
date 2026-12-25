import VNCore

nonisolated struct AGELayout: FolderLayout {
    let match: FolderMatch

    init?(_ probe: FolderProbe) {
        guard let match = probe.findRoot(marker: "sys4ini.bin", where: { folder, _ in
            probe.contains("data1.alf", in: folder) || probe.contains("age.exe", in: folder)
        }) else { return nil }
        self.match = match
    }
}
