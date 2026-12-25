# Packs a built DesktopOrg.exe for download: a zip plus its SHA-256, named after the version in CMakeLists.txt.
param([Parameter(Mandatory)][string]$Exe, [string]$Out = 'dist', [string]$Tag = '')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot

if ((Get-Content "$root\CMakeLists.txt" -Raw) -notmatch 'project\(DesktopOrg VERSION (\d+\.\d+\.\d+)') { throw 'version not found in CMakeLists.txt' }
$version = $Matches[1]
$inExe = (Get-Item $Exe).VersionInfo.ProductVersion
if ($inExe -ne $version) { throw "DesktopOrg.exe says version $inExe, CMakeLists.txt says $version (update res/app.rc)" }
if ($Tag -and $Tag -ne "v$version") { throw "tag $Tag does not match version $version" }
if ((Get-Content "$root\CHANGELOG.md" -Raw) -notmatch "(?m)^## $([regex]::Escape($version))\b") { throw "CHANGELOG.md has no section for $version" }

$name = "DesktopOrg-$version-win-x64"
$stage = Join-Path $Out $name
Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $stage -Force | Out-Null
Copy-Item $Exe, "$root\README.md", "$root\LICENSE", "$root\CHANGELOG.md" $stage
$zip = Join-Path $Out "$name.zip"
Remove-Item $zip -Force -ErrorAction SilentlyContinue
Compress-Archive -Path "$stage\*" -DestinationPath $zip
$hash = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
[IO.File]::WriteAllText("$zip.sha256", "$hash  $name.zip`n")  # Unix line end, so "sha256sum -c" accepts it

# Release notes: this version's section of the changelog.
$notes = [regex]::Match((Get-Content "$root\CHANGELOG.md" -Raw), "(?ms)^## $([regex]::Escape($version))[^\n]*\n(.*?)(?=^## |\z)").Groups[1].Value.Trim()
Set-Content (Join-Path $Out 'notes.md') $notes -Encoding utf8
$pdb = [IO.Path]::ChangeExtension($Exe, '.pdb')
if (Test-Path $pdb) { Copy-Item $pdb (Join-Path $Out "$name.pdb") }  # kept beside the release to read crash reports
"packed $zip ($([math]::Round((Get-Item $zip).Length / 1KB)) KB), sha256 $hash"
