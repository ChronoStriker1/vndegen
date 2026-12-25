import VNCore

nonisolated struct EAGLSLayout: FolderLayout {
    let match: FolderMatch

    init?(_ probe: FolderProbe) {
        guard let match = probe.findRoot(marker: "script/scpack.idx", where: { folder, _ in
            probe.contains("cg/cgpack.idx", in: folder) && probe.contains("script/scpack.pak", in: folder)
        }) else { return nil }
        self.match = match
    }
}
