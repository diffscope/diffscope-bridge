param(
    [Parameter(Mandatory)]
    [string]$BuildDir,

    [Parameter(Mandatory)]
    [string]$InstallerFileBase,

    [Parameter(Mandatory)]
    [string]$InnoSetupCommit
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

$env:INNOSETUP_MESSAGE_FILES_DIR = Join-Path ([System.IO.Path]::GetTempPath()) 'Unofficial-InnoSetup-Languages'
New-Item -ItemType Directory -Path $env:INNOSETUP_MESSAGE_FILES_DIR -Force | Out-Null
foreach ($language in 'ChineseSimplified', 'ChineseTraditional') {
    $source = "https://raw.githubusercontent.com/jrsoftware/issrc/$InnoSetupCommit/Files/Languages/Unofficial/$language.isl"
    Invoke-WebRequest -Uri $source -OutFile (Join-Path $env:INNOSETUP_MESSAGE_FILES_DIR "$language.isl")
}

ISCC (Join-Path $BuildDir 'dist/installer/windows/setup.iss') | Write-Host
(Resolve-Path -LiteralPath (Join-Path $BuildDir "dist/$InstallerFileBase.exe")).Path
