// Reads the game's packed files (*.bin): the console's transparent file compression ("XCTD"),
// a table of block sizes, then blocks of LZX, each on its own. Plain C++17, no platform code.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace dtr::packed
{
    using Bytes = std::vector<uint8_t>;

    inline uint32_t U32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
    inline uint32_t U16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }

    // One block. The data comes in frames of 32 KB unpacked, each with its packed size (16 bits)
    // in front; a size of 0 first means the block is stored as it is.
    class Lzx
    {
        const uint8_t *p_ = nullptr, *end_ = nullptr;
        uint64_t buf_ = 0;
        int n_ = 0;
        bool bad_ = false;

        void Fill(int n)
        {
            while (n_ < n)
            {
                const uint32_t w = end_ - p_ >= 2 ? uint32_t(p_[0] | p_[1] << 8) : 0;
                p_ += 2;
                if (p_ > end_ + 16)
                    bad_ = true;
                buf_ = buf_ << 16 | w;
                n_ += 16;
            }
        }
        uint32_t Read(int n)
        {
            if (!n)
                return 0;
            Fill(n);
            n_ -= n;
            return uint32_t(buf_ >> n_) & ((1u << n) - 1);
        }
        struct Table
        {
            std::vector<uint32_t> at;   // 16 bits -> symbol and length
            bool Make(const uint8_t* lens, int count)
            {
                at.assign(65536, 0);
                uint32_t pos = 0;
                for (uint32_t n = 1; n <= 16; n++)
                    for (int s = 0; s < count; s++)
                        if (lens[s] == n)
                        {
                            const uint32_t step = 1u << (16 - n);
                            if (pos + step > 65536)
                                return false;
                            std::fill_n(at.begin() + pos, step, uint32_t(s) << 5 | n);
                            pos += step;
                        }
                return pos == 0 || pos == 65536;
            }
        };
        uint32_t Symbol(const Table& t)
        {
            Fill(16);
            const uint32_t e = t.at[(buf_ >> (n_ - 16)) & 0xFFFF], n = e & 31;
            if (!n)
                bad_ = true;
            n_ -= int(n);
            return e >> 5;
        }
        void Lengths(uint8_t* lens, int first, int last)
        {
            uint8_t pre[20];
            for (uint8_t& l : pre)
                l = uint8_t(Read(4));
            Table t;
            if (!t.Make(pre, 20))
                bad_ = true;
            for (int i = first; i < last && !bad_;)
            {
                const uint32_t z = Symbol(t);
                int run = 1;
                uint32_t v = 0;
                if (z == 17)
                    run = int(Read(4)) + 4;
                else if (z == 18)
                    run = int(Read(5)) + 20;
                else if (z == 19)
                {
                    run = int(Read(1)) + 4;
                    v = (lens[i] + 17 - Symbol(t)) % 17;
                }
                else
                    v = (lens[i] + 17 - z) % 17;
                for (; run-- && i < last; i++)
                    lens[i] = uint8_t(v);
            }
        }

    public:
        bool Block(const uint8_t* data, size_t size, int window, uint8_t* out, size_t outSize)
        {
            const uint8_t* const stop = data + size;
            if (size >= 2 && U16(data) == 0)
            {
                if (size - 2 < outSize)
                    return false;
                std::memcpy(out, data + 2, outSize);
                return true;
            }
            static const int kSlots[] = { 30, 32, 34, 36, 38, 42, 50 };
            const int slots = kSlots[std::clamp(window - 15, 0, 6)], mains = 256 + slots * 8;
            uint32_t base[51], extra[51];
            for (uint32_t i = 0, pos = 0; i < 51; pos += 1u << extra[i], i++)
                base[i] = pos, extra[i] = i < 4 ? 0 : std::min(17u, (i - 2) / 2);
            uint8_t main[256 + 400] = {}, length[249] = {};
            Table mt, lt, at;
            uint32_t r0 = 1, r1 = 1, r2 = 1, left = 0, kind = 0, rawLen = 0, e8 = 0;
            bool raw = false, first = true;
            size_t o = 0;
            while (o < outSize && !bad_)
            {
                if (stop - data < 2)
                    return false;
                const size_t packed = U16(data);
                data += 2;
                if (!packed || size_t(stop - data) < packed)
                    return false;
                p_ = data, end_ = data + packed, buf_ = 0, n_ = 0;
                data += packed;
                if (first && Read(1))
                    e8 = Read(16) << 16, e8 |= Read(16);
                first = false;
                const size_t frame = std::min(o + 32768, outSize);
                while (o < frame && !bad_)
                {
                    if (!left)
                    {
                        if (raw && (rawLen & 1))
                            p_++;
                        raw = false;
                        kind = Read(3);
                        left = Read(8) << 16;
                        left |= Read(8) << 8;
                        left |= Read(8);
                        if (kind == 2)
                        {
                            uint8_t a[8];
                            for (uint8_t& l : a)
                                l = uint8_t(Read(3));
                            bad_ |= !at.Make(a, 8);
                        }
                        if (kind == 1 || kind == 2)
                        {
                            Lengths(main, 0, 256);
                            Lengths(main, 256, mains);
                            bad_ |= !mt.Make(main, mains);
                            Lengths(length, 0, 249);
                            bad_ |= !lt.Make(length, 249);
                        }
                        else if (kind == 3)
                        {
                            if (!n_)
                                Fill(16);
                            p_ -= 2 * (n_ / 16);
                            n_ = 0, buf_ = 0;
                            if (end_ - p_ < 12)
                                return false;
                            auto le = [&](int i) { return uint32_t(p_[i] | p_[i + 1] << 8 | p_[i + 2] << 16) | uint32_t(p_[i + 3]) << 24; };
                            r0 = le(0), r1 = le(4), r2 = le(8);
                            p_ += 12;
                            raw = true, rawLen = left;
                        }
                        else
                            return false;
                    }
                    if (raw)
                    {
                        const size_t n = std::min<size_t>(left, frame - o);
                        if (p_ > end_ || size_t(end_ - p_) < n)
                            return false;
                        std::memcpy(out + o, p_, n);
                        p_ += n, o += n, left -= uint32_t(n);
                        continue;
                    }
                    while (left && o < frame && !bad_)
                    {
                        uint32_t s = Symbol(mt);
                        if (s < 256)
                        {
                            out[o++] = uint8_t(s);
                            left--;
                            continue;
                        }
                        s -= 256;
                        uint32_t n = s & 7, off;
                        if (n == 7)
                            n += Symbol(lt);
                        n += 2;
                        const uint32_t slot = s >> 3;
                        if (slot == 0)
                            off = r0;
                        else if (slot == 1)
                            off = r1, r1 = r0, r0 = off;
                        else if (slot == 2)
                            off = r2, r2 = r0, r0 = off;
                        else
                        {
                            const int x = int(extra[slot]);
                            uint32_t v;
                            if (kind == 2 && x >= 3)
                                v = Read(x - 3) << 3, v += Symbol(at);
                            else
                                v = Read(x);
                            off = base[slot] + v - 2;
                            r2 = r1, r1 = r0, r0 = off;
                        }
                        if (off > o || n > left || o + n > outSize)
                            return false;
                        for (uint32_t i = 0; i < n; i++, o++)
                            out[o] = out[o - off];
                        left -= n;
                    }
                }
            }
            (void)e8;   // (only for program code)
            return !bad_;
        }
    };

    struct Header
    {
        uint32_t step = 0;            // the blocks are this far apart in the file
        int window = 0;
        size_t first = 0;             // where the first one starts, after the header
        std::vector<uint32_t> size;   // of each, unpacked
    };
    inline bool ReadHeader(std::istream& in, Header& h)
    {
        uint8_t head[16];
        if (!in.read(reinterpret_cast<char*>(head), 16) || U32(head) != 0x0FF512ED)
            return false;
        const uint32_t w = U32(head + 12), blocks = (w >> 6) & 0xFFFF, bits = ((w >> 22) & 3) == 0 ? 20 : 32;
        h.step = 0x8000u << ((w >> 4) & 3);
        h.window = int(w & 15) + 15;
        Bytes table((size_t(blocks) * bits + 31) / 32 * 4 + 8);
        h.first = 16 + table.size() - 8;
        if (blocks && !in.read(reinterpret_cast<char*>(table.data()), std::streamsize(table.size() - 8)))
            return false;
        for (uint32_t i = 0; i < blocks; i++)
        {
            uint64_t v = 0;
            for (size_t k = 0; k < 5; k++)
                v = v << 8 | table[i * bits / 8 + k];
            h.size.push_back(uint32_t(v >> (40 - i * bits % 8 - bits) & ((1ull << bits) - 1)));
        }
        return true;
    }

    // Unpacks the part of a file from `from`, `most` bytes at most. Only the blocks it is in are read.
    inline bool Unpack(const std::filesystem::path& path, Bytes& out, uint64_t from = 0, uint64_t most = ~0ull)
    {
        out.clear();
        std::ifstream in(path, std::ios::binary);
        Header h;
        if (!in || !ReadHeader(in, h))
            return false;
        if (h.size.empty())   // stored as it is
        {
            in.seekg(0, std::ios::end);
            const uint64_t all = uint64_t(in.tellg()) - 16;
            if (from < all)
            {
                out.resize(size_t(std::min(most, all - from)));
                in.seekg(std::streamoff(16 + from));
                in.read(reinterpret_cast<char*>(out.data()), std::streamsize(out.size()));
            }
            return bool(in);
        }
        Bytes packed, block;
        Lzx lzx;
        uint64_t at = 0;
        for (size_t i = 0; i < h.size.size() && out.size() < most; at += h.size[i], i++)
        {
            if (at + h.size[i] <= from)
                continue;
            const size_t skip = i ? 0 : h.first;
            packed.resize(h.step - skip);
            in.clear();
            in.seekg(std::streamoff(i * h.step + skip));
            in.read(reinterpret_cast<char*>(packed.data()), std::streamsize(packed.size()));
            packed.resize(size_t(in.gcount()));
            block.resize(h.size[i]);
            if (!lzx.Block(packed.data(), packed.size(), h.window, block.data(), block.size()))
                return false;
            const size_t a = size_t(from > at ? from - at : 0), n = size_t(std::min<uint64_t>(block.size() - a, most - out.size()));
            out.insert(out.end(), block.begin() + ptrdiff_t(a), block.begin() + ptrdiff_t(a + n));
        }
        return true;
    }
}
