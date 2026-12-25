import Foundation
import Synchronization

/// Where tests make their fixture folders. Each test process gets one folder inside the system's temporary folder and
/// deletes it as it exits, so a test run leaves nothing behind there, even where a test doesn't remove what it made.
public enum TestFolders {
    public static let root: URL = makeRoot()

    public static var caseSensitiveRoot: URL {
        ProcessInfo.processInfo.environment["VNDEGEN_TEST_DIR"].map { URL(fileURLWithPath: $0, isDirectory: true) } ?? root
    }

    public static func make(_ prefix: String = "test", in parent: URL = root) throws -> URL {
        let folder = parent.appendingPathComponent("\(prefix)-\(UUID().uuidString)", isDirectory: true)
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        return folder
    }

    public static func folder(_ files: [String: Data], prefix: String = "game", in parent: URL = root) throws -> URL {
        let root = try make(prefix, in: parent)
        for (path, data) in files {
            let file = root.appendingPathComponent(path)
            try FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
            try data.write(to: file)
        }
        return root
    }

    public static func folder(text files: [String: String], prefix: String = "game", in parent: URL = root) throws -> URL {
        try folder(files.mapValues { Data($0.utf8) }, prefix: prefix, in: parent)
    }

    /// Removes `folder` as the process exits if it is empty then, for a folder the code under test makes outside `root`,
    /// such as one an app run shares. Anything the folder still holds then stays, with the folder.
    public static func removeAtExitIfEmpty(_ folder: URL) {
        _ = root
        foldersToRemoveIfEmpty.withLock { $0.insert(folder.path) }
    }

    public static func defaults(_ prefix: String = "defaults") -> UserDefaults {
        let folder = root.appending(path: "\(prefix)-\(UUID().uuidString)", directoryHint: .isDirectory)
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        return UserDefaults(suiteName: folder.appending(path: "defaults").path)!
    }

    private static let foldersToRemoveIfEmpty = Mutex<Set<String>>([])

    private static func makeRoot() -> URL {
        let root = FileManager.default.temporaryDirectory.appending(path: "vndegen-tests-\(UUID().uuidString)", directoryHint: .isDirectory)
        try? FileManager.default.createDirectory(at: root, withIntermediateDirectories: true)
        atexit {
            try? FileManager.default.removeItem(at: TestFolders.root)
            for path in TestFolders.foldersToRemoveIfEmpty.withLock({ $0 }) { rmdir(path) }
        }
        return root
    }
}
