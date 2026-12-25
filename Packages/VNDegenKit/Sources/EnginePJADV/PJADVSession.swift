import CPJADV
import CoreGraphics
import FrameHost
import Foundation
import OSLog
import VNCore

nonisolated let pjadvLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "pjadv")

final class PJADVSession: WindowsFrameSession {
    private let saveDirectory: URL

    init(_ launch: GameLaunch, root: URL, saveDirectory: URL) {
        self.saveDirectory = saveDirectory
        super.init(
            launch,
            root: root,
            log: pjadvLog,
            logName: "pjadv",
            pacingTag: "PJFRAMES",
            frameSize: CGSize(width: 1920, height: 1080),
            runtime: WindowsFrameRuntime(
                setPaused: { vnpjadv_set_paused($0, $1) },
                problem: { vnpjadv_problem($0) },
                close: { vnpjadv_close($0) },
                audio: { vnpjadv_audio($0, $1, $2) },
                frame: { vnpjadv_frame($0, $1) },
                frameSerial: { vnpjadv_frame_serial($0) },
                pixels: { vnpjadv_pixels($0, $1, $2) },
                key: { vnpjadv_key($0, $1, $2) },
                mouseButton: { vnpjadv_mouse_button($0, $1, $2) },
                mouseMove: { vnpjadv_mouse_move($0, $1, $2) },
                wheel: { vnpjadv_wheel($0, $1) }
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
                            var config = VNPJADVConfig()
                            config.gameDir = rootPath
                            config.saveDir = savePath
                            config.logPath = logPath
                            config.audioRate = Int32(rate)
                            config.language = PJADVLanguage.choose().rawValue
                            config.seed = UInt32.random(in: 1...UInt32.max)
                            return vnpjadv_open(&config, problem, count)
                        }
                    }
                }
            }
        }
    }
}

typealias PJADVInputRouter = WindowsInputRouter

nonisolated extension WindowsInputRouter {
    mutating func scroll(notches: Double) -> [WindowsInput] { wheel(notches) }
}
