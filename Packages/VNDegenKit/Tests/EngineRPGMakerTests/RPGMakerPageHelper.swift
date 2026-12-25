import Foundation
import WebKit

@MainActor func rpgMakerPage(
    html: String,
    shim: String = "window.__vndegen = {};",
    size: CGSize = CGSize(width: 800, height: 600),
    baseURL: URL? = nil,
    ready: String
) async throws -> WKWebView {
    let source = URL(filePath: #filePath).deletingLastPathComponent()
        .appending(path: "../../Sources/EngineRPGMaker/Resources/rpgmaker.js").standardized
    let configuration = WKWebViewConfiguration()
    for script in [shim, try String(contentsOf: source, encoding: .utf8)] {
        configuration.userContentController.addUserScript(WKUserScript(source: script, injectionTime: .atDocumentStart, forMainFrameOnly: true))
    }
    let webView = WKWebView(frame: CGRect(origin: .zero, size: size), configuration: configuration)
    webView.loadHTMLString(html, baseURL: baseURL)
    let deadline = ContinuousClock.now + .seconds(20)
    while try await webView.evaluateJavaScript("document.readyState === 'complete' && (\(ready))") as? Bool != true {
        guard ContinuousClock.now < deadline else { throw CancellationError() }
        try await Task.sleep(for: .milliseconds(50))
    }
    return webView
}

@MainActor func gamePage(_ scripts: [String], ready: String = "!!window.Input") async throws -> WKWebView {
    let tags = scripts.map { "<script src=\"data:text/javascript;base64,\(Data($0.utf8).base64EncodedString())\"></script>" }
    return try await rpgMakerPage(html: "<html><body>\(tags.joined())</body></html>", size: CGSize(width: 400, height: 300), ready: ready)
}
