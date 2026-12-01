#include "exe_options.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>

namespace {

class PeReader {
public:
    explicit PeReader(const std::vector<uint8_t> &data) : data(data) {}

    std::optional<uint32_t> u32(size_t at) const
    {
        if (at > data.size() || data.size() - at < 4)
            return std::nullopt;
        return uint32_t(data[at]) | uint32_t(data[at + 1]) << 8 | uint32_t(data[at + 2]) << 16 | uint32_t(data[at + 3]) << 24;
    }

    std::optional<uint16_t> u16(size_t at) const
    {
        if (at > data.size() || data.size() - at < 2)
            return std::nullopt;
        return uint16_t(data[at] | data[at + 1] << 8);
    }

    const std::vector<uint8_t> &data;
};

struct Section {
    uint32_t address, virtualSize, rawOffset, rawSize;
};

bool looksLikeOptions(const std::string &text)
{
    size_t start = text.find_first_not_of("\r\n \t");
    if (start == std::string::npos || !(std::isalpha((unsigned char)text[start]) || text[start] == '_'))
        return false;
    size_t end = text.find_first_of("\r\n", start);
    std::string line = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
    size_t equals = line.find('=');
    return equals != std::string::npos &&
           std::all_of(line.begin(), line.begin() + equals, [](char c) { return std::isalnum((unsigned char)c) || c == '_'; });
}

}

std::string VNKKExecutableOptions(const std::vector<uint8_t> &exe)
{
    PeReader pe(exe);
    auto header = pe.u32(0x3c);
    if (exe.size() < 2 || exe[0] != 'M' || exe[1] != 'Z' || !header || !pe.u32(*header) || *pe.u32(*header) != 0x4550)
        return {};
    auto sectionCount = pe.u16(*header + 6), optionalSize = pe.u16(*header + 20), magic = pe.u16(*header + 24);
    if (!sectionCount || !optionalSize || !magic)
        return {};
    size_t directories = *header + 24 + (*magic == 0x20b ? 112 : 96);
    auto resourceAddress = pe.u32(directories + 16);
    if (!resourceAddress || !*resourceAddress)
        return {};
    std::vector<Section> sections;
    size_t table = *header + 24 + *optionalSize;
    for (uint16_t i = 0; i < *sectionCount; i++) {
        size_t at = table + i * 40;
        auto vs = pe.u32(at + 8), va = pe.u32(at + 12), rs = pe.u32(at + 16), rp = pe.u32(at + 20);
        if (!vs || !va || !rs || !rp)
            return {};
        sections.push_back({*va, *vs, *rp, *rs});
    }
    auto fileOffset = [&](uint32_t address) -> std::optional<size_t> {
        for (const Section &section : sections)
            if (address >= section.address && address - section.address < std::max(section.virtualSize, section.rawSize))
                return size_t(address - section.address) + section.rawOffset;
        return std::nullopt;
    };
    auto base = fileOffset(*resourceAddress);
    if (!base)
        return {};
    auto entryName = [&](uint32_t id) -> std::optional<std::u16string> {
        if (!(id & 0x80000000))
            return std::nullopt;
        size_t at = *base + (id & 0x7fffffff);
        auto length = pe.u16(at);
        if (!length || at + 2 + size_t(*length) * 2 > exe.size())
            return std::nullopt;
        std::u16string name;
        for (uint16_t i = 0; i < *length; i++)
            name.push_back(*pe.u16(at + 2 + i * 2));
        return name;
    };
    auto entries = [&](size_t directory) {
        std::vector<std::pair<uint32_t, uint32_t>> list;
        auto named = pe.u16(directory + 12), numbered = pe.u16(directory + 14);
        if (!named || !numbered)
            return list;
        for (size_t i = 0; i < size_t(*named) + *numbered; i++) {
            auto id = pe.u32(directory + 16 + i * 8), target = pe.u32(directory + 20 + i * 8);
            if (!id || !target)
                break;
            list.push_back({*id, *target});
        }
        return list;
    };
    for (auto [type, typeTarget] : entries(*base)) {
        if (entryName(type) != u"TEXT" || !(typeTarget & 0x80000000))
            continue;
        std::map<uint32_t, std::string> texts;
        for (auto [id, idTarget] : entries(*base + (typeTarget & 0x7fffffff))) {
            if (!(idTarget & 0x80000000))
                continue;
            for (auto [language, dataEntry] : entries(*base + (idTarget & 0x7fffffff))) {
                if (dataEntry & 0x80000000)
                    continue;
                auto address = pe.u32(*base + dataEntry), size = pe.u32(*base + dataEntry + 4);
                if (!address || !size)
                    continue;
                auto at = fileOffset(*address);
                if (!at || *at > exe.size() || exe.size() - *at < *size)
                    continue;
                texts.emplace(id, std::string(exe.begin() + *at, exe.begin() + *at + *size));
                break;
            }
        }
        for (const auto &[id, text] : texts)
            if (looksLikeOptions(text))
                return text;
    }
    return {};
}

std::string VNKKExecutableOptions(const std::string &path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
        return {};
    std::vector<uint8_t> exe((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    return VNKKExecutableOptions(exe);
}
