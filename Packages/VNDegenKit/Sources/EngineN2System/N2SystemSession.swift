import CN2System
import CoreGraphics
import FrameHost
import Foundation
import OSLog
import VNCore

nonisolated let n2systemLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "n2system")

final class N2SystemSession: WindowsFrameSession {
    private let saveDirectory: URL

    init(_ launch: GameLaunch, root: URL, saveDirectory: URL) {
        self.saveDirectory = saveDirectory
        super.init(
            launch,
            root: root,
            log: n2systemLog,
            logName: "n2system",
            pacingTag: "N2FRAMES",
            frameSize: CGSize(width: 800, height: 600),
            runtime: WindowsFrameRuntime(
                setPaused: { vnn2_set_paused($0, $1) },
                problem: { vnn2_problem($0) },
                close: { vnn2_close($0) },
                audio: { vnn2_audio($0, $1, $2) },
                frame: { vnn2_frame($0, $1) },
                frameSerial: { vnn2_frame_serial($0) },
                pixels: { vnn2_pixels($0, $1, $2) },
                key: { vnn2_key($0, $1, $2) },
                mouseButton: { vnn2_mouse_button($0, $1, $2) },
                mouseMove: { vnn2_mouse_move($0, $1, $2) },
                wheel: { vnn2_wheel($0, $1) }
            )
        )
    }

    override func start() {
        startWindowsRuntime { logURL, rate in
            Self.openWithProblem { problem, count in
                root.path.withCString { rootPath in
                    saveDirectory.path.withCString { savePath in
                        logURL.path.withCString { logPath in
                            var config = VNN2Config()
                            config.gameDir = rootPath
                            config.saveDir = savePath
                            config.logPath = logPath
                            config.audioRate = Int32(rate)
                            return vnn2_open(&config, problem, count)
                        }
                    }
                }
            }
        }
    }
}

typealias N2SystemInputRouter = WindowsInputRouter
