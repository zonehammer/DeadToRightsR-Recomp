// The game's models and textures, for the editor (customise.h): reads DTR, his hair and his
// sword from the extracted disc (never changed). Plain C++17, no platform code.
//
// A level is <name>.nrm, .vrm and .tpm, each packed (packed.h). .nrm starts with a table of what
// is in all three: from byte 16 on, 16 bytes for each file: name (times 2, where in .nrm), kind
// (its low 3 bits: 0 is .nrm, 2 .vrm, 4 .tpm), size, and where. All big-endian.
#pragma once

#include "deflate.h"
#include "packed.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace dtr::custom
{
    namespace fs = std::filesystem;
    using Bytes = std::vector<uint8_t>;

    inline uint32_t U32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
    inline uint32_t U16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
    inline float F32(const uint8_t* p)
    {
        const uint32_t u = U32(p);
        float f;
        std::memcpy(&f, &u, 4);
        return f;
    }
    inline float F16(const uint8_t* p)
    {
        const uint32_t h = U16(p), e = h >> 10 & 31, m = h & 1023;
        const float v = e ? std::ldexp(float(m + 1024), int(e) - 25) : std::ldexp(float(m), -24);
        return h >> 15 ? -v : v;
    }
    inline Bytes ReadFile(const fs::path& p)
    {
        std::ifstream in(p, std::ios::binary);
        return Bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
    inline bool WriteFile(const fs::path& p, const Bytes& data)   // whole, or not at all
    {
        std::error_code ec;
        fs::create_directories(p.parent_path(), ec);
        const fs::path part = p.wstring() + L".part";
        {
            std::ofstream out(part, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
            out.close();
            if (!out)
            {
                fs::remove(part, ec);
                return false;
            }
        }
        fs::rename(part, p, ec);
        return !ec;
    }

    // ---- Pictures ----
    struct Picture   // RGBA, 4 bytes a pixel
    {
        int w = 0, h = 0;
        Bytes rgba;
        Picture() = default;
        Picture(int w_, int h_) : w(w_), h(h_), rgba(size_t(w_) * size_t(h_) * 4) {}
        uint8_t* At(int x, int y) { return &rgba[(size_t(y) * size_t(w) + size_t(x)) * 4]; }
        const uint8_t* At(int x, int y) const { return &rgba[(size_t(y) * size_t(w) + size_t(x)) * 4]; }
        explicit operator bool() const { return w > 0; }
    };
    // Where block (x, y) of an Xbox 360 tiled DXT1 texture is, in bytes. wide: in blocks.
    inline uint32_t Tiled(uint32_t x, uint32_t y, uint32_t wide)
    {
        const uint32_t macro = ((x >> 5) + (y >> 5) * (wide >> 5)) << 10;
        const uint32_t micro = ((x & 7) + ((y & 14) << 2)) << 3;
        const uint32_t o = macro + ((micro & ~15u) << 1) + (micro & 15) + ((y & 1) << 4);
        return ((o & ~511u) << 3) + ((y & 16) << 7) + ((o & 448) << 2) + ((((y & 8) >> 2) + (x >> 3)) & 3) * 64 + (o & 63);
    }
    // The first size of a DXT1 texture as the game has it.
    inline Picture Decode(const uint8_t* data, size_t size, int w, int h)
    {
        Picture out(w, h);
        for (int by = 0; by < h / 4; by++)
            for (int bx = 0; bx < w / 4; bx++)
            {
                const size_t at = Tiled(uint32_t(bx), uint32_t(by), uint32_t(w / 4));
                if (at + 8 > size)
                    continue;
                const uint8_t* b = data + at;
                const uint32_t c[2] = { uint32_t(b[0] | b[1] << 8), uint32_t(b[2] | b[3] << 8) }, bits = uint32_t(b[4]) | uint32_t(b[5]) << 8 | uint32_t(b[6]) << 16 | uint32_t(b[7]) << 24;
                int p[4][4] = {};
                for (int i = 0; i < 2; i++)
                {
                    const int r = int(c[i] >> 11), g = int(c[i] >> 5 & 63), l = int(c[i] & 31);
                    p[i][0] = r << 3 | r >> 2, p[i][1] = g << 2 | g >> 4, p[i][2] = l << 3 | l >> 2, p[i][3] = 255;
                }
                for (int i = 0; i < 3; i++)
                    if (c[0] > c[1])
                        p[2][i] = (p[0][i] * 2 + p[1][i]) / 3, p[3][i] = (p[0][i] + p[1][i] * 2) / 3;
                    else
                        p[2][i] = (p[0][i] + p[1][i]) / 2;
                p[2][3] = 255, p[3][3] = c[0] > c[1] ? 255 : 0;
                for (int k = 0; k < 16; k++)
                {
                    uint8_t* to = out.At(bx * 4 + k % 4, by * 4 + k / 4);
                    for (int i = 0; i < 4; i++)
                        to[i] = uint8_t(p[bits >> (k * 2) & 3][i]);
                }
            }
        return out;
    }
    // `k` times larger, smoothly.
    inline Picture Larger(const Picture& m, int k)
    {
        if (k <= 1)
            return m;
        Picture out(m.w * k, m.h * k);
        for (int y = 0; y < out.h; y++)
        {
            const float v = (float(y) + 0.5f) / float(k) - 0.5f;
            const int y0 = std::max(0, int(std::floor(v))), y1 = std::min(y0 + 1, m.h - 1);
            const float fy = std::clamp(v - float(y0), 0.0f, 1.0f);
            for (int x = 0; x < out.w; x++)
            {
                const float u = (float(x) + 0.5f) / float(k) - 0.5f;
                const int x0 = std::max(0, int(std::floor(u))), x1 = std::min(x0 + 1, m.w - 1);
                const float fx = std::clamp(u - float(x0), 0.0f, 1.0f);
                for (int i = 0; i < 4; i++)
                    out.At(x, y)[i] = uint8_t((m.At(x0, y0)[i] * (1 - fx) + m.At(x1, y0)[i] * fx) * (1 - fy) + (m.At(x0, y1)[i] * (1 - fx) + m.At(x1, y1)[i] * fx) * fy + 0.5f);
            }
        }
        return out;
    }

    // ---- A level's files ----
    class Level
    {
    public:
        bool Open(const fs::path& withoutEnd)
        {
            m_path = withoutEnd;
            return packed::Unpack(m_path.string() + ".nrm.bin", m_nrm) && m_nrm.size() > 16;
        }
        // Whose name ends so (small letters); most: only its first so many bytes.
        Bytes Get(const std::string& end, size_t from = 0, size_t most = ~size_t(0)) const
        {
            Bytes out;
            const uint32_t count = m_nrm.size() > 16 ? U32(&m_nrm[8]) : 0;
            for (uint32_t i = 0; i < count && 32 + size_t(i) * 16 <= m_nrm.size(); i++)
            {
                const uint8_t* e = &m_nrm[16 + size_t(i) * 16];
                if (!Ends(U32(e) >> 1, end))
                    continue;
                const uint32_t kind = U32(e + 4) & 7;
                size_t size = U32(e + 8), at = U32(e + 12);
                if (from >= size)
                    return out;
                size = std::min(size - from, most);
                if (kind == 0)
                {
                    at = (at >> 1 & ~size_t(1)) + from;
                    if (at + size <= m_nrm.size())
                        out.assign(m_nrm.begin() + ptrdiff_t(at), m_nrm.begin() + ptrdiff_t(at + size));
                }
                else if (kind == 2 || kind == 4)
                    packed::Unpack(m_path.string() + (kind == 2 ? ".vrm.bin" : ".tpm.bin"), out, at + from, size);
                if (out.size() != size)
                    out.clear();
                return out;
            }
            return out;
        }
        // A model's description: found by the name in it.
        Bytes Object(const std::string& name) const
        {
            const std::string find = "%" + name + ".msh_main";   // the whole name
            const auto at = std::search(m_nrm.begin(), m_nrm.end(), find.begin(), find.end());
            const ptrdiff_t start = at - m_nrm.begin() + 1 - 0xE4;
            if (at == m_nrm.end() || start < 0)
                return {};
            return Bytes(m_nrm.begin() + start, m_nrm.begin() + std::min<ptrdiff_t>(start + 0x1000, ptrdiff_t(m_nrm.size())));
        }

    private:
        bool Ends(size_t name, const std::string& end) const
        {
            size_t n = name;
            while (n < m_nrm.size() && m_nrm[n])
                n++;
            if (n - name < end.size())
                return false;
            for (size_t i = 0; i < end.size(); i++)
                if (std::tolower(m_nrm[n - end.size() + i]) != end[i])
                    return false;
            return true;
        }
        fs::path m_path;
        Bytes m_nrm;
    };

    // ---- Models ----
    struct Vertex { float u = 0, v = 0, x = 0, y = 0, z = 0, nx = 0, ny = 0, nz = 0; };   // x out of the front, y to its left, z up
    struct Part
    {
        std::vector<Vertex> verts;
        std::vector<uint16_t> tris;
        int sheet = 0;
    };
    // The game's: x to its left, y up, z out of the front. pieces: which of the model's to take (a bit
    // for each). Its description: the number of vertices at 0x12C, of indices at 0x158, the bytes of
    // vertices at 0x15C, and from 0x240 on, 80 bytes for each piece: 4, how many indices, the first.
    // .vib: the vertices, then the indices; a vertex starts with its place.
    inline bool LoadPart(const Bytes& obj, const Bytes& vib, uint32_t pieces, int sheet, Part& out)
    {
        if (obj.size() < 0x400)
            return false;
        const size_t nv = U32(&obj[0x12C]), ni = U32(&obj[0x158]), vb = U32(&obj[0x15C]);
        if (!nv || nv > 65535 || !ni || vb > vib.size() || vib.size() - vb < ni * 2)
            return false;
        const size_t wide = vb / nv;
        if (wide != 64 && wide != 32)
            return false;
        out = {};
        out.sheet = sheet;
        for (size_t i = 0; i < nv; i++)
        {
            const uint8_t* p = &vib[i * wide];
            Vertex v;
            v.y = F32(p), v.z = F32(p + 4), v.x = F32(p + 8);
            v.u = wide == 64 ? F32(p + 56) : F16(p + 20), v.v = wide == 64 ? F32(p + 60) : F16(p + 22);
            out.verts.push_back(v);
        }
        for (uint32_t s = 0; s < 8; s++)
        {
            const uint8_t* e = &obj[0x240 + s * 0x50];
            const size_t n = U32(e + 4), first = U32(e + 8);
            if (U32(e) != 4)
                break;
            for (size_t i = first; pieces >> s & 1 && i + 2 < std::min(first + n, ni); i += 3)
            {
                const uint32_t t[3] = { U16(&vib[vb + i * 2]), U16(&vib[vb + i * 2 + 2]), U16(&vib[vb + i * 2 + 4]) };
                if (t[0] < nv && t[1] < nv && t[2] < nv)
                    out.tris.insert(out.tris.end(), { uint16_t(t[0]), uint16_t(t[1]), uint16_t(t[2]) });
            }
        }
        return !out.tris.empty();
    }
    // Which way each vertex faces: from the triangles round its place.
    inline void Face(Part& p)
    {
        using Key = std::array<int, 3>;
        auto key = [](const Vertex& v) { return Key{ int(std::lround(v.x * 20000)), int(std::lround(v.y * 20000)), int(std::lround(v.z * 20000)) }; };
        std::map<Key, std::array<float, 3>> sum;
        float out = 0, mid[3] = {};
        for (uint16_t t : p.tris)
            mid[0] += p.verts[t].x, mid[1] += p.verts[t].y, mid[2] += p.verts[t].z;
        for (float& m : mid)
            m /= float(std::max<size_t>(1, p.tris.size()));
        for (size_t i = 0; i + 2 < p.tris.size(); i += 3)
        {
            const Vertex &a = p.verts[p.tris[i]], &b = p.verts[p.tris[i + 1]], &c = p.verts[p.tris[i + 2]];
            const float ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z, vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
            const float n[3] = { uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx };
            out += n[0] * (a.x - mid[0]) + n[1] * (a.y - mid[1]) + n[2] * (a.z - mid[2]);
            for (const Vertex* v : { &a, &b, &c })
                for (size_t k = 0; k < 3; k++)
                    sum[key(*v)][k] += n[k];
        }
        for (Vertex& v : p.verts)
        {
            const auto at = sum.find(key(v));
            if (at == sum.end())
                continue;
            const auto& n = at->second;
            const float len = std::max(1e-12f, std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2])) * (out < 0 ? -1.0f : 1.0f);
            v.nx = n[0] / len, v.ny = n[1] / len, v.nz = n[2] / len;
        }
    }
}
