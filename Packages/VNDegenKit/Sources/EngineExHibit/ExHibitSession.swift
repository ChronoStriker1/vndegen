import CEXHIBIT
import CoreGraphics
import FrameHost
import Foundation
import OSLog
import VNCore

nonisolated let exhibitLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "exhibit")

final class ExHibitSession: WindowsFrameSession {
    private let saveDirectory: URL

    init(_ launch: GameLaunch, root: URL, saveDirectory: URL) {
        self.saveDirectory = saveDirectory
        super.init(
            launch,
            root: root,
            log: exhibitLog,
            logName: "exhibit",
            pacingTag: "EXFRAMES",
            frameSize: CGSize(width: 1920, height: 1080),
            runtime: WindowsFrameRuntime(
                setPaused: { vnexhibit_set_paused($0, $1) },
                problem: { vnexhibit_problem($0) },
                close: { vnexhibit_close($0) },
                audio: { vnexhibit_audio($0, $1, $2) },
                frame: { vnexhibit_frame($0, $1) },
                frameSerial: { vnexhibit_frame_serial($0) },
                pixels: { vnexhibit_pixels($0, $1, $2) },
                key: { vnexhibit_key($0, $1, $2) },
                mouseButton: { vnexhibit_mouse_button($0, $1, $2) },
                mouseMove: { vnexhibit_mouse_move($0, $1, $2) },
                wheel: { vnexhibit_wheel($0, $1) }
            )
        )
    }

    override func start() {
        startWindowsRuntime { logURL, rate in
            try? FileManager.default.createDirectory(at: saveDirectory, withIntermediateDirectories: true)
            let cacheURL = launch.dataDirectory
            try? FileManager.default.createDirectory(at: cacheURL, withIntermediateDirectories: true)
            return Self.openWithProblem { problem, count in
                root.path.withCString { rootPath in
                    saveDirectory.path.withCString { savePath in
                        logURL.path.withCString { logPath in
                            cacheURL.path.withCString { cachePath in
                                var config = VNExHibitConfig()
                                config.gameDir = rootPath
                                config.saveDir = savePath
                                config.logPath = logPath
                                config.cacheDir = cachePath
                                config.audioRate = Int32(rate)
                                return vnexhibit_open(&config, problem, count)
                            }
                        }
                    }
                }
            }
        }
    }
}

typealias ExHibitInputRouter = WindowsInputRouter
