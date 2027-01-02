// Disk space clean-up for the launcher. Once the game has prepared itself, what it made on the
// way (the C++ and object files in compiler\work) is only needed to prepare it again, and is
// made afresh then.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace dtr::maintenance
{
    namespace fs = std::filesystem;

    struct Part
    {
        std::wstring what;
        std::vector<fs::path> paths;   // files or folders to delete
        uint64_t bytes = 0;
    };

    inline uint64_t SizeOf(const fs::path& p)
    {
        std::error_code ec;
        if (fs::is_regular_file(p, ec))
            return fs::file_size(p, ec);
        uint64_t total = 0;
        for (fs::recursive_directory_iterator it(p, fs::directory_options::skip_permission_denied, ec), end;
             it != end; it.increment(ec))
            if (it->is_regular_file(ec))
                total += it->file_size(ec);
        return total;
    }

    // What preparing the game left behind.
    inline Part Leftovers(const fs::path& dir)
    {
        Part part{ L"Leftovers from preparing the game (compiler\\work)" };
        std::error_code ec;
        const fs::path work = dir / L"compiler" / L"work";
        if (fs::is_directory(work, ec))
        {
            part.bytes = SizeOf(work);
            part.paths.push_back(work);
        }
        return part;
    }

    // Version 0.2.1's programs, kept by an update from it (tools\build.py) for "Go back to version 0.2.1". Its saves
    // are in game\hdd, not in here.
    inline Part OldVersion(const fs::path& repo)
    {
        Part part{ L"Version 0.2.1 (going back to it will need a rebuild then)" };
        std::error_code ec;
        if (!repo.empty())
            for (const wchar_t* name : { L"old-0.2.1", L"old-0.2.1-tu1" })
                if (fs::is_directory(repo / name, ec))
                {
                    part.bytes += SizeOf(repo / name);
                    part.paths.push_back(repo / name);
                }
        return part;
    }

    // Deletes a part; false if something couldn't be deleted (in use).
    inline bool Delete(const Part& part)
    {
        bool ok = true;
        for (const auto& p : part.paths)
        {
            std::error_code ec;
            fs::remove_all(p, ec);
            if (ec)
                ok = false;
        }
        return ok;
    }

    inline std::wstring Size(uint64_t bytes)
    {
        wchar_t text[32];
        if (bytes >= (1ull << 30))
            swprintf(text, 32, L"%.1f GB", bytes / double(1ull << 30));
        else
            swprintf(text, 32, L"%.0f MB", bytes / double(1ull << 20));
        return text;
    }
}
