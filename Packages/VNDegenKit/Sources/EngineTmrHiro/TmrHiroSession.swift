import CTmrHiro
import CoreGraphics
import FrameHost
import Foundation
import OSLog
import VNCore

nonisolated let tmrhiroLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "tmrhiro")

final class TmrHiroSession: WindowsFrameSession {
    init(_ launch: GameLaunch, root: URL) {
        super.init(
            launch,
            root: root,
            log: tmrhiroLog,
            logName: "tmrhiro",
            pacingTag: "THFRAMES",
            frameSize: CGSize(width: 1280, height: 720),
            runtime: WindowsFrameRuntime(
                setPaused: { vnth_set_paused($0, $1) },
                problem: { vnth_problem($0) },
                close: { vnth_close($0) },
                audio: { vnth_audio($0, $1, $2) },
                frame: { vnth_frame($0, $1) },
                frameSerial: { vnth_frame_serial($0) },
                pixels: { vnth_pixels($0, $1, $2) },
                key: { vnth_key($0, $1, $2) },
                mouseButton: { vnth_mouse_button($0, $1, $2) },
                mouseMove: { vnth_mouse_move($0, $1, $2) },
                wheel: { vnth_wheel($0, $1) }
            )
        )
    }

    override func start() {
        startWindowsRuntime { logURL, rate in
            let saveURL = FileCase.resolve("save", in: root)
            return Self.openWithProblem { problem, count in
                root.path.withCString { rootPath in
                    saveURL.path.withCString { savePath in
                        logURL.path.withCString { logPath in
                            var config = VNTHConfig()
                            config.gameDir = rootPath
                            config.saveDir = savePath
                            config.logPath = logPath
                            config.audioRate = Int32(rate)
                            return vnth_open(&config, problem, count)
                        }
                    }
                }
            }
        }
    }
}

typealias TmrHiroInputRouter = WindowsInputRouter

nonisolated extension WindowsInputRouter {
    mutating func scroll(notches: Double) -> [WindowsInput] { wheel(notches) }
}
