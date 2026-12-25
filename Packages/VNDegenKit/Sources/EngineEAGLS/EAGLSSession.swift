import CEAGLS
import CoreGraphics
import FrameHost
import Foundation
import OSLog
import VNCore

nonisolated let eaglsLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "eagls")

final class EAGLSSession: WindowsFrameSession {
    private let saveDirectory: URL
    private var wantedText = false

    init(_ launch: GameLaunch, root: URL, saveDirectory: URL) {
        self.saveDirectory = saveDirectory
        super.init(
            launch,
            root: root,
            log: eaglsLog,
            logName: "eagls",
            pacingTag: "EGFRAMES",
            frameSize: CGSize(width: 800, height: 600),
            roundsScroll: true,
            runtime: WindowsFrameRuntime(
                setPaused: { vneagls_set_paused($0, $1) },
                problem: { vneagls_problem($0) },
                close: { vneagls_close($0) },
                audio: { vneagls_audio($0, $1, $2) },
                frame: { vneagls_frame($0, $1) },
                frameSerial: { vneagls_frame_serial($0) },
                pixels: { vneagls_pixels($0, $1, $2) },
                key: { vneagls_key($0, $1, $2) },
                mouseButton: { vneagls_mouse_button($0, $1, $2) },
                mouseMove: { vneagls_mouse_move($0, $1, $2) },
                wheel: { vneagls_wheel($0, $1) }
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
                            var config = VNEAGLSConfig()
                            config.gameDir = rootPath
                            config.saveDir = savePath
                            config.logPath = logPath
                            config.audioRate = Int32(rate)
                            return vneagls_open(&config, problem, count)
                        }
                    }
                }
            }
        }
    }

    override func afterFrame(_ engine: OpaquePointer) {
        let wantsText = vneagls_wants_text(engine)
        if wantsText != wantedText {
            wantedText = wantsText
            askForKeyboard(wantsText)
        }
    }

    private func askForKeyboard(_ wants: Bool) {
        NotificationCenter.default.post(name: .gameWantsKeyboard, object: self, userInfo: ["wants": wants])
    }

    override func type(_ typed: TypedText) {
        guard let engine else { return }
        switch typed {
        case let .text(text): vneagls_text(engine, text)
        case .newline: deliver([.key(0x0d, down: true), .key(0x0d, down: false)])
        case .deleteBackward: deliver([.key(0x08, down: true), .key(0x08, down: false)])
        }
    }

    override func send(_ event: ControllerEvent) {
        if case let .pointer(pointer) = event, pointer.phase == .began, wantedText { askForKeyboard(true) }
        super.send(event)
    }
}
