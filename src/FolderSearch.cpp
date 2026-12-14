#include <windows.h>
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "FolderSearch.h"

namespace fs = std::filesystem;

struct FolderEntry {
    std::wstring path;
    bool git;
};

struct FolderScan {
    std::wstring paths;
    fs::path base;
    long depth;
    std::vector<FolderEntry> folders;
    bool incomplete = false;
    std::atomic<bool> ready{false};
    std::atomic<unsigned> refs{2};
};

static bool PathLess(const std::wstring& a, const std::wstring& b)
{
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_LESS_THAN;
}

static std::wstring ExtendedPath(const fs::path& path)
{
    const auto& name = path.native();
    if (name.starts_with(LR"(\\?\)")) {
        return name;
    }
    return name.starts_with(LR"(\\)") ? LR"(\\?\UNC\)" + name.substr(2) : LR"(\\?\)" + name;
}

static void ScanFolders(FolderScan& scan)
{
    std::set<std::wstring, decltype(&PathLess)> roots(PathLess);
    size_t start = 0;
    while (start < scan.paths.size()) {
        const size_t end = scan.paths.find(L'|', start);
        const auto part = scan.paths.substr(start, end - start);
        const size_t first = part.find_first_not_of(L" \t\"");
        if (first != std::wstring::npos) {
            const auto raw = part.substr(first, part.find_last_not_of(L" \t\"") - first + 1);
            const DWORD length = ExpandEnvironmentStringsW(raw.c_str(), nullptr, 0);
            std::wstring expanded(length, L'\0');
            const DWORD written = ExpandEnvironmentStringsW(raw.c_str(), expanded.data(), length);
            if (written && written <= length && written > 1) {
                expanded.resize(written - 1);
                auto root = (scan.base / expanded).lexically_normal();
                if (root.is_absolute()) {
                    if (!root.has_filename() && root.has_relative_path()) {
                        root = root.parent_path();
                    }
                    roots.insert(root.native());
                } else {
                    scan.incomplete = true;
                }
            } else {
                scan.incomplete = true;
            }
        }
        if (end == std::wstring::npos) {
            break;
        }
        start = end + 1;
    }

    // All roots share a breadth-first traversal. An overlapping root gets its
    // full depth budget even when it is also a result under another root.
    std::set<std::wstring, decltype(&PathLess)> seen(PathLess);
    std::vector<std::wstring> level(roots.begin(), roots.end());
    for (long depth = 0; depth < scan.depth && !level.empty(); ++depth) {
        std::vector<std::wstring> next;
        for (const auto& dir : level) {
            if (scan.refs == 1) {
                return;
            }
            WIN32_FIND_DATAW data{};
            const auto pattern = ExtendedPath(fs::path(dir) / L"*");
            HANDLE find = FindFirstFileW(pattern.c_str(), &data);
            if (find == INVALID_HANDLE_VALUE) {
                if (GetLastError() != ERROR_FILE_NOT_FOUND) {
                    scan.incomplete = true;
                }
                continue;
            }
            const std::unique_ptr<void, decltype(&FindClose)> handle(find, FindClose);
            do {
                if (scan.refs == 1) {
                    return;
                }
                if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
                    (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
                    !wcscmp(data.cFileName, L".") || !wcscmp(data.cFileName, L"..") ||
                    !_wcsicmp(data.cFileName, L".git")) {
                    continue;
                }
                const auto child = fs::path(dir) / data.cFileName;
                if (!seen.insert(child.native()).second) {
                    continue;
                }
                const auto marker = ExtendedPath(child / L".git");
                scan.folders.push_back({child.native(), GetFileAttributesW(marker.c_str()) != INVALID_FILE_ATTRIBUTES});
                if (depth + 1 < scan.depth && !roots.count(child.native())) {
                    next.push_back(child.native());
                }
            } while (FindNextFileW(find, &data));
            if (GetLastError() != ERROR_NO_MORE_FILES) {
                scan.incomplete = true;
            }
        }
        level.swap(next);
    }
    std::sort(scan.folders.begin(), scan.folders.end(), [](const FolderEntry& a, const FolderEntry& b) {
        return a.git != b.git ? a.git : PathLess(a.path, b.path);
    });
}

static void CALLBACK RunFolderScan(PTP_CALLBACK_INSTANCE, void* context)
{
    auto* scan = static_cast<FolderScan*>(context);
    try {
        ScanFolders(*scan);
    } catch (...) {
        scan->incomplete = true;
    }
    scan->ready = true;
    FolderScanRelease(scan);
}

FolderScan* FolderScanStart(const wchar_t* paths, const wchar_t* base, long depth)
{
    try {
        auto scan = std::make_unique<FolderScan>();
        scan->paths = paths;
        scan->base = base;
        scan->depth = depth > 0 ? depth : 3;
        if (TrySubmitThreadpoolCallback(RunFolderScan, scan.get(), nullptr)) {
            return scan.release();
        }
    } catch (...) {
        // Never propagate an exception through the C dialog procedure.
    }
    return nullptr;
}

bool FolderScanReady(const FolderScan* scan) { return scan->ready.load(); }
size_t FolderScanCount(const FolderScan* scan) { return scan->folders.size(); }
const wchar_t* FolderScanPath(const FolderScan* scan, size_t index) { return scan->folders[index].path.c_str(); }
bool FolderScanIncomplete(const FolderScan* scan) { return scan->incomplete; }

void FolderScanRelease(FolderScan* scan)
{
    if (--scan->refs == 0) {
        delete scan;
    }
}
