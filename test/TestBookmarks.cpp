#include <windows.h>
#include <shlwapi.h>
#include <strsafe.h>
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cwchar>
#include <map>

using DocPos = ptrdiff_t;
using DocLn = DocPos;
#define DOCPOSFMTW L"%ti"
#define COUNTOF(a) static_cast<int>(sizeof(a) / sizeof((a)[0]))
#define MRU_BMRK_SIZE 512
#define MARKER_NP3_OCCURRENCE 0
#define MARKER_NP3_1 1
#define MARKER_NP3_BOOKMARK 9
#define BOOKMARK_BITMASK() (1 << MARKER_NP3_BOOKMARK)
#define OCCURRENCE_MARKER_BITMASK() (BOOKMARK_BITMASK() - 1)
#define SC_WRAP_NONE 0
#define IS_VALID_HANDLE(handle) ((handle) && (handle) != INVALID_HANDLE_VALUE)
#define StrIsNotEmpty(text) ((text) && *(text))

static struct {
    int iSize = 1;
    LPCWSTR pszItems[1] = { L"bookmarks.txt" };
    int iEncoding[1] = {};
    DocPos iCaretPos[1] = {};
    DocPos iSelAnchPos[1] = {};
    bool bDirty[1] = {};
    LPWSTR pszBookMarks[1] = {};
} fileMRU;
using LPMRULIST = decltype(fileMRU)*;
static struct {
    HWND hwndEdit;
    LPMRULIST pFileMRU = &fileMRU;
    int fvCurFile;
    bool bIniFileFromScratch;
} Globals;
static struct {
    LPCWSTR CurrentFile = L"bookmarks.txt";
    LPCWSTR IniFile = L"";
    LPCWSTR IniFileDefault = L"";
    LPCWSTR WorkingDirectory = L"";
} Paths;
static struct {
    bool PreserveCaretPos = true;
} Settings;
static std::map<DocLn, int> markers;
static DocLn lastLine = 1000;
static bool logFile = false;
static bool multiSelection = false;

static size_t StringCchLen(LPCWSTR text, size_t capacity)
{
    size_t length = 0;
    assert(SUCCEEDED(StringCchLengthW(text, capacity, &length)));
    return length;
}
static size_t min_s(size_t a, size_t b) { return std::min(a, b); }
static LPCWSTR StrEnd(LPCWSTR text, int) { return text + wcslen(text); }
static DocLn Sci_GetLastDocLineNumber() { return lastLine; }
static DocLn SciCall_MarkerNext(DocLn line, int mask)
{
    for (auto it = markers.lower_bound(line); it != markers.end(); ++it) {
        if (it->second & mask) {
            return it->first;
        }
    }
    return -1;
}
static void SciCall_MarkerAdd(DocLn line, int marker) { markers[line] |= 1 << marker; }
static void SciCall_MarkerDeleteAll(int marker)
{
    for (auto it = markers.begin(); it != markers.end();) {
        it->second &= ~(1 << marker);
        if (!it->second) {
            it = markers.erase(it);
        } else {
            ++it;
        }
    }
}
static void EditClearAllOccurrenceMarkers(HWND) { SciCall_MarkerDeleteAll(MARKER_NP3_OCCURRENCE); }
static void SciCall_Cancel() {}
static void UpdateDocumentReadOnlyState() {}
static void SciCall_SetScrollWidth(int) {}
static void SciCall_SetXOffset(int) {}
static void FileVars_Apply(int*) {}
static void Sci_SetWrapModeEx(int) {}
static DocPos SciCall_GetCurrentPos() { return 20; }
static DocPos SciCall_GetAnchor() { return 10; }
static bool Sci_IsMultiOrRectangleSelection() { return multiSelection; }
static bool IsFileVarLogFile() { return logFile; }
static int Encoding_GetCurrent() { return 8; }
static bool MRU_FindPath(LPMRULIST, LPCWSTR path, int* index)
{
    *index = 0;
    return path && wcscmp(path, L"bookmarks.txt") == 0;
}
static bool Path_IsEmpty(LPCWSTR path) { return !*path; }
static bool Path_IsNotEmpty(LPCWSTR path) { return !Path_IsEmpty(path); }
static int Path_StrgComparePath(LPCWSTR a, LPCWSTR b, LPCWSTR, bool) { return _wcsicmp(a, b); }
static void Path_Swap(LPCWSTR& a, LPCWSTR& b) { std::swap(a, b); }
static HANDLE Path_CreateFile(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
                              DWORD creation, DWORD flags, HANDLE templateFile)
{
    return CreateFileW(path, access, share, security, creation, flags, templateFile);
}
static void InitIniFileSaveMutex() {}

// Extracted production functions using real temporary files and stubbed editor state and paths.
#include "Bookmarks.inc"

static void CheckBookmarkHistoryIni(LPCWSTR iniPath)
{
    Globals.bIniFileFromScratch = false;
    _EnsureBookmarkHistoryIni(); // /f0 has no fallback path.
    assert(Path_IsEmpty(Paths.IniFile));

    Paths.IniFileDefault = iniPath;
    Paths.CurrentFile = iniPath;
    _EnsureBookmarkHistoryIni(); // Don't turn the document being edited into a settings file.
    assert(GetFileAttributesW(iniPath) == INVALID_FILE_ATTRIBUTES);

    Paths.CurrentFile = L"bookmarks.txt";
    _EnsureBookmarkHistoryIni();
    assert(wcscmp(Paths.IniFile, iniPath) == 0 && Path_IsEmpty(Paths.IniFileDefault));
    assert(Globals.bIniFileFromScratch);

    // Simulate another instance writing settings before this instance persists bookmarks.
    HANDLE const file = CreateFileW(iniPath, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    assert(IS_VALID_HANDLE(file));
    DWORD written = 0;
    assert(WriteFile(file, "test", 4, &written, nullptr) && written == 4);
    CloseHandle(file);
    Paths.IniFile = L"";
    Paths.IniFileDefault = iniPath;
    _EnsureBookmarkHistoryIni();
    assert(wcscmp(Paths.IniFile, iniPath) == 0 && !Globals.bIniFileFromScratch);
}

int wmain(int argc, wchar_t** argv)
{
    assert(argc == 2);
    Globals.hwndEdit = GetDesktopWindow();
    WCHAR saved[MRU_BMRK_SIZE] = {};
    markers = {{0, BOOKMARK_BITMASK()}, {12, BOOKMARK_BITMASK()}, {999, BOOKMARK_BITMASK()},
               {5, 1 << MARKER_NP3_OCCURRENCE}, {6, 1 << MARKER_NP3_1}};
    EditGetBookmarkList(Globals.hwndEdit, saved, COUNTOF(saved));
    assert(wcscmp(saved, L"0;12;999") == 0); // Exclude occurrence/temporary markers.
    _PrepareDocBuffer(Globals.hwndEdit);
    assert(markers.empty()); // Reload must remove existing bookmarks even when search marks are present.
    EditSetBookmarkList(Globals.hwndEdit, saved);
    assert(markers.size() == 3 && markers.count(0) && markers.count(12) && markers.count(999));

    // An incomplete final number must never create a bookmark on another line.
    markers = {{12, BOOKMARK_BITMASK()}, {345, BOOKMARK_BITMASK()}};
    WCHAR small[6] = {};
    EditGetBookmarkList(Globals.hwndEdit, small, COUNTOF(small));
    assert(wcscmp(small, L"12") == 0);
    markers.clear();
    EditSetBookmarkList(Globals.hwndEdit, small);
    assert(markers.size() == 1 && markers.count(12));

    // A shortened file ignores bookmarks past EOF and invalid negative lines.
    lastLine = 12;
    markers.clear();
    EditSetBookmarkList(Globals.hwndEdit, L"-1;0;12;999");
    assert(markers.size() == 2 && markers.count(0) && markers.count(12));
    EditSetBookmarkList(Globals.hwndEdit, nullptr);
    EditSetBookmarkList(Globals.hwndEdit, L"");
    assert(markers.size() == 2);

    // Snapshot current markers without saving document text, including removals.
    FileSaveSessionState();
    assert(fileMRU.bDirty[0] && wcscmp(fileMRU.pszBookMarks[0], L"0;12") == 0);
    assert(fileMRU.iCaretPos[0] == 20 && fileMRU.iSelAnchPos[0] == 10);
    CheckBookmarkHistoryIni(argv[1]);
    Settings.PreserveCaretPos = false;
    FileSaveSessionState();
    assert(fileMRU.iCaretPos[0] == -1 && fileMRU.iSelAnchPos[0] == -1);
    assert(wcscmp(fileMRU.pszBookMarks[0], L"0;12") == 0);
    Settings.PreserveCaretPos = true;
    logFile = true;
    FileSaveSessionState();
    assert(fileMRU.iCaretPos[0] == -1 && wcscmp(fileMRU.pszBookMarks[0], L"0;12") == 0);
    logFile = false;
    multiSelection = true;
    FileSaveSessionState();
    assert(fileMRU.iSelAnchPos[0] == -1);
    markers.clear();
    FileSaveSessionState();
    assert(fileMRU.pszBookMarks[0] && !*fileMRU.pszBookMarks[0]);

    // Untitled documents and a destroyed editor must not replace saved state.
    fileMRU.bDirty[0] = false;
    Paths.CurrentFile = L"";
    FileSaveSessionState();
    assert(!fileMRU.bDirty[0]);
    Paths.CurrentFile = L"bookmarks.txt";
    Globals.hwndEdit = nullptr;
    FileSaveSessionState();
    assert(!fileMRU.bDirty[0]);
    LocalFree(fileMRU.pszBookMarks[0]);
    puts("Bookmark serialization, restoration, session snapshot, and INI setup checks passed.");
}
