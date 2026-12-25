import Foundation

nonisolated struct PEOverlay {
    struct Section {
        let name: [UInt8]
        let rawOffset: UInt64
        let rawSize: UInt64
    }

    let size: UInt64
    let start: UInt64
    let sections: [Section]
    private let handle: FileHandle

    static func read<T>(_ url: URL, _ body: (PEOverlay) -> T?) -> T? {
        guard let handle = try? FileHandle(forReadingFrom: url) else { return nil }
        defer { try? handle.close() }
        return PEOverlay(handle).flatMap(body)
    }

    init?(_ handle: FileHandle) {
        guard let size = try? handle.seekToEnd(), let dos = Self.bytes(handle, at: 0, count: 64), dos[0] == 0x4d, dos[1] == 0x5a,
              let header = Self.bytes(handle, at: UInt64(dos.u32(0x3c)), count: 24), header.starts(with: Array("PE\0\0".utf8))
        else { return nil }
        let count = Int(header.u16(6))
        guard count <= 96,
              let table = Self.bytes(handle, at: UInt64(dos.u32(0x3c)) + 24 + UInt64(header.u16(20)), count: count * 40) else { return nil }
        self.handle = handle
        self.size = size
        let parsed = (0..<count).map { index -> Section in
            let base = index * 40
            return Section(name: Array(table[base..<(base + 8)]),
                           rawOffset: UInt64(table.u32(base + 20)),
                           rawSize: UInt64(table.u32(base + 16)))
        }
        sections = parsed
        start = parsed.map { $0.rawOffset + $0.rawSize }.max() ?? 0
    }

    func bytes(at offset: UInt64, count: Int) -> [UInt8]? { Self.bytes(handle, at: offset, count: count) }

    private static func bytes(_ handle: FileHandle, at offset: UInt64, count: Int) -> [UInt8]? {
        guard (try? handle.seek(toOffset: offset)) != nil, let data = try? handle.read(upToCount: count), data.count == count else { return nil }
        return [UInt8](data)
    }
}
