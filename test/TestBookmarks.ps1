$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$temp = Join-Path ([IO.Path]::GetTempPath()) ('np3-bookmarks-' + [guid]::NewGuid())
[void](New-Item -ItemType Directory $temp)
try {
    $functions = foreach ($entry in @(
        @('src\Edit.c', 'EditClearAllBookMarks'),
        @('src\Edit.c', '_PrepareDocBuffer'),
        @('src\Edit.c', 'EditGetBookmarkList'),
        @('src\Edit.c', 'EditSetBookmarkList'),
        @('src\Notepad3.c', 'FileSaveSessionState'),
        @('src\Config\Config.cpp', '_EnsureBookmarkHistoryIni')
    )) {
        $source = [IO.File]::ReadAllText((Join-Path $root $entry[0]))
        $name = $entry[1]
        $start = [regex]::Match($source, "(?m)^(?:static )?void +$name\([^\r\n;]*\)\r?$")
        if (!$start.Success) { throw "Missing $name" }
        $body = $source.IndexOf('{', $start.Index)
        $end = [regex]::Match($source.Substring($body), '(?m)^}')
        if (!$end.Success) { throw "Missing $name end" }
        $source.Substring($start.Index, $body + $end.Index + 1 - $start.Index)
    }
    [IO.File]::WriteAllText((Join-Path $temp 'Bookmarks.inc'), ($functions -join "`r`n"))
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$vs) { throw 'Visual C++ build tools not found' }
    $vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
    $test = Join-Path $PSScriptRoot 'TestBookmarks.cpp'
    & $env:ComSpec /d /c "call `"$vcvars`" >nul && cd /d `"$temp`" && cl /nologo /EHsc /std:c++20 /W4 /WX /DUNICODE /D_UNICODE /DNOMINMAX /I`"$temp`" `"$test`" /Fe:TestBookmarks.exe /link user32.lib shlwapi.lib"
    if ($LASTEXITCODE -ne 0) { throw 'Bookmark test build failed' }
    & (Join-Path $temp 'TestBookmarks.exe') (Join-Path $temp 'Notepad3.ini')
    if ($LASTEXITCODE -ne 0) { throw 'Bookmark tests failed' }
} finally {
    Get-ChildItem $temp -File | Remove-Item
    Remove-Item $temp
}
