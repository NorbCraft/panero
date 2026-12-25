# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# The checks of Panero's windows on a fresh GitHub runner, with the folder that the installer packs.
#  1. Hide MSYS2 (C:\msys64) and give Panero a PATH with Windows folders
#     only, so nothing outside the folder can satisfy a missing DLL.
#  2. The tests of -Tests, each on files and a profile of its own:
#     gui        gui-test.py: Panero as a first-time user starts it, the assistant, every
#                module loaded by Panero and its KIO workers comes from the folder or Windows,
#                then the Total Commander style checks;
#     quickview  quickview-test.py: Quick View;
#     jobs       jobs-gui-test.py: progress windows, the jobs button, Undo, marks;
#     tools      tools-gui-test.py: one Panero, Photos, PDF, Player, Text, files in other programs.
param(
    [Parameter(Mandatory)] [string] $FolderDir,
    [Parameter(Mandatory)] [string] $OutDir,
    [string[]] $Tests = @('gui', 'quickview', 'jobs', 'tools')
)
$ErrorActionPreference = 'Stop'

New-Item -ItemType Directory -Force $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path
$folder = Get-ChildItem $FolderDir -Recurse -Filter 'panero.exe' | Select-Object -First 1
if (-not $folder) { throw "No panero.exe found in $FolderDir" }
$root = 'C:\pt'
Remove-Item -Recurse -Force $root -ErrorAction SilentlyContinue
New-Item -ItemType Directory $root | Out-Null
Copy-Item -Recurse $folder.DirectoryName "$root\Panero"
$files = Get-ChildItem -Recurse -File "$root\Panero"
"Folder: $([math]::Round(($files | Measure-Object Length -Sum).Sum / 1MB, 1)) MB, $($files.Count) files" | Tee-Object "$OutDir\summary.txt"

if (Test-Path 'C:\msys64') {
    Rename-Item 'C:\msys64' 'C:\msys64-hidden-by-test'
    'MSYS2 hidden (C:\msys64 renamed)' | Tee-Object -Append "$OutDir\summary.txt"
}
(Get-CimInstance Win32_OperatingSystem).Caption | Tee-Object -Append "$OutDir\summary.txt"

python -m pip install --quiet pywinauto==0.6.9 pillow==11.3.0 psutil==7.0.0
$env:PANERO_EXE = "$root\Panero\panero.exe"
$env:PANERO_CLEAN_PATH = "$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\Wbem;$env:SystemRoot\System32\WindowsPowerShell\v1.0"
$code = 0
foreach ($name in $Tests) {
    $script = if ($name -eq 'quickview') { 'quickview-test.py' } elseif ($name -eq 'gui') { 'gui-test.py' } else { "$name-gui-test.py" }
    if ($name -eq 'gui') {
        # the first start, in the user's own profile (new on this computer)
        Remove-Item Env:PANERO_NO_FIRST_START_ASSISTANT, Env:PANERO_TEST_PROFILE -ErrorAction SilentlyContinue
        python "$PSScriptRoot\$script" --out $OutDir
    } else {
        # past the assistant, in a new profile (Qt's test location)
        $env:PANERO_NO_FIRST_START_ASSISTANT = '1'
        $env:PANERO_TEST_PROFILE = '1'
        Remove-Item -Recurse -Force "$env:LOCALAPPDATA\qttest", "$env:APPDATA\qttest" -ErrorAction SilentlyContinue
        $out = Join-Path $OutDir $name
        New-Item -ItemType Directory -Force $out | Out-Null
        python "$PSScriptRoot\$script" --work "C:\pt\$name" --out $out
    }
    "${script}: exit code $LASTEXITCODE" | Tee-Object -Append "$OutDir\summary.txt"
    if ($LASTEXITCODE -ne 0) { $code = 1 }
}
exit $code
