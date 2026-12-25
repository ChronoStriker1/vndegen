import CIPAC
import CoreGraphics
import FrameHost
import Foundation
import OSLog
import VNCore

nonisolated let ipacLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "ipac")

final class IPACSession: WindowsFrameSession {
    private let saveDirectory: URL

    init(_ launch: GameLaunch, root: URL, saveDirectory: URL) {
        self.saveDirectory = saveDirectory
        super.init(
            launch,
            root: root,
            log: ipacLog,
            logName: "ipac",
            pacingTag: "IPFRAMES",
            frameSize: CGSize(width: 800, height: 600),
            router: WindowsInputRouter(resetsScrollOnRelease: true),
            dropsInputWhilePaused: true,
            runtime: WindowsFrameRuntime(
                setPaused: { vnipac_set_paused($0, $1) },
                problem: { vnipac_problem($0) },
                close: { vnipac_close($0) },
                audio: { vnipac_audio($0, $1, $2) },
                frame: { vnipac_frame($0, $1) },
                frameSerial: { vnipac_frame_serial($0) },
                pixels: { vnipac_pixels($0, $1, $2) },
                key: { vnipac_key($0, $1, $2) },
                mouseButton: { vnipac_mouse_button($0, $1, $2) },
                mouseMove: { vnipac_mouse_move($0, $1, $2) },
                wheel: { vnipac_wheel($0, $1) }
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
                            var config = VNIPACConfig()
                            config.gameDir = rootPath
                            config.saveDir = savePath
                            config.logPath = logPath
                            config.audioRate = Int32(rate)
                            return vnipac_open(&config, problem, count)
                        }
                    }
                }
            }
        }
    }
}
