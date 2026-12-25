import CBSX
import CoreGraphics
import FrameHost
import Foundation
import OSLog
import VNCore

nonisolated let bsxLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "bsx")

final class BSXSession: WindowsFrameSession {
    private let saveDirectory: URL

    init(_ launch: GameLaunch, root: URL, saveDirectory: URL) {
        self.saveDirectory = saveDirectory
        super.init(
            launch,
            root: root,
            log: bsxLog,
            logName: "bsx",
            pacingTag: "BXFRAMES",
            frameSize: CGSize(width: 800, height: 600),
            router: WindowsInputRouter(navigationKeys: .pageOnly),
            runtime: WindowsFrameRuntime(
                setPaused: { vnbsx_set_paused($0, $1) },
                problem: { vnbsx_problem($0) },
                close: { vnbsx_close($0) },
                audio: { vnbsx_audio($0, $1, $2) },
                frame: { vnbsx_frame($0, $1) },
                frameSerial: { vnbsx_frame_serial($0) },
                pixels: { vnbsx_pixels($0, $1, $2) },
                key: { vnbsx_key($0, $1, $2) },
                mouseButton: { vnbsx_mouse_button($0, $1, $2) },
                mouseMove: { vnbsx_mouse_move($0, $1, $2) },
                wheel: { vnbsx_wheel($0, $1) }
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
                            var config = VNBSXConfig()
                            config.gameDir = rootPath
                            config.saveDir = savePath
                            config.logPath = logPath
                            config.audioRate = Int32(rate)
                            return vnbsx_open(&config, problem, count)
                        }
                    }
                }
            }
        }
    }
}
