#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace s4 {

struct ByteReader {
    const std::vector<uint8_t> &d;
    size_t i = 0;
    bool bad = false;

    uint32_t u32() {
        if (i + 4 > d.size()) { bad = true; i = d.size(); return 0; }
        uint32_t v;
        std::memcpy(&v, d.data() + i, 4);
        i += 4;
        return v;
    }

    int32_t i32() { return int32_t(u32()); }

    uint32_t count(size_t minBytes) {
        uint32_t n = u32();
        if (n > (d.size() - i) / minBytes) { bad = true; i = d.size(); return 0; }
        return n;
    }

    std::string str() {
        size_t j = i;
        while (j < d.size() && d[j]) j++;
        if (j >= d.size()) { bad = true; i = d.size(); return {}; }
        std::string s(reinterpret_cast<const char *>(d.data() + i), j - i);
        i = j + 1;
        return s;
    }

    std::string tag() {
        if (i + 4 > d.size()) { bad = true; return {}; }
        std::string t(reinterpret_cast<const char *>(d.data() + i), 4);
        i += 4;
        return t;
    }
};

}  // namespace s4
