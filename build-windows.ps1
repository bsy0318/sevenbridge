param(
    [Parameter(Mandatory)][string]$PhpDir,
    [Parameter(Mandatory)][string]$DevelDir,
    [string]$OutputDir = "$PSScriptRoot\dist"
)

$ErrorActionPreference = 'Stop'
$PhpDir = (Resolve-Path -LiteralPath $PhpDir).Path
$php = Join-Path $PhpDir 'php.exe'
$sdk = (Resolve-Path -LiteralPath $DevelDir).Path
$include = Join-Path $sdk 'include'
$abi = & $php -n -r 'printf("%s-%d-%s", PHP_VERSION, PHP_INT_SIZE * 8, PHP_ZTS ? "ts" : "nts");'
if ($LASTEXITCODE -ne 0 -or $abi -notmatch '^(8|9)\.(\d+)\.\d+(?:[a-zA-Z0-9-]*)-64-(ts|nts)$') {
    throw "Unsupported PHP build: $abi"
}
$major = $Matches[1]
$minor = $Matches[2]
$ts = $Matches[3] -eq 'ts'
if ($major -eq '8' -and [int]$minor -lt 5) { throw 'PHP 8.5 or newer is required' }
$lib = if ($ts) { "php$($major)ts.lib" } else { "php$major.lib" }
$versionHeader = Get-Content -LiteralPath "$include\main\php_version.h" -Raw
if ($versionHeader -notmatch "(?m)^#define PHP_VERSION `"$major\.$minor\." -or
    !(Test-Path -LiteralPath "$sdk\lib\$lib")) {
    throw "Use a matching PHP $major.$minor SDK with $lib"
}
$out = Join-Path $OutputDir $abi
New-Item -ItemType Directory -Path $out -Force | Out-Null
$dll = Join-Path (Resolve-Path -LiteralPath $out) 'php_sevenbridge.dll'
$flags = @(
    '/nologo', '/O2', '/std:c11', '/MD', '/LD', '/GS', '/guard:cf', '/utf-8',
    '/DPHP_WIN32', '/DZEND_WIN32', '/DWIN32', '/D_WINDOWS', '/DZEND_DEBUG=0',
    '/DCOMPILE_DL_SEVENBRIDGE=1', '/D_CRT_SECURE_NO_WARNINGS', '/DNDEBUG',
    "/I$include", "/I$include\main", "/I$include\Zend", "/I$include\TSRM",
    "/I$include\ext", "/I$include\ext\date\lib"
)
if ($ts) { $flags += '/DZTS=1' }
$sources = @('sevenbridge.c', 'aliases.c', 'standard.c', 'methods.c', 'optional.c', 'modules.c', 'mbregex.c', 'dates.c', 'regex.c', 'rijndael.c', 'runtime.c', 'language.c', 'arguments.c') | ForEach-Object { Join-Path $PSScriptRoot $_ }
$build = New-Item -ItemType Directory -Path (Join-Path $env:TEMP ("sevenbridge-" + [guid]::NewGuid()))
Push-Location -LiteralPath $build.FullName
try {
    & $php -n "$PSScriptRoot\cmake\pack.php" "$build\sb_runtime.h"
    if ($LASTEXITCODE) { throw 'Could not prepare embedded runtime' }
    $flags += "/I$build"
    & cl.exe @flags @sources "/Fe:$dll" /link "/LIBPATH:$sdk\lib" $lib /IMPLIB:sevenbridge.lib /MACHINE:X64 /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /GUARD:CF /INCREMENTAL:NO
    if ($LASTEXITCODE -ne 0) { throw 'Compilation failed' }
    $options = @('-n', '-d', ('extension="{0}"' -f $dll))
    & $php @options --ri sevenbridge
    if ($LASTEXITCODE -ne 0) { throw 'Extension tests failed' }
    & $php @options "$PSScriptRoot\tests\run.php"
    if ($LASTEXITCODE -ne 0) { throw 'Regression tests failed' }
    & $php @options "$PSScriptRoot\tests\removed.php"
    if ($LASTEXITCODE -ne 0) { throw 'Removed API tests failed' }
    foreach ($suite in 'surface', 'standalone', 'language', 'arguments', 'constants') {
        & $php @options -d opcache.enable_cli=1 "$PSScriptRoot\tests\$suite.php"
        if ($LASTEXITCODE -ne 0) { throw "$suite tests failed" }
    }
    foreach ($minor in 0..4) {
        & $php @options -d "sevenbridge.php7_version=7.$minor" "$PSScriptRoot\tests\parity.php"
        if ($LASTEXITCODE -ne 0) { throw "PHP 7.$minor behavior comparison failed" }
    }
    & $php @options -d 'disable_functions=mb_ereg,each,utf8_encode,mcrypt_encrypt,create_function,filter_var,xmlrpc_decode' "$PSScriptRoot\tests\disabled.php"
    if ($LASTEXITCODE -ne 0) { throw 'Disabled function tests failed' }
    & $php @options -d sevenbridge.allow_ecb_encrypt=1 "$PSScriptRoot\tests\ecb.php"
    if ($LASTEXITCODE -ne 0) { throw 'ECB compatibility tests failed' }
    Copy-Item -LiteralPath "$PSScriptRoot\LICENSE", "$PSScriptRoot\NOTICE" -Destination (Split-Path -Parent $dll)
    Get-FileHash -LiteralPath $dll -Algorithm SHA256
} finally {
    Pop-Location
}
