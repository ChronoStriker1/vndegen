import CIkura
import CoreGraphics
import FrameHost
import Foundation
import OSLog
import VNCore

nonisolated let ikuraLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "ikura")

final class IkuraSession: WindowsFrameSession {
    private let saveDirectory: URL

    init(_ launch: GameLaunch, root: URL, saveDirectory: URL) {
        self.saveDirectory = saveDirectory
        super.init(
            launch,
            root: root,
            log: ikuraLog,
            logName: "ikura",
            pacingTag: "IKFRAMES",
            frameSize: CGSize(width: 800, height: 600),
            router: WindowsInputRouter(resetsScrollOnRelease: true),
            dropsInputWhilePaused: true,
            runtime: WindowsFrameRuntime(
                setPaused: { vnikura_set_paused($0, $1) },
                problem: { vnikura_problem($0) },
                close: { vnikura_close($0) },
                audio: { vnikura_audio($0, $1, $2) },
                frame: { vnikura_frame($0, $1) },
                frameSerial: { vnikura_frame_serial($0) },
                pixels: { vnikura_pixels($0, $1, $2) },
                key: { vnikura_key($0, $1, $2) },
                mouseButton: { vnikura_mouse_button($0, $1, $2) },
                mouseMove: { vnikura_mouse_move($0, $1, $2) },
                wheel: { vnikura_wheel($0, $1) }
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
                            var config = VNIkuraConfig()
                            config.gameDir = rootPath
                            config.saveDir = savePath
                            config.logPath = logPath
                            config.audioRate = Int32(rate)
                            return vnikura_open(&config, problem, count)
                        }
                    }
                }
            }
        }
    }
}
