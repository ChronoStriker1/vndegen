import VNCore

nonisolated struct ANIMLayout: FolderLayout {
    let match: FolderMatch
    let base: String

    init?(_ probe: FolderProbe) {
        guard let match = probe.findRoot(suffix: "_sce.dat", where: { folder, _, base in
            let stem = base.lowercased()
            return probe.contains("\(stem)_define.dat", in: folder)
                && probe.contains("\(stem)_system.dat", in: folder)
                && probe.contains("cg/psbpack.dat", in: folder)
        }) else { return nil }
        self.match = match
        self.base = String(FolderProbe.name(match.evidence).dropLast(8))
    }
}
