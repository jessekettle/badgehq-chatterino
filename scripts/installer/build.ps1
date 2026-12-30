# Makes the Windows installer from a finished build.
#   build.ps1 -Bin <build folder>\bin [-Notes <changelog.md>] [-Output <folder>]
# A release needs the setup file, and the .nupkg and releases.win.json from the
# packages folder. The app finds updates with those two.
# Needs the .NET runtime (8 or newer) and the Visual Studio C++ tools.
param(
    [Parameter(Mandatory)] [string] $Bin,
    [string] $Notes,
    [string] $Output
)
$ErrorActionPreference = 'Stop'
if (-not $Output) { $Output = "$PSScriptRoot\..\..\dist" }

$repo = (Resolve-Path "$PSScriptRoot\..\..").Path
$exe = "$Bin\BadgeHQChatterino.exe"
$version = (Get-Item $exe).VersionInfo.ProductVersion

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
Copy-Item "$repo\LICENSE" "$stage\licenses\BadgeHQChatterino.txt"

# not every PC has the C++ runtime
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -products * -latest -property installationPath
$crt = Get-ChildItem "$vs\VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT" -Directory |
    Sort-Object FullName | Select-Object -Last 1
if (-not $crt) { throw 'The C++ runtime files were not found' }
Copy-Item "$($crt.FullName)\*.dll" $stage

$tools = "$Output\vpk-1.2.0"
$zip = "$tools\vpk.zip"
$hash = '3e458a676be46d1122e522312db18411f36ea8c70e586f81a676695d43f89dbc'
if (-not (Test-Path $zip)) {
    New-Item -ItemType Directory -Force $tools | Out-Null
    Invoke-WebRequest -UseBasicParsing -OutFile $zip `
        'https://github.com/velopack/velopack/releases/download/1.2.0/vpk.1.2.0.nupkg'
}
if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne $hash) { throw 'vpk.zip is not the expected file' }
if (-not (Test-Path "$tools\package")) { Expand-Archive $zip "$tools\package" }

$extra = @()
if ($Notes) { $extra = '--releaseNotes', (Resolve-Path $Notes).Path }

$env:DOTNET_ROLL_FORWARD = 'Major'
$packages = "$Output\packages"
if (Test-Path $packages) { Remove-Item -Recurse -Force $packages }
dotnet "$tools\package\tools\net8.0\any\vpk.dll" --skip-updates --yes pack `
    --packId BadgeHQ.Chatterino --packTitle 'BadgeHQ Chatterino' --packAuthors BadgeHQ `
    --packVersion $version --packDir $stage --mainExe BadgeHQChatterino.exe `
    --runtime win-x64 --outputDir $packages --icon "$repo\resources\icon.ico" `
    --splashImage "$PSScriptRoot\splash.png" --splashProgressColor '#9b6cff' `
    --aumid BadgeHQ.Chatterino --shortcuts StartMenuRoot --noPortable --delta None @extra
if ($LASTEXITCODE) { throw 'The installer could not be made' }

$setup = "$Output\BadgeHQChatterino-$version-setup.exe"
Copy-Item -Force (Get-ChildItem "$packages\*Setup.exe").FullName $setup
Get-Item $setup | Select-Object FullName, Length
