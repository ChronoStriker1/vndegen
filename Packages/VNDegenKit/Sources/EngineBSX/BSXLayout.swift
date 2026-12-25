import VNCore

nonisolated struct BSXLayout: FolderLayout {
    let match: FolderMatch

    init?(_ probe: FolderProbe) {
        guard let match = probe.findRoot(marker: "bsxx.dat", where: { folder, _ in
            guard probe.contains("bsxx.cfg", in: folder) else { return false }
            let prefix = folder.isEmpty ? "" : folder.lowercased() + "/"
            return probe.entries.contains {
                let lowered = $0.lowercased()
                guard lowered.hasPrefix(prefix) else { return false }
                let name = lowered.dropFirst(prefix.count)
                return name.hasPrefix("graphics") && name.hasSuffix(".bsa") && !name.contains("/")
            }
        }) else { return nil }
        self.match = match
    }
}
