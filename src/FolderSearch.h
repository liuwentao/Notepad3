#pragma once

#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FolderScan FolderScan;

// The worker owns a separate reference and never touches editor or dialog state.
FolderScan* FolderScanStart(const wchar_t* paths, const wchar_t* base, long depth);
bool FolderScanReady(const FolderScan* scan);
size_t FolderScanCount(const FolderScan* scan);
const wchar_t* FolderScanPath(const FolderScan* scan, size_t index);
bool FolderScanIncomplete(const FolderScan* scan);
void FolderScanRelease(FolderScan* scan);

#ifdef __cplusplus
}
#endif
