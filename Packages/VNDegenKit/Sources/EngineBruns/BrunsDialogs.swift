import Foundation
import OSLog
import VNCore
import FrameHost
#if canImport(UIKit)
import SwiftUI
import UIKit
#else
import AppKit
#endif

nonisolated func licenceText(_ url: URL) -> String? {
    let options: [NSAttributedString.DocumentReadingOptionKey: Any] = [.documentType: NSAttributedString.DocumentType.rtf]
    do {
        return try NSAttributedString(url: url, options: options, documentAttributes: nil).string
    } catch {
        brunsLog.error("Could not read licence \(url.lastPathComponent, privacy: .public): \(error.localizedDescription, privacy: .public)")
        return nil
    }
}

#if canImport(UIKit)
struct LicenceView: View {
    let title: String
    let text: String
    let answer: (Bool) -> Void

    var body: some View {
        VStack(spacing: 12) {
            Text(title).font(.headline)
            ScrollView {
                Text(text)
                    .font(.system(size: 13))
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .textSelection(.enabled)
                    .padding(8)
            }
            .background(Color.white)
            .border(Color.gray.opacity(0.5))
            HStack(spacing: 24) {
                Button("同意して続ける") { answer(true) }
                    .keyboardShortcut(.defaultAction)
                Button("同意しない") { answer(false) }
                    .keyboardShortcut(.cancelAction)
            }
            .buttonStyle(.bordered)
        }
        .padding(16)
        .frame(minWidth: 360, idealWidth: 460, minHeight: 420, idealHeight: 520)
        .environment(\.colorScheme, .light)
        .background(Color(white: 0.94))
    }
}
#endif

@MainActor
func askToAcceptLicence(title: String, file: URL, over view: PlatformView, done: @escaping (Bool) -> Void) {
    let text = licenceText(file) ?? "The licence file could not be read."
    #if canImport(UIKit)
    guard let presenter = PageSheet.topController(of: view) else { return done(true) }
    let controller = UIHostingController(rootView: LicenceView(title: title, text: text) { [weak presenter] accepted in
        presenter?.dismiss(animated: true)
        done(accepted)
    })
    controller.modalPresentationStyle = .formSheet
    controller.isModalInPresentation = true
    presenter.present(controller, animated: true)
    #else
    guard let window = view.window else { return done(true) }
    let alert = NSAlert()
    alert.messageText = title
    let scroll = NSScrollView(frame: NSRect(x: 0, y: 0, width: 420, height: 320))
    scroll.hasVerticalScroller = true
    let body = NSTextView(frame: scroll.bounds)
    body.string = text
    body.isEditable = false
    body.autoresizingMask = [.width]
    scroll.documentView = body
    alert.accessoryView = scroll
    alert.addButton(withTitle: "同意して続ける")
    alert.addButton(withTitle: "同意しない")
    alert.beginSheetModal(for: window) { done($0 == .alertFirstButtonReturn) }
    #endif
}
