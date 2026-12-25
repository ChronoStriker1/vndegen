import CANIM
import CoreGraphics
import FrameHost
import Foundation
import OSLog
import VNCore
#if canImport(UIKit)
import UIKit
#else
import AppKit
#endif

nonisolated let animLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "anim")

final class ANIMSession: WindowsFrameSession {
    private let saveDirectory: URL
    private var showingPage = false

    init(_ launch: GameLaunch, root: URL, saveDirectory: URL) {
        self.saveDirectory = saveDirectory
        super.init(
            launch,
            root: root,
            log: animLog,
            logName: "anim",
            pacingTag: "ANFRAMES",
            frameSize: CGSize(width: 1280, height: 720),
            runtime: WindowsFrameRuntime(
                setPaused: { vnanim_set_paused($0, $1) },
                problem: { vnanim_problem($0) },
                close: { vnanim_close($0) },
                audio: { vnanim_audio($0, $1, $2) },
                frame: { vnanim_frame($0, $1) },
                frameSerial: { vnanim_frame_serial($0) },
                pixels: { vnanim_pixels($0, $1, $2) },
                key: { vnanim_key($0, $1, $2) },
                mouseButton: { vnanim_mouse_button($0, $1, $2) },
                mouseMove: { vnanim_mouse_move($0, $1, $2) },
                wheel: { vnanim_wheel($0, $1) }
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
                            var config = VNANIMConfig()
                            config.gameDir = rootPath
                            config.saveDir = savePath
                            config.logPath = logPath
                            config.audioRate = Int32(rate)
                            config.startTime = Int64(Date().timeIntervalSince1970)
                            return vnanim_open(&config, problem, count)
                        }
                    }
                }
            }
        }
    }

    override func afterFrame(_ engine: OpaquePointer) {
        if let page = vnanim_take_page(engine), !showingPage { showPage(URL(fileURLWithPath: String(cString: page))) }
        if !showingPage { askForComment(engine) }
    }

    private func showPage(_ page: URL) {
        if page.hasDirectoryPath || (try? page.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) == true {
            openFolder(page)
            return
        }
        showingPage = true
        setPaused(true)
        PageSheet.show(page, title: "Help", over: view) { [weak self] in
            guard let self else { return }
            showingPage = false
            setPaused(false)
        }
    }

    private func askForComment(_ engine: OpaquePointer) {
        var buffer = [CChar](repeating: 0, count: 512)
        let slot = vnanim_take_comment_request(engine, &buffer, buffer.count)
        guard slot >= 0 else { return }
        showingPage = true
        setPaused(true)
        let current = String(decoding: buffer.prefix { $0 != 0 }.map { UInt8(bitPattern: $0) }, as: UTF8.self)
        askForText(title: "Edit Comment", message: "Up to 100 letters or 50 Japanese characters, as the PC game keeps.",
                   current: current, over: view) { [weak self] text in
            guard let self else { return }
            if let text, let engine = self.engine { vnanim_set_comment(engine, slot, text) }
            showingPage = false
            setPaused(false)
        }
    }

    private func openFolder(_ folder: URL) {
        #if canImport(UIKit)
        var files = URLComponents()
        files.scheme = "shareddocuments"
        files.host = ""
        files.path = folder.path
        if let files = files.url { UIApplication.shared.open(files) }
        #else
        NSWorkspace.shared.open(folder)
        #endif
    }
}

typealias ANIMInputRouter = WindowsInputRouter

nonisolated extension WindowsInputRouter {
    mutating func scrollWheel(_ notches: Double) -> [WindowsInput] { wheel(notches) }
}
