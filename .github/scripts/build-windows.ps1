param([Parameter(Mandatory)][string]$Compiler)

$ErrorActionPreference = 'Stop'
$base = 'https://downloads.php.net/~windows/releases'
$manifest = Invoke-RestMethod "$base/releases.json"
$php = $manifest.($env:PHP_SERIES)
$build = $php.("$env:THREADING-$Compiler-x64")
if (!$build.zip -or !$build.devel_pack) {
    throw "No Windows x64 build for PHP $env:PHP_SERIES $env:THREADING $Compiler"
}

foreach ($part in 'zip', 'devel_pack') {
    $file = $build.$part
    $archive = Join-Path $env:RUNNER_TEMP "$part.zip"
    Invoke-WebRequest "$base/$($file.path)" -OutFile $archive
    if ((Get-FileHash $archive -Algorithm SHA256).Hash -ne $file.sha256) {
        throw "SHA-256 mismatch for $($file.path)"
    }
    Expand-Archive -LiteralPath $archive -DestinationPath (Join-Path $env:RUNNER_TEMP $part)
}

$env:PHP_DIR = Join-Path $env:RUNNER_TEMP 'zip'
$headers = @(Get-ChildItem "$env:RUNNER_TEMP/devel_pack/*/include/main/php.h" -File)
if ($headers.Count -ne 1) { throw 'Expected one PHP SDK' }
$env:PHP_SDK_DIR = $headers[0].Directory.Parent.Parent.FullName

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'MSVC x64 tools are missing' }
& "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
cmake --workflow --preset windows
if ($LASTEXITCODE) { throw 'Windows build, test or packaging failed' }
