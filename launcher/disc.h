// Copying the player's disc to the assets folder, for Setup: from a disc image (.iso, the XDVDFS
// file system) or a folder somebody has extracted already.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace dtr::disc
{
    namespace fs = std::filesystem;
    using Progress = std::function<void(uint64_t done, uint64_t total)>;   // may throw to stop

    struct Entry { std::wstring path; uint64_t at; uint64_t size; };

    constexpr uint64_t kSector = 2048;

    inline uint32_t Le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }

    inline void Walk(std::ifstream& f, uint64_t base, uint32_t sector, uint32_t size, const std::wstring& path,
                     std::vector<Entry>& out, int depth = 0)
    {
        if (!size || size > (64u << 20) || depth > 16)
            return;
        std::vector<uint8_t> data(size);
        f.clear();
        f.seekg(std::streamoff(base + sector * kSector));
        if (!f.read(reinterpret_cast<char*>(data.data()), size))
            return;
        std::vector<uint32_t> stack{ 0 };
        std::set<uint32_t> seen;
        while (!stack.empty())
        {
            const uint32_t o = stack.back();
            stack.pop_back();
            if (size_t(o) + 14 > data.size() || !seen.insert(o).second)
                continue;
            const uint8_t* e = &data[o];
            const uint32_t left = e[0] | e[1] << 8, right = e[2] | e[3] << 8, start = Le32(e + 4), bytes = Le32(e + 8);
            const uint8_t attributes = e[12], length = e[13];
            if ((left == 0xFFFF && right == 0xFFFF) || size_t(o) + 14 + length > data.size())
                continue;
            std::wstring name(e + 14, e + 14 + length);
            // a name can't lead out of the folder
            if (!name.empty() && name != L"." && name != L".." && name.find_first_of(L"\\/:") == std::wstring::npos)
            {
                const std::wstring p = path.empty() ? name : path + L"\\" + name;
                if (attributes & 0x10)
                    Walk(f, base, start, bytes, p, out, depth + 1);
                else
                    out.push_back({ p, base + start * kSector, bytes });
            }
            if (left) stack.push_back(left * 4);
            if (right) stack.push_back(right * 4);
        }
    }

    // The folder with default.xex: the one given, or one or two levels below it.
    inline fs::path FindGame(const fs::path& folder)
    {
        std::error_code ec;
        if (fs::exists(folder / L"default.xex", ec))
            return folder;
        fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end;
        for (; it != end && !ec; it.increment(ec))
        {
            if (it.depth() >= 2)
                it.disable_recursion_pending();
            if (_wcsicmp(it->path().filename().c_str(), L"default.xex") == 0)
                return it->path().parent_path();
        }
        return {};
    }

    // Empty if `assets` has this game, else why not.
    inline std::wstring Check(const fs::path& assets)
    {
        std::ifstream f(assets / L"default.xex", std::ios::binary);
        std::vector<uint8_t> xex(0x10000);
        f.read(reinterpret_cast<char*>(xex.data()), std::streamsize(xex.size()));
        const size_t size = size_t(f.gcount());
        auto be = [&](size_t at) -> uint32_t {
            return at + 4 <= size ? uint32_t(xex[at]) << 24 | xex[at + 1] << 16 | xex[at + 2] << 8 | xex[at + 3] : 0;
        };
        if (be(0) != 0x58455832)
            return L"default.xex isn't a game program.";
        for (uint32_t i = 0, n = std::min(be(20), 64u); i < n; i++)
            if (be(24 + i * 8) == 0x40006)
                return be(size_t(be(28 + i * 8)) + 12) == 0x4E4D07F5 ? L"" : L"That's a different game, not Dead to Rights: Retribution.";
        return L"default.xex has no title ID.";
    }

    // The console's own update isn't part of the game.
    inline bool Wanted(const std::wstring& path) { return _wcsnicmp(path.c_str(), L"$SystemUpdate", 13) != 0; }

    // With `link`, large files of an extracted disc become hard links where the drive can (nothing writes to them).
    // Copies the disc to `to`; files that are there whole are kept, so a stopped copy goes on. Empty, or why not.
    inline std::wstring Copy(const fs::path& from, const fs::path& to, const Progress& progress, bool link = false)
    {
        std::error_code ec;
        std::vector<Entry> files;
        std::ifstream image;
        fs::path folder;
        if (fs::is_directory(from, ec))
        {
            folder = FindGame(from);
            if (folder.empty())
                return L"There's no default.xex in that folder (or one or two levels below it). Choose the folder of your "
                       L"extracted disc: the one with default.xex.";
            if (fs::equivalent(folder, to, ec))
                return {};
            for (fs::recursive_directory_iterator it(folder, ec), end; it != end && !ec; it.increment(ec))
                if (it->is_regular_file(ec))
                    files.push_back({ it->path().lexically_relative(folder).wstring(), 0, it->file_size(ec) });
        }
        else
        {
            image.open(from, std::ios::binary);
            if (!image)
                return L"The disc image can't be opened.";
            bool found = false;
            for (uint64_t base : { 0ull, 0xFD90000ull, 0x2080000ull, 0x18300000ull })
            {
                uint8_t head[28] = {};
                image.clear();
                image.seekg(std::streamoff(base + 32 * kSector));
                if (!image.read(reinterpret_cast<char*>(head), sizeof head) || std::memcmp(head, "MICROSOFT*XBOX*MEDIA", 20))
                    continue;
                Walk(image, base, Le32(head + 20), Le32(head + 24), L"", files);
                found = true;
                break;
            }
            if (!found)
                return L"That file isn't a disc image of this game's kind.";
        }
        std::erase_if(files, [](const Entry& e) { return !Wanted(e.path); });
        if (std::none_of(files.begin(), files.end(), [](const Entry& e) { return _wcsicmp(e.path.c_str(), L"default.xex") == 0; }))
            return L"There's no default.xex on that disc.";
        // the program first: a wrong disc shows before the long copy
        std::stable_partition(files.begin(), files.end(), [](const Entry& e) { return _wcsicmp(e.path.c_str(), L"default.xex") == 0; });
        uint64_t total = 0, done = 0;
        for (const Entry& e : files)
            total += e.size;
        std::vector<char> buffer(4 << 20);
        for (const Entry& e : files)
        {
            const fs::path target = to / (_wcsicmp(e.path.c_str(), L"default.xex") == 0 ? L"default.xex" : e.path);
            ec.clear();
            if (fs::exists(target, ec) && fs::file_size(target, ec) == e.size)
            {
                progress(done += e.size, total);
                continue;
            }
            fs::create_directories(target.parent_path(), ec);
            const fs::path part = target.wstring() + L".part";
            if (link && !folder.empty() && e.size > (1u << 20))
            {
                fs::remove(target, ec);
                fs::create_hard_link(folder / e.path, target, ec);
                if (!ec)
                {
                    progress(done += e.size, total);
                    continue;
                }
                ec.clear();
            }
            std::ifstream single;
            std::ifstream& in = folder.empty() ? image : single;
            if (!folder.empty())
                single.open(folder / e.path, std::ios::binary);
            else
            {
                image.clear();
                image.seekg(std::streamoff(e.at));
            }
            std::ofstream out(part, std::ios::binary | std::ios::trunc);
            for (uint64_t left = e.size; left;)
            {
                const size_t n = size_t(std::min<uint64_t>(left, buffer.size()));
                if (!in.read(buffer.data(), std::streamsize(n)))
                    return L"Reading " + e.path + L" failed: the copy of the disc is damaged or incomplete.";
                if (!out.write(buffer.data(), std::streamsize(n)))
                    return L"Writing " + e.path + L" failed. Is the drive full?";
                left -= n;
                progress(done += n, total);
            }
            out.close();
            if (!out)
                return L"Writing " + e.path + L" failed. Is the drive full?";
            fs::rename(part, target, ec);
            if (ec)
                return L"Writing " + e.path + L" failed (is the game running?).";
            if (&e == &files.front())
                if (const std::wstring wrong = Check(to); !wrong.empty())
                    return wrong;
        }
        return {};
    }

}
