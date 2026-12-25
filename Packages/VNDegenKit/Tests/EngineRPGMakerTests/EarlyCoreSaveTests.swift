import Foundation
import TestSupport
import Testing
import WebKit
@testable import EngineRPGMaker

/// StorageManager.localFileDirectoryPath from MV 1.2.0's rpg_managers.js, which builds the folder from the page's address.
private let earlyCore = """
    function StorageManager() {}
    StorageManager.localFileDirectoryPath = function() {
        var path = window.location.pathname.replace(/(\\/www|)\\/[^\\/]*$/, '/save/');
        if (path.match(/^\\/([A-Z]\\:)/)) {
            path = path.slice(1);
        }
        return decodeURIComponent(path);
    };
    """

@Test func earlyMVCoresSaveBesideTheWebRoot() throws {
    let fm = FileManager.default
    let root = TestFolders.root.appendingPathComponent("vndegen-early-\(UUID().uuidString)", isDirectory: true)
    defer { try? fm.removeItem(at: root) }
    try fm.createDirectory(at: root.appendingPathComponent("www/js"), withIntermediateDirectories: true)
    try Data().write(to: root.appendingPathComponent("www/js/rpg_core.js"))
    try Data(earlyCore.utf8).write(to: root.appendingPathComponent("www/js/rpg_managers.js"))
    let plugin = RPGMakerPlugin(.mv)
    #expect(plugin.saveLocations(folder: root, dataDirectory: root).map(\.directory.path) == [root.appendingPathComponent("save").path])

    try Data("StorageManager.localFileDirectoryPath = function() { return path.join(base, 'save/'); };".utf8)
        .write(to: root.appendingPathComponent("www/js/rpg_managers.js"))
    #expect(plugin.saveLocations(folder: root, dataDirectory: root).map(\.directory.path) == [root.appendingPathComponent("www/save").path])
}

@Test @MainActor func earlyMVCoresSaveWhereThePCDoes() async throws {
    let shim = "window.__vndegen = {}; window.process = { mainModule: { filename: '/game/www/index.html' } };"
    // The rpgmaker.js check runs when a script file loads, as the game's do, so the core comes from a data: URL.
    let script = { (source: String) in
        "<script src=\"data:text/javascript,\(source.addingPercentEncoding(withAllowedCharacters: .alphanumerics)!)\"></script>"
    }
    let page = "<html><body>\(script(earlyCore + "window.early = StorageManager.localFileDirectoryPath;"))</body></html>"
    let webView = try await rpgMakerPage(html: page, shim: shim, baseURL: URL(string: "https://localhost/www/index.html"), ready: "!!window.StorageManager")
    let folders = try await webView.callAsyncJavaScript("""
        return [window.early(), StorageManager.localFileDirectoryPath()];
        """, arguments: [:], contentWorld: .page) as? [String]
    // The game's own rule gives /save/ for this page's address, outside the game folder.
    #expect(folders == ["/save/", "/game/save/"])
}
