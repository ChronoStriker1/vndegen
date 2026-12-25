import CAGE
import CoreGraphics
import FrameHost
import Foundation
import OSLog
import VNCore

nonisolated let ageLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "age")

final class AGESession: WindowsFrameSession {
    private let saveDirectory: URL

    init(_ launch: GameLaunch, root: URL, saveDirectory: URL) {
        self.saveDirectory = saveDirectory
        super.init(
            launch,
            root: root,
            log: ageLog,
            logName: "age",
            pacingTag: "AGFRAMES",
            frameSize: CGSize(width: 1024, height: 576),
            router: WindowsInputRouter(navigationKeys: .full),
            runtime: WindowsFrameRuntime(
                setPaused: { vnage_set_paused($0, $1) },
                problem: { vnage_problem($0) },
                close: { vnage_close($0) },
                audio: { vnage_audio($0, $1, $2) },
                frame: { vnage_frame($0, $1) },
                frameSerial: { vnage_frame_serial($0) },
                pixels: { vnage_pixels($0, $1, $2) },
                key: { vnage_key($0, $1, $2) },
                mouseButton: { vnage_mouse_button($0, $1, $2) },
                mouseMove: { vnage_mouse_move($0, $1, $2) },
                wheel: { vnage_wheel($0, $1) }
            )
        )
    }

    override func start() {
        startWindowsRuntime { logURL, rate in
            try? FileManager.default.createDirectory(at: saveDirectory, withIntermediateDirectories: true)
            return Self.openWithProblem { problem, count in
                root.path.withCString { rootPath in
                    saveDirectory.path.withCString { savePath in
                        logURL.path.withCString { logPath in
                            var config = VNAgeConfig()
                            config.gameDir = rootPath
                            config.saveDir = savePath
                            config.logPath = logPath
                            config.audioRate = Int32(rate)
                            return vnage_open(&config, problem, count)
                        }
                    }
                }
            }
        }
    }
}
