import CSystemAoi
import CoreGraphics
import FrameHost
import Foundation
import OSLog
import VNCore

nonisolated let systemAoiLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "systemaoi")

final class SystemAoiSession: WindowsFrameSession {
    nonisolated static let skipKey: Int32 = 0x11

    init(_ launch: GameLaunch, root: URL) {
        super.init(
            launch,
            root: root,
            log: systemAoiLog,
            logName: "systemaoi",
            pacingTag: "SAFRAMES",
            frameSize: CGSize(width: 1280, height: 720),
            roundsScroll: true,
            runtime: WindowsFrameRuntime(
                setPaused: { vnsystemaoi_set_paused($0, $1) },
                close: { vnsystemaoi_close($0) },
                audio: { vnsystemaoi_audio($0, $1, $2) },
                frame: { vnsystemaoi_frame($0, $1) },
                frameSerial: { vnsystemaoi_frame_serial($0) },
                pixels: { vnsystemaoi_pixels($0, $1, $2) },
                key: { engine, code, down in
                    if code == SystemAoiSession.skipKey { vnsystemaoi_set_skip(engine, down) }
                    else { vnsystemaoi_key(engine, code, down) }
                },
                mouseButton: { vnsystemaoi_mouse_button($0, $1, $2) },
                mouseMove: { vnsystemaoi_mouse_move($0, $1, $2) },
                wheel: { vnsystemaoi_wheel($0, $1) }
            )
        )
    }

    override func handlePointer(_ event: PointerEvent) {
        super.handlePointer(event)
        #if canImport(UIKit)
        if event.phase == .ended || event.phase == .cancelled, let engine { vnsystemaoi_pointer_lift(engine) }
        #endif
    }

    override func handleKey(_ usage: Int, pressed: Bool, characters: String?) {
        super.handleKey(usage, pressed: pressed, characters: characters)
        if let characters, !characters.isEmpty, let engine { vnsystemaoi_text(engine, characters) }
    }

    override func start() {
        startWindowsRuntime { logURL, rate in
            let movies = vnsystemaoi_find_movies()
            if movies == nil { systemAoiLog.notice("movies left out: the KiriKiri framework's decoder isn't loaded") }
            return Self.openWithProblem { problem, count in
                root.path.withCString { rootPath in
                    logURL.path.withCString { logPath in
                        var config = VNSystemAoiConfig()
                        config.gameDir = rootPath
                        config.saveDir = rootPath
                        config.logPath = logPath
                        config.audioRate = Int32(rate)
                        config.seed = UInt32.random(in: 1...UInt32.max)
                        config.movies = movies
                        return vnsystemaoi_open(&config, problem, count)
                    }
                }
            }
        }
    }
}

typealias SystemAoiInputRouter = WindowsInputRouter
