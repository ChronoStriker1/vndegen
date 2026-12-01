#include "exe_options.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

static int failures;

static void check(bool ok, const char *what)
{
    printf("%s: %s\n", ok ? "pass" : "FAIL", what);
    if (!ok)
        failures++;
}

static void put(std::vector<uint8_t> &out, size_t at, uint32_t value, int size)
{
    if (out.size() < at + size)
        out.resize(at + size);
    for (int i = 0; i < size; i++)
        out[at + i] = uint8_t(value >> (8 * i));
}

static std::vector<uint8_t> peWithTexts(const std::vector<std::pair<uint32_t, std::string>> &texts)
{
    const uint32_t sectionAddress = 0x1000, sectionOffset = 0x200;
    std::vector<uint8_t> rsrc;
    auto directory = [&](size_t at, uint16_t named, uint16_t numbered) {
        put(rsrc, at + 12, named, 2);
        put(rsrc, at + 14, numbered, 2);
    };
    directory(0, 1, 0);
    put(rsrc, 16, 0x80000000 | 0x200, 4);
    put(rsrc, 20, 0x80000000 | 0x18, 4);
    directory(0x18, 0, (uint16_t)texts.size());
    size_t languages = 0x18 + 16 + texts.size() * 8;
    size_t dataEntries = languages + texts.size() * 24;
    size_t payload = 0x240;
    for (size_t i = 0; i < texts.size(); i++) {
        put(rsrc, 0x18 + 16 + i * 8, texts[i].first, 4);
        put(rsrc, 0x18 + 20 + i * 8, 0x80000000 | uint32_t(languages + i * 24), 4);
        directory(languages + i * 24, 0, 1);
        put(rsrc, languages + i * 24 + 16, 1041, 4);
        put(rsrc, languages + i * 24 + 20, uint32_t(dataEntries + i * 16), 4);
        put(rsrc, dataEntries + i * 16, sectionAddress + uint32_t(payload), 4);
        put(rsrc, dataEntries + i * 16 + 4, uint32_t(texts[i].second.size()), 4);
        rsrc.resize(std::max(rsrc.size(), payload + texts[i].second.size()));
        std::copy(texts[i].second.begin(), texts[i].second.end(), rsrc.begin() + payload);
        payload += texts[i].second.size();
    }
    const std::u16string type = u"TEXT";
    put(rsrc, 0x200, (uint32_t)type.size(), 2);
    for (size_t i = 0; i < type.size(); i++)
        put(rsrc, 0x202 + i * 2, type[i], 2);

    std::vector<uint8_t> exe;
    put(exe, 0, 'M' | 'Z' << 8, 2);
    put(exe, 0x3c, 0x80, 4);
    put(exe, 0x80, 0x4550, 4);
    put(exe, 0x80 + 6, 1, 2);
    put(exe, 0x80 + 20, 224, 2);
    put(exe, 0x80 + 24, 0x10b, 2);
    put(exe, 0x80 + 24 + 96 + 16, sectionAddress, 4);
    put(exe, 0x80 + 24 + 96 + 20, (uint32_t)rsrc.size(), 4);
    size_t section = 0x80 + 24 + 224;
    put(exe, section + 8, (uint32_t)rsrc.size(), 4);
    put(exe, section + 12, sectionAddress, 4);
    put(exe, section + 16, (uint32_t)rsrc.size(), 4);
    put(exe, section + 20, sectionOffset, 4);
    exe.resize(sectionOffset);
    exe.insert(exe.end(), rsrc.begin(), rsrc.end());
    return exe;
}

int main()
{
    const std::string options = "readencoding=\"Shift_JIS\"\ndebugwin=\"\\x6E\\x6F\"\nsteam=yes\n";
    const std::string descriptions = "[\r\n\t{\r\n\t\t\"category\":\"system\"\r\n\t}\r\n]\r\n";
    check(VNKKExecutableOptions(peWithTexts({{139, options}, {141, descriptions}})) == options,
          "the options resource is read from among the TEXT resources");
    check(VNKKExecutableOptions(peWithTexts({{141, descriptions}})).empty(),
          "TEXT resources that hold no options give none");
    std::vector<uint8_t> truncated = peWithTexts({{139, options}});
    truncated.resize(truncated.size() - options.size() / 2);
    check(VNKKExecutableOptions(truncated).empty(), "an options resource that runs past the end of the file is skipped");
    check(VNKKExecutableOptions(std::vector<uint8_t>{'M', 'Z'}).empty(), "a file too short for a PE header gives none");
    check(VNKKExecutableOptions(std::string("/nonexistent/game.exe")).empty(), "a missing file gives none");
    printf("%s\n", failures ? "exe options test failed" : "exe options test passed");
    return failures ? 1 : 0;
}
