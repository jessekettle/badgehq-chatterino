# Makes the Windows installer from a finished build.
#   build.ps1 -Bin <build folder>\bin [-Output <folder>]
# Needs Inno Setup 6 and the Visual Studio C++ tools.
param(
    [Parameter(Mandatory)] [string] $Bin,
    [string] $Output
)
$ErrorActionPreference = 'Stop'
if (-not $Output) { $Output = "$PSScriptRoot\..\..\dist" }

$exe = "$Bin\BadgeHQChatterino.exe"
$version = (Get-Item $exe).VersionInfo.ProductVersion
$iscc = "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
        "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe" |
    Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw 'Install Inno Setup 6 first' }

New-Item -ItemType Directory -Force $Output | Out-Null
$Output = (Resolve-Path $Output).Path
$stage = "$Output\app"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory $stage | Out-Null

Copy-Item $exe $stage
Get-ChildItem $Bin -Filter *.dll | Copy-Item -Destination $stage
foreach ($dir in 'generic', 'iconengines', 'imageformats', 'licenses', 'networkinformation',
                 'platforms', 'sqldrivers', 'styles', 'support', 'tls') {
    Copy-Item -Recurse "$Bin\$dir" $stage
}
Copy-Item "$PSScriptRoot\..\..\LICENSE" "$stage\licenses\BadgeHQChatterino.txt"

# not every PC has the C++ runtime
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -products * -latest -property installationPath
$crt = Get-ChildItem "$vs\VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT" -Directory |
    Sort-Object FullName | Select-Object -Last 1
if (-not $crt) { throw 'The C++ runtime files were not found' }
Copy-Item "$($crt.FullName)\*.dll" $stage

& $iscc /Q "/DAppVersion=$version" "/DSource=$stage" "/DOutput=$Output" "$PSScriptRoot\badgehq.iss"
if ($LASTEXITCODE) { throw 'The installer could not be made' }
Get-Item "$Output\BadgeHQChatterino-$version-setup.exe" | Select-Object FullName, Length
