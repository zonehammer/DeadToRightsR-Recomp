// The player's own Title Update and DLC files, for Setup and the launcher: telling
// them apart, and unpacking DLC to where the game looks for it.
//
// DLC goes in hdd/hdd/Content/0000000000000000/4E4D07F5/00000002, one folder per package with its
// names in .content; the game lists that folder when it starts. A title update goes in assets,
// beside the disc's files, and the next start builds the game's code with it.
#pragma once
#include "stfs.h"

#include <algorithm>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace dtr::extras
{
    namespace fs = std::filesystem;

    enum class Kind { Unusable, TitleUpdate, Dlc };

    struct File
    {
        fs::path path;
        Kind kind = Kind::Unusable;
        std::wstring name;   // for people: the package's own name, else the file's
        std::wstring why;    // why it's unusable
    };

    inline std::wstring Wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }

    inline File Identify(const fs::path& path)
    {
        File f;
        f.path = path;
        f.name = path.filename().wstring();
        char head[4] = {};
        std::ifstream(path, std::ios::binary).read(head, 4);
        if (!std::memcmp(head, "PK\3\4", 4))
        {
            f.kind = Kind::TitleUpdate;   // a zip can only be that; title_update.py looks inside
            return f;
        }
        dtr::stfs::Reader package(path);
        const auto& info = package.Info();
        char text[96];
        if (!package.Ok())
            f.why = Wide(info.error);
        else if (info.titleId != 0x4E4D07F5)
        {
            std::snprintf(text, sizeof text, "it's for another game (title ID %08X)", info.titleId);
            f.why = Wide(text);
        }
        else if (info.contentType == 0x000B0000)
        {
            f.kind = Kind::TitleUpdate;
            f.name = L"Title Update";
        }
        else if (info.contentType == 0x00000002)
        {
            f.kind = Kind::Dlc;
            if (!info.displayName.empty())
                f.name.assign(info.displayName.begin(), info.displayName.end());
        }
        else
        {
            std::snprintf(text, sizeof text, "it isn't DLC or a title update (content type %08X)", info.contentType);
            f.why = Wide(text);
        }
        return f;
    }

    // Every player's content is here, one folder per package. .content: its name for people, then the package's own.
    inline fs::path DlcFolder(const fs::path& hdd)
    {
        return hdd / L"hdd" / L"Content" / L"0000000000000000" / L"4E4D07F5" / L"00000002";
    }

    // Unpacks a DLC package. False with f.why set if it can't.
    inline bool AddDlc(File& f, const fs::path& hdd)
    {
        std::error_code ec;
        const std::string own = f.path.filename().string();
        dtr::stfs::Reader package(f.path);
        // Added before, in a folder of any name: put back in the same one.
        fs::path to = DlcFolder(hdd) / f.path.filename();
        for (fs::directory_iterator it(DlcFolder(hdd), ec), end; it != end && !ec; it.increment(ec))
        {
            std::ifstream names(it->path() / L".content");
            std::string shown, file;
            if (std::getline(names, shown) && std::getline(names, file) && file == own)
                to = it->path();
        }
        const fs::path part = to.wstring() + L".part";
        fs::remove_all(part, ec);
        if (!package.Ok() || !package.ExtractTo(part))
        {
            f.why = Wide(package.Info().error);
            fs::remove_all(part, ec);
            return false;
        }
        std::string shown;
        for (char16_t c : package.Info().displayName)
            shown += c >= 32 && c < 127 ? char(c) : '_';
        std::ofstream(part / L".content", std::ios::binary) << (shown.empty() ? own : shown) << "\n" << own << "\n";
        fs::remove_all(to, ec);
        fs::rename(part, to, ec);
        if (ec)
            f.why = L"its files are in use (is the game running?)";
        return !ec;
    }

    inline bool HasTitleUpdate(const fs::path& assets)
    {
        std::error_code ec;
        for (fs::directory_iterator it(assets, ec), end; it != end && !ec; it.increment(ec))
            if (it->path().filename().wstring().rfind(L"TU_", 0) == 0)
                return true;
        return false;
    }

    // The package beside the disc's files, under a name the game looks for.
    inline bool AddTitleUpdate(File& f, const fs::path& assets)
    {
        char head[2] = {};
        std::ifstream(f.path, std::ios::binary).read(head, 2);
        if (head[0] == 'P' && head[1] == 'K')
        {
            f.why = L"it's in a zip: unzip it first, then add the file inside";
            return false;
        }
        if (assets.empty())
        {
            f.why = L"the game's files weren't found";
            return false;
        }
        std::error_code ec;
        std::wstring name = f.path.filename().wstring();
        if (name.rfind(L"TU_", 0) != 0)
            name = L"TU_" + name;
        if (!fs::equivalent(f.path, assets / name, ec))
        {
            ec.clear();
            fs::copy_file(f.path, assets / name, fs::copy_options::overwrite_existing, ec);
        }
        if (ec)
            f.why = L"it couldn't be copied to the assets folder";
        return !ec;
    }
}
