import Foundation
import TestSupport
import Testing
@testable import ArchiveImport

var fm: FileManager { .default }

func scratch(_ prefix: String = "archiveimport") throws -> URL {
    try TestFolders.make(prefix)
}

func items(_ folder: URL) -> [String] {
    ((try? fm.contentsOfDirectory(atPath: folder.path)) ?? []).sorted()
}

func tree(_ folder: URL) -> [String] {
    (fm.enumerator(atPath: folder.path)?.allObjects as? [String] ?? []).sorted()
}

@MainActor
func waitForImport(_ importer: ArchiveImporter) async throws {
    let deadline = ContinuousClock.now + .seconds(30)
    while importer.step == .extracting || importer.step == .opening {
        try #require(ContinuousClock.now < deadline, "import finished in time")
        try await Task.sleep(for: .milliseconds(10))
    }
    await importer.cleanedUp()
}

func run(_ tool: String, _ arguments: [String], in folder: URL? = nil) throws {
    let process = Process()
    process.executableURL = URL(fileURLWithPath: tool)
    process.arguments = arguments
    if let folder { process.currentDirectoryURL = folder }
    process.standardOutput = FileHandle.nullDevice
    try process.run()
    process.waitUntilExit()
    try #require(process.terminationStatus == 0, "\(tool) \(arguments)")
}

func le32(_ value: UInt32) -> Data { withUnsafeBytes(of: value.littleEndian) { Data($0) } }

func minimalPE() -> Data {
    var pe = Data(count: 0x400)
    pe[0] = 0x4d
    pe[1] = 0x5a
    pe.replaceSubrange(0x3c..<0x40, with: le32(0x40))
    pe.replaceSubrange(0x40..<0x44, with: Data("PE\0\0".utf8))
    pe[0x46] = 1
    let section = 0x40 + 24
    pe.replaceSubrange(section..<(section + 8), with: Data(".text\0\0\0".utf8))
    pe.replaceSubrange((section + 16)..<(section + 20), with: le32(0x200))
    pe.replaceSubrange((section + 20)..<(section + 24), with: le32(0x200))
    return pe
}

extension ArchiveImporter.Step {
    var isFinished: Bool { if case .finished = self { true } else { false } }
}
