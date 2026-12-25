#include "tables.h"

// Each game's table is its own file under tables/, so the games can be worked on apart. A table is picture names and
// numbers measured from the PC game under Wine, in the lines the runtime's screens read.
namespace neko {
namespace {

#include "tables/christmas.inc"
#include "tables/alchemist.inc"
#include "tables/mother3.inc"
#include "tables/tsumagibo.inc"
#include "tables/funbagfantasy3if.inc"
#include "tables/funbag4.inc"
#include "tables/moralorc.inc"
#include "tables/animother.inc"
#include "tables/rinjin.inc"
#include "tables/funbag2.inc"
#include "tables/funbaggaiden.inc"
#include "tables/sideboob2.inc"
#include "tables/mankitsu.inc"
#include "tables/funbagfantasy1.inc"
#include "tables/yabai.inc"
#include "tables/edensritter.inc"
#include "tables/storytest.inc"
#include "tables/layouttest.inc"
#include "tables/cardtest.inc"
#include "tables/bandtest.inc"
#include "tables/widgettest.inc"

const char kCommonCfgSav[] = R"(
screen cfgsav
run 4 2 1
run 16 2 50
run 24 1 100
run 36 1 100
run 40 1 1
run 48 1 2
run 52 1 1
run 76 1 1
run 108 1 1
run 116 1 60
run 120 1 1
run 168 1 1
run 244 1 32
run 280 1 9
run 324 2 1
run 340 1 1
run 348 1 1
run 360 6 1
run 400 100 1
run 848 1 1
run 852 1 480
run 860 1 1
run 1996 1 1
run 2000 1 100
run 2004 8 80
run 2120 9 1
run 2160 1 1
)";

}  // namespace

std::string &menuTablePrefix() {
    static std::string prefix;
    return prefix;
}

const char *menuTable(const std::string &folder) {
    if (folder == "waffle\\x2019_retry") {
        static const std::string table = std::string(kChristmas) + kCommonCfgSav;
        return table.c_str();
    }
    if (folder == "waffle\\alchemy") return kAlchemist;
    if (folder == "waffle\\mother3") {
        static const std::string table = std::string(kMother3) + kCommonCfgSav;
        return table.c_str();
    }
    if (folder == "waffle\\tmgb") {
        static const std::string table = std::string(kTsumaGibo) + kCommonCfgSav;
        return table.c_str();
    }
    if (folder == "waffle\\funbagfantasy3") return kFunbagFantasy;
    if (folder == "waffle\\funbag4") return kFunbag4;
    if (folder == "waffle\\moralorc") {
        static const std::string table = std::string(kMoralOrc) + kCommonCfgSav;
        return table.c_str();
    }
    if (folder == "waffle\\animother") {
        static const std::string table = std::string(kAniMother) + kCommonCfgSav;
        return table.c_str();
    }
    if (folder == "waffle\\隣人に壊されていく俺の妻") {
        static const std::string table = std::string(kRinjin) + kCommonCfgSav;
        return table.c_str();
    }
    if (folder == "waffle\\funbagfantasy2") return kFunbag2;
    if (folder == "waffle\\funbagfantasygaiden") {
        static const std::string table = std::string(kFunbagGaiden) + kFunbagGaidenRollCredits + kFunbagGaidenRollB +
                                         kFunbagGaidenRollCredits + kFunbagGaidenRollC + kFunbagGaidenRollCredits + kFunbagGaidenTail;
        return table.c_str();
    }
    if (folder == "waffle\\funbag_fantasy_sideboob_story_2") return kSideboob2;
    // Test Game 90 and its bonus story disc share every screen but the title and the story.
    if (folder == "waffle\\漫喫ハプニング") {
        static const std::string table = std::string(kMankitsuShared) + kMankitsuGame;
        return table.c_str();
    }
    if (folder == "waffle\\漫喫ハプニング特典ストーリー") {
        static const std::string table = std::string(kMankitsuShared) + kMankitsuBonus;
        return table.c_str();
    }
    if (folder == "waffle\\funbagfantasy") return kFunbagFantasy1;
    if (folder == "waffle\\eden's ritter - paladins of ecstasy") {
        static const std::string table = std::string(kEdensRitterShared) + kEdensRitter1;
        return table.c_str();
    }
    if (folder == "waffle\\eden's ritter - priestess of pleasure") {
        static const std::string table = std::string(kEdensRitterShared) + kEdensRitter2;
        return table.c_str();
    }
    if (folder == "waffle\\ヤバい！－復讐・闇サイト－") return kYabai1;
    if (folder == "vndegen\\storytest" || folder == "vndegen\\storytestpcplain") return kStoryTest;
    if (folder == "vndegen\\storytestdim") {
        static const std::string table = std::string(kStoryTest) + "\nscreen defaults\ninneralways\n\nscreen choice\npic dim 0 0 alpha 128 underwindow\n";
        return table.c_str();
    }
    if (folder == "vndegen\\storytestdimover") {
        static const std::string table = std::string(kStoryTest) + "\nscreen defaults\ninneralways\n\nscreen choice\npic dim 0 0 alpha 128\n";
        return table.c_str();
    }
    if (folder == "vndegen\\storytesthide") {
        static const std::string table = std::string(kStoryTest) + "\nscreen choice\nhidesline\n";
        return table.c_str();
    }
    if (folder == "vndegen\\storytestpc") {
        static const std::string table = std::string(kStoryTest) + "\nscreen defaults\nchoicekeepsline\n";
        return table.c_str();
    }
    // The same story with a load screen and a question box, for a tap across a load (NekoSDKStoryTableTests).
    if (folder == "vndegen\\storytestload") {
        static const std::string table = std::string(kStoryTest) + kStoryLoadScreens;
        return table.c_str();
    }
    if (folder == "vndegen\\storynumber") return kStoryNumberTest;
    if (folder == "vndegen\\layouttest") return kLayoutTest;
    if (folder == "vndegen\\layoutpairs") return kLayoutPairsTest;
    if (folder == "vndegen\\squaretest0") return kSquareWindowTest;
    if (folder == "vndegen\\cardtest") return kCardTest;
    if (folder == "vndegen\\viewerrests") return kViewerRestsTest;
    if (folder == "vndegen\\movingpic") return kMovingPicTest;
    if (folder == "vndegen\\emptycards") {
        static const std::string table = std::string(kEmptyCardTest) + "emptycards 128\n";
        return table.c_str();
    }
    if (folder == "vndegen\\emptycardsnumber") {
        static const std::string table = std::string(kEmptyCardTest) + "emptycards 128 number\n";
        return table.c_str();
    }
    if (folder == "vndegen\\emptycardsown") {
        static const std::string table = std::string(kEmptyCardTest) + "emptycards 128 number 64\n";
        return table.c_str();
    }
    if (folder == "vndegen\\bandtest") return kBandTest;
    if (folder == "vndegen\\widgettest") return kWidgetTest;
    if (folder == "vndegen\\widgettesthide") return kWidgetTestHide;
    if (folder == "vndegen\\widgettestpart") return kWidgetTestPart;
    if (folder == "vndegen\\widgettesttabs") return kWidgetTestTabs;
    if (folder == "vndegen\\widgettesttabspc") {
        static const std::string table = std::string(kWidgetTestTabs) + "replayflow scr\\asks.txt r\n\nscreen story\nflow r\nscene scr\\asks.txt\nchoice sys\\c.bmp 2\nend\n";
        return table.c_str();
    }
    if (folder == "vndegen\\outfittest") return kOutfitTest;
    if (folder == "vndegen\\twobytetest") return kTwoByteTest;
    if (folder == "vndegen\\partplatetest") return kPartPlateTest;
    if (folder == "vndegen\\partbandtest") return kPartBandTest;
    if (folder == "vndegen\\disctest") return kDiscTest;
    if (folder == "vndegen\\titlereturn") return kTitleReturnTest;
    if (folder == "vndegen\\autounits") return "\nscreen defaults\nautocurve auto 100 0 0 0\nautobytes\n";
    if (folder == "vndegen\\autounitsplain") return "\nscreen defaults\nautocurve auto 100 0 0 0\n";
    if (folder == "vndegen\\titlereturnclosed") {
        static const std::string closed = "\nscreen title\nbackclosessubmenu" + std::string(kTitleReturnTest).substr(13);
        return closed.c_str();
    }
    if (folder == "vndegen\\titlereturnplain" || folder == "vndegen\\titlereturnopening") {
        static const std::string plain = [] {
            std::string table = kTitleReturnTest;
            table.erase(table.find("menustages\n"), 11);
            return table;
        }();
        static const std::string opening = "\nscreen title\nopening 500 900 1000\n" + plain;
        return folder == "vndegen\\titlereturnopening" ? opening.c_str() : plain.c_str();
    }
    if (folder == "vndegen\\musicvolume") return kMusicVolumeTest;
    if (folder == "vndegen\\plateholdstest") return kPlateHoldsTest;
    if (folder == "vndegen\\partplatebandtest") return kPartPlateBandTest;
    if (folder == "vndegen\\windowlogtest") return kWindowLogTest;
    if (folder == "vndegen\\commenttest") return kCommentTest;
    if (folder == "vndegen\\treetest") return kTreeTest;
    if (folder == "vndegen\\votetest") return kVoteTest;
    if (folder == "vndegen\\partslot" || folder == "vndegen\\windowlist") return kPartSlotTest;
    if (folder == "vndegen\\scrollsave") return kScrollSaveTest;
    return nullptr;
}

}  // namespace neko
