param(
    [string[]]$Preset,
    [switch]$Docker,
    [switch]$All,
    [string[]]$PhpImage = @('php:8.5-cli', 'php:8.6-cli'),
    [switch]$Help
)

$ErrorActionPreference = 'Stop'

if ($Help) {
    Write-Output @'
.\build.ps1                            Build, test and package for the current machine
.\build.ps1 -Preset windows             Use the x64 MSVC shell with PHP_DIR and PHP_SDK_DIR
.\build.ps1 -Preset linux               Use php-config from PATH
.\build.ps1 -Docker                     Package Linux PHP 8.5 and 8.6 with Docker
.\build.ps1 -Docker -PhpImage php:8.6-cli
.\build.ps1 -All                        Run native and Docker builds

Requires CMake 3.25+ for native builds. ZIP files and SHA-256 checksums go to dist.
Run cmake --list-presets to see local configurations.
'@
    return
}

Push-Location -LiteralPath $PSScriptRoot
try {
    if ($All -or !$Docker -or $Preset) {
        if (!$Preset -and $env:OS -eq 'Windows_NT') {
            if (Test-Path -LiteralPath CMakeUserPresets.json) {
                $local = Get-Content -LiteralPath CMakeUserPresets.json -Raw | ConvertFrom-Json
                $Preset = @($local.workflowPresets.name | Where-Object { $_ -in 'win-ts', 'win-nts' })
            }
            if (!$Preset) { $Preset = @('windows') }
        }
        if (!$Preset) { $Preset = @('linux') }

        foreach ($name in $Preset) {
            & cmake --workflow --preset $name
            if ($LASTEXITCODE -ne 0) { throw "CMake workflow failed for $name" }
        }
    }

    if ($All -or $Docker) {
        foreach ($image in $PhpImage) {
            & docker build --build-arg "PHP_IMAGE=$image" --target package --output type=local,dest=./dist .
            if ($LASTEXITCODE -ne 0) { throw "Docker build failed for $image" }
        }
    }
    Write-Output "Packages: $PSScriptRoot\dist"
} finally {
    Pop-Location
}
