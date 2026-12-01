#include "tjsCommHead.h"
#include "ciphers.h"
#include "cx_blocks.h"
#include "TVPMsg.h"

#include <SDL3/SDL_log.h>
#include <zlib.h>

#include <algorithm>
#include <array>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// k is the low byte of the file's adler32 in every scheme seen so far.

static void xorByChecksum(uint32_t hash, uint64_t, uint8_t *buffer, size_t size)
{
    const uint8_t k = hash;
    for (size_t i = 0; i < size; i++)
        buffer[i] ^= k;
}

// The cipher of a 61 KB .tpm plugin such as xp3dec.tpm: Marshmallow Imouto Succubus, Agent Shion, Kagachi-sama.
static void xorByInvertedChecksum(uint32_t hash, uint64_t, uint8_t *buffer, size_t size)
{
    const uint8_t k = ~(hash + 1);
    for (size_t i = 0; i < size; i++)
        buffer[i] ^= k;
}

// The decoder.tpm plugin's cipher, in four bands by position within the file. Each band is its own
// loop, so the compiler can vectorize the last one, which holds nearly every byte.
static void bandedXorAdd(uint32_t hash, uint64_t offset, uint8_t *buffer, size_t size)
{
    const uint8_t k = hash;
    const uint64_t end = offset + size;
    auto band = [&](uint64_t from, uint64_t to, auto apply) {
        from = std::max(from, offset);
        to = std::min(to, end);
        for (uint64_t p = from; p < to; p++)
            apply(buffer[p - offset]);
    };
    band(0, 0x7b, [x = uint8_t(k * 0x15)](uint8_t &b) { b ^= x; });
    band(0x7b, 0xf6, [a = uint8_t(k * 0xe0)](uint8_t &b) { b += a; });
    band(0xf6, 0x171, [x = uint8_t(k * 0x2b)](uint8_t &b) { b ^= x; });
    band(0x171, UINT64_MAX, [a = uint8_t(k * 0xca)](uint8_t &b) { b += a; });
}

// Compiled into the .exe of Cosplaying in Costalia: a 32-byte key made from the checksum and repeated through the file.
static void xorByChecksumRing(uint32_t hash, uint64_t offset, uint8_t *buffer, size_t size)
{
    uint32_t x = (hash ^ 0x2f91de55) & 0x7fffffff;
    x |= x << 31;
    uint8_t key[32];
    for (uint8_t &k : key) {
        k = x;
        x = x >> 8 | (x & ~1u) << 23;
    }
    for (size_t i = 0; i < size; i++)
        buffer[i] ^= key[(offset + i) & 31];
}

struct CxScheme {
    uint32_t mask;
    uint32_t offset;
    std::array<uint8_t, 3> prolog;
    std::array<uint8_t, 6> odd;
    std::array<uint8_t, 8> even;
    const uint32_t *block;
};

enum class CxOp : uint8_t {
    MovEdiArg, PushEbx, PopEbx, PushEcx, PopEcx, MovEbxEax, MovEcxEbx, MovEaxEdi, AndEcx0f, ShrEbx1, ShlEax1,
    ShrEaxCl, ShlEaxCl, OrEaxEbx, NotEax, NegEax, DecEax, IncEax, AddEaxEbx, SubEaxEbx, ImulEaxEbx, LoadBlock,
    MovEaxImm, AndEbxImm, AndEaxImm, XorEaxImm, AddEaxImm, SubEaxImm, Ret,
};

struct CxInstruction {
    CxOp op;
    uint32_t imm;
};

class CxProgram {
public:
    CxProgram() = default;

    CxProgram(const CxScheme &scheme, uint32_t seed) : scheme(&scheme), seed(seed)
    {
        for (int stage = 5; stage > 0; stage--) {
            code.clear();
            length = 0;
            if (pad(5) && emit(CxOp::MovEdiArg, 4) && body(stage) && pad(5) && emit(CxOp::Ret, 1))
                return;
        }
        TVPThrowExceptionMessage(TJS_N("vnkk: a Cx program does not fit"));
    }

    uint32_t run(uint32_t arg) const
    {
        uint32_t eax = 0, ebx = 0, ecx = 0, edi = 0;
        uint32_t stack[16];
        size_t depth = 0;
        for (const CxInstruction &in : code) {
            switch (in.op) {
            case CxOp::MovEdiArg: edi = arg; break;
            case CxOp::PushEbx: stack[depth++] = ebx; break;
            case CxOp::PopEbx: ebx = stack[--depth]; break;
            case CxOp::PushEcx: stack[depth++] = ecx; break;
            case CxOp::PopEcx: ecx = stack[--depth]; break;
            case CxOp::MovEbxEax: ebx = eax; break;
            case CxOp::MovEcxEbx: ecx = ebx; break;
            case CxOp::MovEaxEdi: eax = edi; break;
            case CxOp::AndEcx0f: ecx &= 0x0f; break;
            case CxOp::ShrEbx1: ebx >>= 1; break;
            case CxOp::ShlEax1: eax <<= 1; break;
            case CxOp::ShrEaxCl: eax >>= ecx; break;
            case CxOp::ShlEaxCl: eax <<= ecx; break;
            case CxOp::OrEaxEbx: eax |= ebx; break;
            case CxOp::NotEax: eax = ~eax; break;
            case CxOp::NegEax: eax = 0u - eax; break;
            case CxOp::DecEax: eax--; break;
            case CxOp::IncEax: eax++; break;
            case CxOp::AddEaxEbx: eax += ebx; break;
            case CxOp::SubEaxEbx: eax -= ebx; break;
            case CxOp::ImulEaxEbx: eax *= ebx; break;
            case CxOp::LoadBlock: eax = scheme->block[eax & 0x3ff]; break;
            case CxOp::MovEaxImm: eax = in.imm; break;
            case CxOp::AndEbxImm: ebx &= in.imm; break;
            case CxOp::AndEaxImm: eax &= in.imm; break;
            case CxOp::XorEaxImm: eax ^= in.imm; break;
            case CxOp::AddEaxImm: eax += in.imm; break;
            case CxOp::SubEaxImm: eax -= in.imm; break;
            case CxOp::Ret: return eax;
            }
        }
        return eax;
    }

private:
    static constexpr int lengthLimit = 0x80;
    const CxScheme *scheme = nullptr;
    uint32_t seed = 0;
    std::vector<CxInstruction> code;
    int length = 0;

    uint32_t random()
    {
        uint32_t old = seed;
        seed = 1103515245u * old + 12345u;
        return seed ^ (old << 16) ^ (old >> 16);
    }

    bool pad(int size)
    {
        if (length + size > lengthLimit)
            return false;
        length += size;
        return true;
    }

    bool emit(CxOp op, int size)
    {
        if (!pad(size))
            return false;
        code.push_back({op, 0});
        return true;
    }

    bool immediate(uint32_t value)
    {
        if (!pad(4))
            return false;
        code.back().imm = value;
        return true;
    }

    bool body(int stage)
    {
        if (stage == 1)
            return prolog();
        if (!emit(CxOp::PushEbx, 1))
            return false;
        if (!((random() & 1) ? body(stage - 1) : body2(stage - 1)))
            return false;
        if (!emit(CxOp::MovEbxEax, 2))
            return false;
        if (!((random() & 1) ? body(stage - 1) : body2(stage - 1)))
            return false;
        return odd() && emit(CxOp::PopEbx, 1);
    }

    bool body2(int stage)
    {
        if (stage == 1)
            return prolog();
        bool ok = (random() & 1) ? body(stage - 1) : body2(stage - 1);
        return ok && even();
    }

    bool prolog()
    {
        switch (scheme->prolog[random() % 3]) {
        case 2:
            return pad(5) && emit(CxOp::MovEaxImm, 2) && immediate(random() & 0x3ff) && emit(CxOp::LoadBlock, 0);
        case 1:
            return emit(CxOp::MovEaxEdi, 2);
        default:
            return emit(CxOp::MovEaxImm, 1) && immediate(random());
        }
    }

    bool even()
    {
        switch (scheme->even[random() & 7]) {
        case 0:
            return emit(CxOp::NotEax, 2);
        case 1:
            return emit(CxOp::DecEax, 1);
        case 2:
            return emit(CxOp::NegEax, 2);
        case 3:
            return emit(CxOp::IncEax, 1);
        case 4:
            return pad(5) && emit(CxOp::AndEaxImm, 1) && immediate(0x3ff) && emit(CxOp::LoadBlock, 3);
        case 5:
            return emit(CxOp::PushEbx, 1) && emit(CxOp::MovEbxEax, 2) && emit(CxOp::AndEbxImm, 2) &&
                   immediate(0xaaaaaaaa) && emit(CxOp::AndEaxImm, 1) && immediate(0x55555555) &&
                   emit(CxOp::ShrEbx1, 2) && emit(CxOp::ShlEax1, 2) && emit(CxOp::OrEaxEbx, 2) &&
                   emit(CxOp::PopEbx, 1);
        case 6:
            return emit(CxOp::XorEaxImm, 1) && immediate(random());
        default: {
            bool ok = (random() & 1) ? emit(CxOp::AddEaxImm, 1) : emit(CxOp::SubEaxImm, 1);
            return ok && immediate(random());
        }
        }
    }

    bool odd()
    {
        switch (scheme->odd[random() % 6]) {
        case 0:
            return emit(CxOp::PushEcx, 1) && emit(CxOp::MovEcxEbx, 2) && emit(CxOp::AndEcx0f, 3) &&
                   emit(CxOp::ShrEaxCl, 2) && emit(CxOp::PopEcx, 1);
        case 1:
            return emit(CxOp::PushEcx, 1) && emit(CxOp::MovEcxEbx, 2) && emit(CxOp::AndEcx0f, 3) &&
                   emit(CxOp::ShlEaxCl, 2) && emit(CxOp::PopEcx, 1);
        case 2:
            return emit(CxOp::AddEaxEbx, 2);
        case 3:
            return emit(CxOp::NegEax, 2) && emit(CxOp::AddEaxEbx, 2);
        case 4:
            return emit(CxOp::ImulEaxEbx, 3);
        default:
            return emit(CxOp::SubEaxEbx, 2);
        }
    }
};

class CxCipher {
public:
    explicit CxCipher(const CxScheme &scheme) : scheme(scheme)
    {
        for (uint32_t seed = 0; seed < programs.size(); seed++)
            programs[seed] = CxProgram(scheme, seed);
    }

    void decrypt(uint32_t hash, uint64_t offset, uint8_t *buffer, size_t size) const
    {
        const uint64_t base = (hash & scheme.mask) + scheme.offset;
        if (offset < base) {
            size_t first = (size_t)std::min<uint64_t>(base - offset, size);
            decode(hash, offset, buffer, first);
            offset += first;
            buffer += first;
            size -= first;
        }
        if (size)
            decode((hash >> 16) ^ hash, offset, buffer, size);
    }

private:
    const CxScheme &scheme;
    std::array<CxProgram, 128> programs;

    void decode(uint32_t key, uint64_t offset, uint8_t *buffer, size_t size) const
    {
        const CxProgram &program = programs[key & 0x7f];
        const uint32_t first = program.run(key >> 7), second = program.run(~(key >> 7));
        uint32_t position1 = second >> 16, position2 = second & 0xffff;
        uint8_t k = first;
        if (position1 == position2)
            position2++;
        if (!k)
            k = 1;
        if (position2 >= offset && position2 < offset + size)
            buffer[position2 - offset] ^= first >> 16;
        if (position1 >= offset && position1 < offset + size)
            buffer[position1 - offset] ^= first >> 8;
        for (size_t i = 0; i < size; i++)
            buffer[i] ^= k;
    }
};

static constexpr CxScheme sabbatOfTheWitchScheme = {
    0x1e8, 0x222, {2, 1, 0}, {0, 5, 1, 2, 4, 3}, {7, 6, 2, 5, 3, 0, 4, 1}, sabbatOfTheWitchBlock,
};

static void cxSabbatOfTheWitch(uint32_t hash, uint64_t offset, uint8_t *buffer, size_t size)
{
    static const CxCipher cipher(sabbatOfTheWitchScheme);
    cipher.decrypt(hash, offset, buffer, size);
}

static const VNKKCipher ciphers[] = {
    {"xorByChecksum", xorByChecksum},
    {"bandedXorAdd", bandedXorAdd},
    {"xorByInvertedChecksum", xorByInvertedChecksum},
    {"xorByChecksumRing", xorByChecksumRing},
    {"cxSabbatOfTheWitch", cxSabbatOfTheWitch},
};

static const size_t maxSamples = 8;
// Reading stops early past this many bytes, so an archive of large files opens fast.
static const uint64_t sampleBudget = 4 * 1024 * 1024;
// Detection reads and decompresses at most this many bytes per archive. An entry that does not fit
// in what is left is skipped before any of it is read.
static const uint64_t workLimit = 32 * 1024 * 1024;
// Samples at least this long cover every band of bandedXorAdd, so the schemes cannot agree on them.
static const uint64_t preferredSampleSize = 0x200;
// Samples are read, decompressed, and checksummed this many bytes at a time, so detection holds a
// few of these however large the entries are.
static const size_t pieceSize = 64 * 1024;

struct Sample {
    uint32_t hash;
    // The adler32 of the entry's contents without decryption, then decrypted with each scheme.
    std::array<uint32_t, 1 + std::size(ciphers)> checksums;
    bool complete = false;
};

// Runs inflate over a compressed segment, handing each decompressed piece to add.
template <typename Add>
static void inflateSegment(tTJSBinaryStream *st, const tTVPXP3ArchiveSegment &segment, Add add)
{
    z_stream z{};
    if (inflateInit(&z) != Z_OK)
        TVPThrowExceptionMessage(TJS_N("vnkk: could not decompress a sample"));
    std::unique_ptr<z_stream, int (*)(z_stream *)> end(&z, inflateEnd);
    std::vector<uint8_t> packed(pieceSize), plain(pieceSize);
    uint64_t packedLeft = segment.ArcSize, plainLeft = segment.OrgSize;
    for (int result = Z_OK; result != Z_STREAM_END;) {
        if (z.avail_in == 0 && packedLeft > 0) {
            size_t size = std::min<uint64_t>(packedLeft, pieceSize);
            st->ReadBuffer(packed.data(), (tjs_uint)size);
            packedLeft -= size;
            z.next_in = packed.data();
            z.avail_in = (uInt)size;
        }
        z.next_out = plain.data();
        z.avail_out = (uInt)pieceSize;
        // Z_BUF_ERROR here means the compressed data ended early.
        result = inflate(&z, Z_NO_FLUSH);
        size_t produced = pieceSize - z.avail_out;
        if ((result != Z_OK && result != Z_STREAM_END) || produced > plainLeft)
            TVPThrowExceptionMessage(TJS_N("vnkk: could not decompress a sample"));
        add(plain.data(), produced);
        plainLeft -= produced;
    }
    if (plainLeft)
        TVPThrowExceptionMessage(TJS_N("vnkk: could not decompress a sample"));
}

static Sample readSample(const tTVPXP3Archive::tArchiveItem &item, tTJSBinaryStream *st)
{
    Sample sample{item.FileHash, {}};
    sample.checksums.fill(adler32(0, nullptr, 0));
    uint64_t position = 0;
    std::vector<uint8_t> decrypted(pieceSize);
    auto add = [&](const uint8_t *data, size_t size) {
        sample.checksums[0] = adler32(sample.checksums[0], data, (uInt)size);
        for (size_t i = 0; i < std::size(ciphers); i++) {
            std::copy(data, data + size, decrypted.begin());
            ciphers[i].decrypt(item.FileHash, position, decrypted.data(), size);
            sample.checksums[i + 1] = adler32(sample.checksums[i + 1], decrypted.data(), (uInt)size);
        }
        position += size;
    };

    const uint64_t archiveSize = st->GetSize();
    std::vector<uint8_t> piece(pieceSize);
    for (const tTVPXP3ArchiveSegment &segment : item.Segments) {
        uint64_t stored = segment.IsCompressed ? segment.ArcSize : segment.OrgSize;
        if (segment.OrgSize > item.OrgSize - position || segment.Start > archiveSize ||
            stored > archiveSize - segment.Start)
            TVPThrowExceptionMessage(TJS_N("vnkk: segment outside its file or archive"));
        st->SetPosition(segment.Start);
        if (segment.IsCompressed) {
            inflateSegment(st, segment, add);
            continue;
        }
        for (uint64_t left = stored; left > 0;) {
            size_t size = std::min<uint64_t>(left, pieceSize);
            st->ReadBuffer(piece.data(), (tjs_uint)size);
            add(piece.data(), size);
            left -= size;
        }
    }
    // Some archives list files longer than their segments. The engine's reads end with the last
    // segment, so the sample does too.
    sample.complete = position == item.OrgSize;
    return sample;
}

// Takes the work of sampling item from budget: the bytes its segments store, plus the bytes the
// compressed ones expand to. Sampling reads no more than that, since reads stop at each segment's
// stored size and decompression at its original size. Returns false, taking nothing, when item
// does not fit.
static bool chargeSample(const tTVPXP3Archive::tArchiveItem &item, uint64_t &budget)
{
    uint64_t left = budget;
    for (const tTVPXP3ArchiveSegment &segment : item.Segments) {
        uint64_t stored = segment.IsCompressed ? segment.ArcSize : segment.OrgSize;
        uint64_t expanded = segment.IsCompressed ? segment.OrgSize : 0;
        if (stored > left || expanded > left - stored)
            return false;
        left -= stored + expanded;
    }
    budget = left;
    return true;
}

// Index 0 counts the samples that verify without decryption, then one per scheme.
static size_t countVerified(const std::vector<Sample> &samples, size_t index)
{
    size_t verified = 0;
    for (const Sample &sample : samples)
        verified += sample.checksums[index] == sample.hash;
    return verified;
}

const VNKKCipher *VNKKDetectCipher(const ttstr &archiveName,
                                   const std::vector<tTVPXP3Archive::tArchiveItem> &items,
                                   tTJSBinaryStream *st)
{
    std::string name = TVPExtractStorageName(archiveName).AsStdString();
    try {
        // The smallest entries with distinct checksums, preferring ones that cover every band.
        std::vector<const tTVPXP3Archive::tArchiveItem *> candidates;
        for (const tTVPXP3Archive::tArchiveItem &item : items)
            if (item.OrgSize > 0 && !item.Segments.empty())
                candidates.push_back(&item);
        std::sort(candidates.begin(), candidates.end(), [](auto a, auto b) {
            bool aShort = a->OrgSize < preferredSampleSize, bShort = b->OrgSize < preferredSampleSize;
            return aShort != bShort ? bShort : a->OrgSize < b->OrgSize;
        });
        std::vector<Sample> samples;
        uint64_t sampledBytes = 0, budget = workLimit;
        for (const tTVPXP3Archive::tArchiveItem *item : candidates) {
            if (samples.size() == maxSamples || (samples.size() >= 2 && sampledBytes >= sampleBudget))
                break;
            bool seen = false;
            for (const Sample &sample : samples)
                seen = seen || sample.hash == item->FileHash;
            if (seen || !chargeSample(*item, budget))
                continue;
            samples.push_back(readSample(*item, st));
            sampledBytes += item->OrgSize;
        }
        if (samples.empty()) {
            if (!candidates.empty())
                SDL_Log("vnkk: the entries of %s are too large to check for encryption", name.c_str());
            return nullptr;
        }
        // Some archives hold a warning text file under a made-up checksum, so a scheme needs only
        // half of the samples. Plain data wins a tie.
        const VNKKCipher *best = nullptr;
        size_t bestCount = countVerified(samples, 0);
        for (size_t i = 0; i < std::size(ciphers); i++) {
            size_t count = countVerified(samples, i + 1);
            if (count > bestCount)
                best = &ciphers[i], bestCount = count;
        }
        if (bestCount * 2 >= samples.size()) {
            if (best)
                SDL_Log("vnkk: %s is encrypted with %s", name.c_str(), best->name);
            return best;
        }
        // A truncated warning with a made-up checksum can be the only entry within the budget.
        // Its checksum mismatch says nothing about the archive's encryption.
        if (std::none_of(samples.begin(), samples.end(), [](const Sample &sample) { return sample.complete; })) {
            SDL_Log("vnkk: %s has no complete sample to check for encryption", name.c_str());
            return nullptr;
        }
        bool sameChecksum = true;
        for (const tTVPXP3Archive::tArchiveItem &item : items)
            sameChecksum = sameChecksum && item.FileHash == items.front().FileHash;
        // Such archives store a placeholder in place of real checksums, and their data is plain.
        if (sameChecksum && items.size() > 1)
            return nullptr;
    } catch (...) {
        SDL_Log("vnkk: could not check %s for encryption", name.c_str());
        return nullptr;
    }
    SDL_Log("vnkk: unknown encryption in %s", name.c_str());
    vnkk_record_problem("This game's archives use an encryption VNDegen does not support yet.");
    return nullptr;
}
