#include <windows.h>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include "../src/FolderSearch.h"

namespace fs = std::filesystem;

int main()
{
    const auto base = fs::temp_directory_path() / (L"np3-folders-" + std::to_wstring(GetCurrentProcessId()));
    if (!fs::create_directory(base)) {
        return 1;
    }
    fs::create_directories(base / L"A/plain/nested/deep/end");
    fs::create_directories(base / L"A/zeta/.git/objects");
    fs::create_directories(base / L"B/中文 项目");
    std::ofstream(base / L"B/中文 项目/.git") << "gitdir: elsewhere";
    std::ofstream(base / L"A/file.txt") << "ignored";
    SetEnvironmentVariableW(L"NP3_FOLDER_TEST", (base / L"B").c_str());
    auto run = [&](const wchar_t* paths, long depth, bool incomplete = false) {
        auto* scan = FolderScanStart(paths, base.c_str(), depth);
        assert(scan);
        for (int i = 0; i < 5000 && !FolderScanReady(scan); ++i) {
            Sleep(1);
        }
        assert(FolderScanReady(scan));
        assert(FolderScanIncomplete(scan) == incomplete);
        std::vector<std::wstring> result;
        for (size_t i = 0; i < FolderScanCount(scan); ++i) {
            result.push_back(fs::path(FolderScanPath(scan, i)).lexically_relative(base).generic_wstring());
        }
        FolderScanRelease(scan);
        return result;
    };
    assert((run(L" A |%NP3_FOLDER_TEST%||a\\", 1) ==
        std::vector<std::wstring>{L"A/zeta", L"B/中文 项目", L"A/plain"}));
    assert(run(L"A", 2).size() == 3);
    assert(run(L"A", 0).size() == 4);
    assert(run(L"A|A/plain", 3).size() == 5);
    assert(run(L"missing|A", 1, true).size() == 2);
    assert(run(L" | ", 1).empty());
    fs::remove_all(base);
}
