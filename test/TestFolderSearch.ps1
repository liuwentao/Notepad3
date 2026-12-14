$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$src = Join-Path $root 'src\FolderSearch.cpp'
$test = Join-Path $PSScriptRoot 'TestFolderSearch.cpp'
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if ($LASTEXITCODE -ne 0 -or !$vs) { throw 'Visual C++ build tools not found' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$temp = Join-Path ([IO.Path]::GetTempPath()) ('np3-folder-search-' + [guid]::NewGuid())
[void](New-Item -ItemType Directory $temp)

try {
    & $env:ComSpec /d /c "call `"$vcvars`" >nul && cd /d `"$temp`" && cl /nologo /EHsc /std:c++20 /utf-8 /W4 /UNDEBUG `"$src`" `"$test`" /Fe:TestFolderSearch.exe"
    if ($LASTEXITCODE -ne 0) { throw "Folder-search test build failed (exit $LASTEXITCODE)" }

    & (Join-Path $temp 'TestFolderSearch.exe')
    if ($LASTEXITCODE -ne 0) { throw "Folder-search tests failed (exit $LASTEXITCODE)" }
} finally {
    Get-ChildItem -LiteralPath $temp -File | Remove-Item
    Remove-Item -LiteralPath $temp
}
