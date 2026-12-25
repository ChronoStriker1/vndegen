import CYuRIS
import CoreGraphics
import FrameHost
import Foundation
import OSLog
import VNCore

nonisolated let yurisLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "yuris")

final class YuRISSession: WindowsFrameSession {
    init(_ launch: GameLaunch, root: URL) {
        super.init(
            launch,
            root: root,
            log: yurisLog,
            logName: "yuris",
            pacingTag: "YRFRAMES",
            frameSize: CGSize(width: 1280, height: 720),
            router: WindowsInputRouter(navigationKeys: .full),
            runtime: WindowsFrameRuntime(
                setPaused: { vny_set_paused($0, $1) },
                problem: { vny_problem($0) },
                close: { vny_close($0) },
                audio: { vny_audio($0, $1, $2) },
                frame: { vny_frame($0, $1) },
                frameSerial: { vny_frame_serial($0) },
                pixels: { vny_pixels($0, $1, $2) },
                key: { vny_key($0, $1, $2) },
                mouseButton: { vny_mouse_button($0, $1, $2) },
                mouseMove: { vny_mouse_move($0, $1, $2) },
                wheel: { vny_wheel($0, $1) }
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
                            var config = VNYConfig()
                            config.gameDir = rootPath
                            config.saveDir = savePath
                            config.logPath = logPath
                            config.audioRate = Int32(rate)
                            return vny_open(&config, problem, count)
                        }
                    }
                }
            }
        }
    }
}
