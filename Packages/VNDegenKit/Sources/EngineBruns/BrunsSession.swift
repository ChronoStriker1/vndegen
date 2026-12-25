import CBRUNS
import CoreGraphics
import FrameHost
import Foundation
import OSLog
import VNCore

nonisolated let brunsLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "bruns")

final class BrunsSession: WindowsFrameSession {
    private let saveDirectory: URL
    private var dialogOpen = false

    init(_ launch: GameLaunch, root: URL, saveDirectory: URL) {
        self.saveDirectory = saveDirectory
        super.init(
            launch,
            root: root,
            log: brunsLog,
            logName: "bruns",
            pacingTag: "BRFRAMES",
            frameSize: CGSize(width: 1280, height: 720),
            roundsScroll: true,
            runtime: WindowsFrameRuntime(
                setPaused: { vnbruns_set_paused($0, $1) },
                problem: { vnbruns_problem($0) },
                close: { vnbruns_close($0) },
                audio: { vnbruns_audio($0, $1, $2) },
                frame: { vnbruns_frame($0, $1) },
                frameSerial: { vnbruns_frame_serial($0) },
                pixels: { vnbruns_pixels($0, $1, $2) },
                key: { vnbruns_key($0, $1, $2) },
                mouseButton: { vnbruns_mouse_button($0, $1, $2) },
                mouseMove: { vnbruns_mouse_move($0, $1, $2) },
                wheel: { vnbruns_wheel($0, $1) }
            )
        )
    }

    override func start() {
        startWindowsRuntime(open: { logURL, rate in
            try? FileManager.default.createDirectory(at: saveDirectory, withIntermediateDirectories: true)
            return Self.openWithProblem { problem, count in
                root.path.withCString { rootPath in
                    saveDirectory.path.withCString { savePath in
                        logURL.path.withCString { logPath in
                            var config = VNBrunsConfig()
                            config.gameDir = rootPath
                            config.saveDir = savePath
                            config.logPath = logPath
                            config.audioRate = Int32(rate)
                            config.startTime = Int64(Date().timeIntervalSince1970)
                            return vnbruns_open(&config, problem, count)
                        }
                    }
                }
            }
        }, beforeRun: { started in
            vnbruns_enable_dialogs(started, true)
        })
    }

    override func afterFrame(_ engine: OpaquePointer) {
        if !dialogOpen { showDialog(engine) }
    }

    private func showDialog(_ engine: OpaquePointer) {
        var title: UnsafePointer<CChar>?, text: UnsafePointer<CChar>?
        var maxBytes: Int32 = 0
        let kind = Int(vnbruns_dialog(engine, &title, &text, &maxBytes))
        guard kind != VNBRUNS_DIALOG_NONE else { return }
        let heading = title.map { String(cString: $0) } ?? "", body = text.map { String(cString: $0) } ?? ""
        dialogOpen = true
        deliver(router.releaseAll())
        let answer: (Bool, String?) -> Void = { [weak self] accepted, typed in
            guard let self else { return }
            dialogOpen = false
            if let engine = self.engine { vnbruns_dialog_answer(engine, accepted, typed) }
        }
        if kind == VNBRUNS_DIALOG_LICENCE {
            askToAcceptLicence(title: heading, file: URL(fileURLWithPath: body), over: view) { answer($0, nil) }
        } else {
            askForText(title: heading, message: "", current: body, cancelTitle: "キャンセル", over: view) { answer($0 != nil, $0) }
        }
    }
}
