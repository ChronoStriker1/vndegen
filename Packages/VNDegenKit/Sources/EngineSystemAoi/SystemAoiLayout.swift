import Foundation
import VNCore

nonisolated struct SystemAoiLayout: FolderLayout {
    let match: FolderMatch

    init?(_ probe: FolderProbe) {
        guard let match = probe.findRoot(marker: "box.vfs", where: { _, entry in
            guard let head = probe.read(entry, limit: 1 << 16) else { return false }
            return Self.isScriptArchive(head)
        }) else { return nil }
        self.match = match
    }

    static func isScriptArchive(_ head: Data) -> Bool {
        let bytes = [UInt8](head)
        func u16(_ at: Int) -> Int { Int(bytes[at]) | Int(bytes[at + 1]) << 8 }
        func u32(_ at: Int) -> Int { u16(at) | u16(at + 2) << 16 }
        guard bytes.count >= 16, bytes[0] == UInt8(ascii: "V"), bytes[1] == UInt8(ascii: "F"), u16(2) >= 0x200 else {
            return false
        }
        let count = u16(4), entrySize = u16(6)
        guard count > 0, entrySize >= 0x17 else { return false }
        let table = 16 + count * entrySize
        guard table + 4 <= bytes.count else { return false }
        let chars = u32(table)
        guard table + 4 + chars * 2 <= bytes.count else { return false }
        var units: [UInt16] = []
        for i in 0..<chars { units.append(UInt16(u16(table + 4 + i * 2))) }
        let names = Set(String(decoding: units, as: UTF16.self).split(separator: "\0").map { $0.lowercased() })
        return names.contains("init.box") && names.contains("pro.box")
    }
}
