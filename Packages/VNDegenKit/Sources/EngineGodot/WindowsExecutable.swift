import Foundation

/// The parts of a Windows executable VNDegen reads: its sections and its PE import table, read without the rest of the
/// file.
nonisolated struct WindowsExecutable {
    struct Section {
        var name: String
        /// Where the section's addresses start once loaded, and how many it spans.
        var address: UInt64, size: UInt64
        /// Where its bytes are in the file, and how many.
        var fileOffset: UInt64, fileSize: UInt64
    }

    private let file: FileHandle
    private let pe: UInt64
    private let optionalHeaderSize: UInt64
    let sections: [Section]

    /// Nil when `url` is not a Windows executable.
    init?(_ url: URL) {
        guard let file = try? FileHandle(forReadingFrom: url) else { return nil }
        self.file = file
        guard file.readUInt16(at: 0) == 0x5A4D, let pe = file.readUInt32(at: 0x3C).map(UInt64.init), file.readUInt32(at: pe) == 0x4550,
              let count = file.readUInt16(at: pe + 6), let optionalHeaderSize = file.readUInt16(at: pe + 20) else { return nil }
        self.pe = pe
        self.optionalHeaderSize = UInt64(optionalHeaderSize)
        var sections: [Section] = []
        for index in 0..<UInt64(min(count, 96)) {
            let header = pe + 24 + self.optionalHeaderSize + index * 40
            guard let name = file.read(at: header, count: 8), let virtualSize = file.readUInt32(at: header + 8).map(UInt64.init),
                  let address = file.readUInt32(at: header + 12).map(UInt64.init), let rawSize = file.readUInt32(at: header + 16).map(UInt64.init),
                  let raw = file.readUInt32(at: header + 20).map(UInt64.init) else { return nil }
            // A section's addresses span its virtual size. Godot's "pck" section has a tiny one and a huge raw size.
            sections.append(Section(name: String(decoding: name.prefix { $0 != 0 }, as: UTF8.self), address: address,
                                    size: virtualSize != 0 ? virtualSize : rawSize, fileOffset: raw, fileSize: rawSize))
        }
        self.sections = sections
    }

    /// The bytes the file holds for the section named `name`.
    func contents(of name: String) -> Data? {
        sections.first { $0.name == name }.flatMap { file.read(at: $0.fileOffset, count: Int($0.fileSize)) }
    }

    /// The names of the DLLs the executable imports, lowercased.
    var importedLibraries: [String] {
        guard let magic = file.readUInt16(at: pe + 24) else { return [] }
        // The data directories follow the optional header's fixed part, which is longer in 64-bit executables. The
        // import table is the second directory.
        let directories = pe + 24 + UInt64(magic == 0x20B ? 112 : 96)
        guard directories + 16 <= pe + 24 + optionalHeaderSize, let importTable = file.readUInt32(at: directories + 8),
              importTable != 0, var descriptor = fileOffset(UInt64(importTable)) else { return [] }
        var names: [String] = []
        // Each descriptor is 20 bytes, with the library's name at 12. A zero descriptor ends the table.
        for _ in 0..<512 {
            guard let nameRVA = file.readUInt32(at: descriptor + 12), nameRVA != 0, let name = fileOffset(UInt64(nameRVA)),
                  let bytes = file.read(at: name, count: 256) ?? file.read(at: name, count: 64) else { break }
            names.append(String(decoding: bytes.prefix { $0 != 0 }, as: UTF8.self).lowercased())
            descriptor += 20
        }
        return names
    }

    private func fileOffset(_ address: UInt64) -> UInt64? {
        sections.first { address >= $0.address && address < $0.address + $0.size }.map { $0.fileOffset + address - $0.address }
    }
}
