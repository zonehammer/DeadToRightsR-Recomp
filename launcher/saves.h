// The player's own things in both versions of this game: saves, achievements, unlocked DLC and
// settings, found, read and carried over, for the launcher and Setup.
//
// This version:  hdd\hdd\Content\<player>\4E4D07F5\00000001\<save>, its names in .content;
//                DLC in hdd\hdd\Content\0000000000000000\4E4D07F5\00000002; hdd\achievements.bin.
// Version 0.2.1: hdd\content\4E4D07F5\0000000[1|2]\<name> with <name>.name (UTF-16); hdd\achievements.ini.
// Xenia keeps the same saves under content\<profile id>.
#pragma once
#include "extras.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>

namespace dtr::saves
{
    namespace fs = std::filesystem;

    constexpr const wchar_t* kPlayer = L"E000000000000001";
    inline fs::path PlayerFolder(const fs::path& hdd) { return hdd / L"hdd" / L"Content" / kPlayer; }
    inline fs::path SaveFolder(const fs::path& hdd) { return PlayerFolder(hdd) / L"4E4D07F5" / L"00000001"; }
    inline fs::path OldSaves(const fs::path& hdd) { return hdd / L"content" / L"4E4D07F5" / L"00000001"; }

    inline bool SameName(const fs::path& p, const wchar_t* name) { return _wcsicmp(p.filename().c_str(), name) == 0; }

    inline bool Any(const fs::path& dir)
    {
        std::error_code ec;
        return fs::is_directory(dir, ec) && !fs::is_empty(dir, ec);
    }

    // Dead to Rights Retribution's save folder: 4E4D07F5\00000001 with something in it.
    inline bool IsSaveDir(const fs::path& dir)
    {
        return SameName(dir, L"00000001") && SameName(dir.parent_path(), L"4E4D07F5") && Any(dir);
    }

    // The save folder in `dir` or up to 8 levels below it.
    inline fs::path Find(const fs::path& dir)
    {
        std::error_code ec;
        if (IsSaveDir(dir))
            return dir;
        for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
             it != end; it.increment(ec))
        {
            if (it.depth() > 8)
            {
                it.disable_recursion_pending();
                continue;
            }
            if (it->is_directory(ec) && IsSaveDir(it->path()))
                return it->path();
        }
        return {};
    }

    // When the newest save in a save folder was written; the smallest time if there is none.
    inline fs::file_time_type Newest(const fs::path& saves)
    {
        std::error_code ec;
        fs::file_time_type newest = fs::file_time_type::min();
        for (fs::recursive_directory_iterator it(saves, ec), end; it != end && !ec; it.increment(ec))
            if (it->is_regular_file(ec) && it->path().filename() != L".content" && it->path().extension() != L".name")
                newest = std::max(newest, it->last_write_time(ec));
        return newest;
    }

    // A <name>.name file's text, for a .content file.
    inline std::string ReadName(const fs::path& folder)
    {
        std::ifstream name(folder.wstring() + L".name", std::ios::binary);
        std::string shown;
        for (char c[2]; name.read(c, 2);)
            shown += c[1] || uint8_t(c[0]) < 32 || uint8_t(c[0]) > 126 ? '_' : c[0];
        return shown;
    }

    inline void WriteName(const fs::path& folder, const std::string& shown)
    {
        std::ofstream name(folder.wstring() + L".name", std::ios::binary | std::ios::trunc);
        for (char c : shown)
            name.put(c).put(0);
    }

    // The two names in a folder's .content: for people, then the package's own.
    inline bool ReadContent(const fs::path& folder, std::string& shown, std::string& own)
    {
        std::ifstream names(folder / L".content");
        const bool ok = std::getline(names, shown) && std::getline(names, own) && !own.empty();
        for (std::string* s : { &shown, &own })
            while (!s->empty() && s->back() == '\r')
                s->pop_back();
        return ok && own.find_first_of("\\/:") == std::string::npos && own.find_first_not_of(". ") != std::string::npos;
    }

    // Each save with the .content file this version finds it by.
    inline bool CopySaves(const fs::path& saves, const fs::path& target)
    {
        std::error_code ec;
        bool any = false;
        for (fs::directory_iterator it(saves, ec), end; it != end && !ec; it.increment(ec))
        {
            if (!it->is_directory())
                continue;
            const fs::path from = it->path();
            const std::string file = from.filename().string();
            std::string shown;
            if (!fs::exists(from / L".content"))
                if (shown = ReadName(from); shown.empty())
                    shown = file;
            std::error_code bad;
            const fs::path to = target / from.filename();
            fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::overwrite_existing, bad);
            if (bad)
                return false;
            if (!shown.empty())
                std::ofstream(to / L".content", std::ios::binary) << shown << "\n" << file << "\n";
            any = true;
        }
        return any && !ec;
    }

    // Each save as 0.2.1 keeps it.
    inline bool CopySavesBack(const fs::path& saves, const fs::path& target)
    {
        std::error_code ec;
        bool any = false;
        for (fs::directory_iterator it(saves, ec), end; it != end && !ec; it.increment(ec))
        {
            std::string shown, own;
            if (!it->is_directory() || !ReadContent(it->path(), shown, own))
                continue;
            std::error_code bad;
            const fs::path to = target / own;
            fs::copy(it->path(), to, fs::copy_options::recursive | fs::copy_options::overwrite_existing, bad);
            if (bad)
                return false;
            fs::remove(to / L".content", bad);
            WriteName(to, shown);
            any = true;
        }
        return any && !ec;
    }

    // A folder whose files take no more room on the same drive: hard links, or copies where those don't work.
    inline bool LinkTree(const fs::path& from, const fs::path& to)
    {
        std::error_code ec;
        fs::create_directories(to, ec);
        for (fs::recursive_directory_iterator it(from, ec), end; it != end && !ec; it.increment(ec))
        {
            const fs::path target = to / it->path().lexically_relative(from);
            std::error_code bad;
            if (it->is_directory())
                fs::create_directories(target, bad);
            else if (it->path().filename() != L".content")
            {
                fs::create_hard_link(it->path(), target, bad);
                if (bad)
                {
                    bad.clear();
                    fs::copy_file(it->path(), target, fs::copy_options::overwrite_existing, bad);
                }
            }
            if (bad)
                return false;
        }
        return !ec;
    }

    // DLC unpacked by 0.2.1 (beside its saves), if it isn't here yet. Whether anything was added.
    inline bool CopyDlc(const fs::path& saves, const fs::path& hdd)
    {
        std::error_code ec;
        bool any = false;
        for (fs::directory_iterator it(saves.parent_path() / L"00000002", ec), end; it != end && !ec; it.increment(ec))
        {
            std::error_code bad;
            if (!it->is_directory() || !fs::exists(it->path().wstring() + L".name", bad))
                continue;
            const std::string own = it->path().filename().string();
            std::string shown = ReadName(it->path());
            if (shown.empty())
                shown = own;
            std::string folder = shown;
            for (char& c : folder)
                if (std::strchr("\\/:*?\"<>|", c))
                    c = '_';
            const fs::path to = dtr::extras::DlcFolder(hdd) / folder, part = to.wstring() + L".part";
            if (fs::exists(to, bad))
                continue;
            fs::create_directories(to.parent_path(), bad);
            fs::remove_all(part, bad);
            if (!LinkTree(it->path(), part))
                continue;
            std::ofstream(part / L".content", std::ios::binary) << shown << "\n" << own << "\n";
            bad.clear();
            fs::rename(part, to, bad);
            any |= !bad;
        }
        return any;
    }

    // The DLC here, for a 0.2.1 that hasn't got it.
    inline void CopyDlcBack(const fs::path& hdd, const fs::path& oldHdd)
    {
        std::error_code ec;
        const fs::path target = oldHdd / L"content" / L"4E4D07F5" / L"00000002";
        for (fs::directory_iterator it(dtr::extras::DlcFolder(hdd), ec), end; it != end && !ec; it.increment(ec))
        {
            std::string shown, own;
            std::error_code bad;
            if (!it->is_directory() || !ReadContent(it->path(), shown, own) || fs::exists(target / own, bad))
                continue;
            fs::create_directories(target, bad);
            const fs::path part = target / (own + ".part");
            fs::remove_all(part, bad);
            if (!LinkTree(it->path(), part))
                continue;
            bad.clear();
            fs::rename(part, target / own, bad);
            if (!bad)
                WriteName(target / own, shown);
        }
    }

    using Unlocks = std::map<uint32_t, uint64_t>;   // achievement, when (Unix seconds)
    struct Unlock { uint32_t id, unused; uint64_t time; };
    static_assert(sizeof(Unlock) == 16);

    // achievements.bin, or achievements.ini ("id = time  # name").
    inline void ReadAchievements(const fs::path& from, Unlocks& all)
    {
        if (from.extension() == L".bin")
        {
            std::ifstream in(from, std::ios::binary);
            for (Unlock u; in.read(reinterpret_cast<char*>(&u), sizeof u);)
                all.emplace(u.id, u.time);
            return;
        }
        std::ifstream in(from);
        for (std::string line; std::getline(in, line);)
        {
            const size_t eq = line.find('=');
            const int id = std::atoi(line.c_str());   // 0 for a comment
            if (eq == std::string::npos || id <= 0)
                continue;
            if (const uint64_t time = std::strtoull(line.c_str() + eq + 1, nullptr, 10))
                all.emplace(uint32_t(id), time);
        }
    }

    // Adds what `from` has unlocked to this version's; what is unlocked here stays.
    inline bool CopyAchievements(const fs::path& from, const fs::path& hdd)
    {
        Unlocks all;
        const fs::path to = hdd / L"achievements.bin";
        ReadAchievements(to, all);
        ReadAchievements(from, all);
        std::ofstream out(to, std::ios::binary | std::ios::trunc);
        for (auto& [id, time] : all)
        {
            const Unlock u{ id, 0, time };
            out.write(reinterpret_cast<const char*>(&u), sizeof u);
        }
        return bool(out);
    }

    // The same for 0.2.1's: new lines at the end, its own stay as they are.
    inline bool CopyAchievementsBack(const fs::path& hdd, const fs::path& oldHdd)
    {
        Unlocks there, here;
        const fs::path to = oldHdd / L"achievements.ini";
        ReadAchievements(to, there);
        ReadAchievements(hdd / L"achievements.bin", here);
        std::error_code ec;
        const bool fresh = !fs::exists(to, ec);
        std::ofstream out(to, std::ios::app);
        if (fresh)
            out << "# Dead to Rights Retribution Recomp achievements: id = unlock time (Unix seconds). Delete a line to re-lock it.\n";
        for (auto& [id, time] : here)
            if (!there.count(id))
                out << "\n" << id << " = " << time;
        out << "\n";
        return bool(out);
    }

    enum class Carried { Nothing, Kept, Copied, Failed };   // Kept: the other version's saves are newer

    // The saves in `target` go to <hdd>\save-backups first.
    inline bool KeepCopy(const fs::path& target, const fs::path& hdd, const std::wstring& stamp)
    {
        if (!Any(target))
            return true;
        std::error_code ec;
        const fs::path keep = hdd / L"save-backups" / (L"before-version-change-" + stamp) / L"4E4D07F5" / L"00000001";
        fs::create_directories(keep.parent_path(), ec);
        fs::copy(target, keep, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        return !ec;
    }

    // From 0.2.1's hdd folder to this version's. The newer saves win; the ones replaced are kept.
    inline Carried FromOld(const fs::path& oldHdd, const fs::path& hdd, const std::wstring& stamp)
    {
        std::error_code ec;
        const fs::path from = OldSaves(oldHdd), to = SaveFolder(hdd);
        fs::create_directories(hdd, ec);
        CopyDlc(from, hdd);
        if (fs::exists(oldHdd / L"achievements.ini", ec) && !CopyAchievements(oldHdd / L"achievements.ini", hdd))
            return Carried::Failed;
        if (!Any(from))
            return Carried::Nothing;
        if (Any(to) && Newest(to) >= Newest(from))
            return Carried::Kept;
        if (!KeepCopy(to, hdd, stamp))
            return Carried::Failed;
        fs::create_directories(to, ec);
        return CopySaves(from, to) ? Carried::Copied : Carried::Failed;
    }

    // And back.
    inline Carried ToOld(const fs::path& hdd, const fs::path& oldHdd, const std::wstring& stamp)
    {
        std::error_code ec;
        const fs::path from = SaveFolder(hdd), to = OldSaves(oldHdd);
        fs::create_directories(oldHdd, ec);
        CopyDlcBack(hdd, oldHdd);
        if (fs::exists(hdd / L"achievements.bin", ec) && !CopyAchievementsBack(hdd, oldHdd))
            return Carried::Failed;
        if (!Any(from))
            return Carried::Nothing;
        if (Any(to) && Newest(to) >= Newest(from))
            return Carried::Kept;
        if (!KeepCopy(to, oldHdd, stamp))
            return Carried::Failed;
        fs::create_directories(to, ec);
        return CopySavesBack(from, to) ? Carried::Copied : Carried::Failed;
    }
}
