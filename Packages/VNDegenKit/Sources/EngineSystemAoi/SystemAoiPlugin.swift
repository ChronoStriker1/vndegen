import Foundation
import VNCore

extension EngineID {
    nonisolated public static let systemAoi = EngineID("systemaoi")
}

nonisolated public struct SystemAoiPlugin: EnginePlugin {
    public init() {}

    public var descriptor: EngineDescriptor {
        EngineDescriptor(id: .systemAoi, displayName: "SystemAoi", shortName: "SystemAoi", platforms: [.macOS, .iOS])
    }

    public func detect(_ probe: FolderProbe) -> EngineMatch? {
        guard let layout = SystemAoiLayout(probe) else { return nil }
        return EngineMatch(engine: descriptor.id, confidence: .certain, evidence: layout.evidence)
    }

    @MainActor public func makeSession(_ launch: GameLaunch) throws -> any EngineSession {
        guard let layout = SystemAoiLayout(FolderProbe(scanning: launch.folder)) else { throw SystemAoiError.notSystemAoi }
        return SystemAoiSession(launch, root: layout.url(in: launch.folder))
    }

    public func saveLocations(folder: URL, dataDirectory: URL) -> [SaveLocation] {
        guard let layout = SystemAoiLayout(FolderProbe(scanning: folder)) else { return [] }
        let directory = FileCase.resolve("Bunny3.sav", in: layout.url(in: folder))
        return [SaveLocation(directory: directory) { path in Self.saveRelativePath(path) }]
    }

    nonisolated static func saveRelativePath(_ path: String) -> String? {
        let parts = path.replacingOccurrences(of: "\\", with: "/").split(separator: "/").map(String.init)
        guard let at = parts.lastIndex(where: { $0.lowercased() == "bunny3.sav" }), at + 1 < parts.count else { return nil }
        return SaveLocation.insideFolder(parts[(at + 1)...].joined(separator: "/"))
    }

    public var defaultControls: ControlLayout { .visualNovel }

    public var defaultControlChanges: [ControlInput: ControlAction] {
        [.x: .key(KeyboardKey(key: "Control", code: "ControlLeft", keyCode: 17))]
    }
}

nonisolated public enum SystemAoiError: Error, LocalizedError {
    case notSystemAoi

    public var errorDescription: String? {
        switch self {
        case .notSystemAoi: "No SystemAoi game was found in this folder."
        }
    }
}
