#pragma once

#include "game.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace wolftest {

struct Writer {
    std::vector<uint8_t> b;

    void u8(uint8_t v) { b.push_back(v); }
    void u16(uint16_t v) {
        b.push_back(uint8_t(v));
        b.push_back(uint8_t(v >> 8));
    }
    void u32(uint32_t v) {
        for (int i = 0; i < 4; i++) b.push_back(uint8_t(v >> (8 * i)));
    }
    void s32(int32_t v) { u32(uint32_t(v)); }
    void raw(std::initializer_list<uint8_t> xs) { b.insert(b.end(), xs.begin(), xs.end()); }
    void str(const std::string &s) {
        u32(uint32_t(s.size() + 1));
        b.insert(b.end(), s.begin(), s.end());
        b.push_back(0);
    }
    void command(int32_t code, std::initializer_list<int32_t> args, std::initializer_list<std::string> strs = {},
                 uint8_t indent = 0) {
        u8(uint8_t(1 + args.size()));
        s32(code);
        for (int32_t a : args) s32(a);
        u8(indent);
        u8(uint8_t(strs.size()));
        for (const auto &s : strs) str(s);
        u8(0);
    }
    void save(const std::filesystem::path &p) const {
        std::filesystem::create_directories(p.parent_path());
        std::ofstream f(p, std::ios::binary);
        f.write(reinterpret_cast<const char *>(b.data()), std::streamsize(b.size()));
    }
};

struct DbTypeSpec {
    std::vector<uint32_t> fieldKinds;
    std::vector<std::pair<std::vector<int32_t>, std::vector<std::string>>> rows;
};

inline void writeDb(const std::filesystem::path &base, const std::vector<DbTypeSpec> &types) {
    Writer proj, dat;
    proj.u32(uint32_t(types.size()));
    for (const auto &t : types) {
        proj.str("");
        proj.u32(uint32_t(t.fieldKinds.size()));
        for (size_t i = 0; i < t.fieldKinds.size(); i++) proj.str("");
        proj.u32(uint32_t(t.rows.size()));
        for (size_t i = 0; i < t.rows.size(); i++) proj.str("");
        proj.str("");
        proj.u32(0);
        proj.u32(0);
        proj.u32(0);
        proj.u32(0);
        proj.u32(0);
    }
    proj.save(base.string() + ".project");

    dat.raw({0x00, 'W', 0, 0, 'O', 'L', 'U', 'F', 'M', 0, 0xC1});
    dat.u32(uint32_t(types.size()));
    for (const auto &t : types) {
        dat.raw({0xFE, 0xFF, 0xFF, 0xFF});
        dat.u32(0);
        dat.u32(uint32_t(t.fieldKinds.size()));
        for (uint32_t k : t.fieldKinds) dat.u32(k);
        dat.u32(uint32_t(t.rows.size()));
        for (const auto &r : t.rows) {
            for (int32_t n : r.first) dat.s32(n);
            for (const auto &s : r.second) dat.str(s);
        }
    }
    dat.u8(0xC1);
    dat.save(base.string() + ".dat");
}

struct CmdSpec {
    int32_t code;
    std::vector<int32_t> args;
    std::vector<std::string> strs;
    uint8_t indent = 0;
};

inline void writeMinimalGame(const std::filesystem::path &root, const std::vector<CmdSpec> &autorunCmds = {},
                             int mapW = 30, int mapH = 25, int heroX = 10, int heroY = 10, bool utf8 = true) {
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "Data" / "BasicData");
    std::filesystem::create_directories(root / "Data" / "MapData");
    std::ofstream(root / "Game.exe").put('x');

    Writer gd;
    gd.raw({0x00, 'W', 0, 0, 'O', 'L', 0, 'F', 'M', uint8_t(utf8 ? 'U' : 0)});
    gd.u32(22);
    gd.raw({32, 4, 4, 0, 60, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    gd.u32(9);
    for (int i = 0; i < 9; i++) gd.str("");
    gd.u32(0);
    gd.u32(0);
    gd.u32(19);
    for (int i = 0; i < 16; i++) gd.u16(0);
    gd.u16(320);
    gd.u16(240);
    gd.u16(300);
    gd.u32(0);
    gd.u32(0);
    gd.save(root / "Data" / "BasicData" / "Game.dat");

    Writer ce;
    ce.raw({0x00, 'W', 0, 0, 'O', 'L', 'U', 'F', 'C', 0, 0x90});
    ce.u32(0);
    ce.save(root / "Data" / "BasicData" / "CommonEvent.dat");

    writeDb(root / "Data" / "BasicData" / "DataBase", {});
    writeDb(root / "Data" / "BasicData" / "CDataBase", {});

    std::vector<DbTypeSpec> sdb(16);
    sdb[0].fieldKinds = {2000, 1000, 1001};
    sdb[0].rows.push_back({{-1, -1}, {"MapData/Map000.mps"}});
    sdb[7].fieldKinds = {1000, 1001, 1002};
    sdb[7].rows.push_back({{0, heroX, heroY}, {}});
    writeDb(root / "Data" / "BasicData" / "SysDataBase", sdb);

    Writer ts;
    ts.raw({0x00, 'W', 0, 0, 'O', 'L', 'U', 'F', 'M', 0, 0xD0});
    ts.u32(1);
    ts.str("ts");
    ts.str("");
    for (int i = 0; i < 15; i++) ts.str("");
    ts.u8(0xFF);
    ts.u32(0);
    ts.u8(0xFF);
    ts.u32(0);
    ts.save(root / "Data" / "BasicData" / "TileSetData.dat");

    Writer mp;
    mp.raw({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 'W', 'O', 'L', 'F', 'M', 0, 'U', 0, 0, 0});
    mp.u32(0x64);
    mp.u8(0);
    mp.str("Map000");
    mp.s32(0);
    mp.s32(mapW);
    mp.s32(mapH);
    mp.u32(autorunCmds.empty() ? 0 : 1);
    mp.s32(-1);
    if (!autorunCmds.empty()) {
        mp.u8(0x6F);
        mp.raw({0x39, 0x30, 0, 0});
        mp.s32(0);
        mp.str("ev0");
        mp.s32(0);
        mp.s32(0);
        mp.u32(1);
        mp.raw({0, 0, 0, 0});
        mp.u8(0x79);
        mp.s32(-1);
        mp.str("");
        mp.u8(2);
        mp.u8(1);
        mp.u8(255);
        mp.u8(0);
        mp.u8(1);
        for (int i = 0; i < 4; i++) mp.u8(0);
        for (int i = 0; i < 4; i++) mp.s32(0);
        for (int i = 0; i < 4; i++) mp.s32(0);
        mp.u8(3);
        mp.u8(3);
        mp.u8(3);
        mp.u8(0);
        mp.u8(0);
        mp.u8(0);
        mp.u32(0);
        mp.u32(uint32_t(autorunCmds.size() + 1));
        for (const auto &c : autorunCmds) {
            mp.u8(uint8_t(1 + c.args.size()));
            mp.s32(c.code);
            for (int32_t a : c.args) mp.s32(a);
            mp.u8(c.indent);
            mp.u8(uint8_t(c.strs.size()));
            for (const auto &s : c.strs) mp.str(s);
            mp.u8(0);
        }
        mp.command(0, {});
        mp.u32(3);
        mp.u8(0);
        mp.u8(0);
        mp.u8(0);
        mp.u8(0x7A);
        mp.u8(0x70);
    }
    mp.u8(0x66);
    mp.save(root / "Data" / "MapData" / "Map000.mps");
}

}
