import Foundation
import TestSupport
import Testing
import VNCore
@testable import EngineNekoSDK

@Suite struct NekoSDKLayoutTests {
    @Test func findsArchivesAtTheTop() {
        let layout = NekoSDKLayout(FolderProbe(["cfg.pak", "scr.pak", "game.exe"]))
        #expect(layout?.root == "")
        #expect(layout?.confidence == .certain)
    }

    @Test func findsArchivesOneFolderDownWhateverTheirCase() {
        let layout = NekoSDKLayout(FolderProbe(["Game", "Game/CFG.PAK", "Game/Scr.pak"]))
        #expect(layout?.root == "Game")
        #expect(layout?.evidence == "Game/CFG.PAK")
    }

    @Test func aTieGoesToTheFirstInSortedOrder() {
        let roots = (UInt8(ascii: "a")...UInt8(ascii: "z")).map { String(UnicodeScalar($0)) }
        let layout = NekoSDKLayout(FolderProbe(roots.flatMap { ["\($0)/cfg.pak", "\($0)/scr.pak"] }))
        #expect(layout?.root == "a")
    }

    @Test func theShallowestFolderWinsWhateverItsNameLength() {
        let layout = NekoSDKLayout(FolderProbe(["MainGameFolder/cfg.pak", "MainGameFolder/scr.pak", "x/y/cfg.pak", "x/y/scr.pak"]))
        #expect(layout?.root == "MainGameFolder")
    }

    @Test func wantsBothArchives() {
        #expect(NekoSDKLayout(FolderProbe(["cfg.pak", "data.pak"])) == nil)
        #expect(NekoSDKLayout(FolderProbe(["scr.pak"])) == nil)
    }
}
