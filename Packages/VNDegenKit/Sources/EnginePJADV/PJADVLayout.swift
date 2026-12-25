import Foundation
import VNCore

nonisolated struct PJADVLayout: FolderLayout {
    let match: FolderMatch

    init?(_ probe: FolderProbe) {
        guard let match = probe.findRoot(marker: "archive.dat", where: { _, entry in
            guard let head = probe.read(entry, limit: 1 << 16) else { return false }
            return Self.isScenarioArchive(head)
        }) else { return nil }
        self.match = match
    }

    static func isScenarioArchive(_ head: Data) -> Bool {
        let bytes = [UInt8](head)
        guard bytes.count >= 16, bytes.starts(with: Array("GAMEDAT PAC".utf8)) else { return false }
        let nameLength = bytes[11] == UInt8(ascii: "K") ? 16 : bytes[11] == UInt8(ascii: "2") ? 32 : 0
        let count = Int(bytes[12]) | Int(bytes[13]) << 8 | Int(bytes[14]) << 16 | Int(bytes[15]) << 24
        guard nameLength > 0, count > 0, count < 4096 else { return false }
        var names = Set<String>()
        for i in 0..<count {
            let start = 16 + i * nameLength
            guard start + nameLength <= bytes.count else { break }
            let raw = bytes[start..<start + nameLength].prefix { $0 != 0 }
            names.insert(String(decoding: raw, as: UTF8.self).lowercased())
        }
        return names.contains("scenario.dat") && names.contains("textdata.bin")
    }
}
