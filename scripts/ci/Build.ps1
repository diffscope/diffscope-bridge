param(
    [Parameter(Mandatory)]
    [string]$ToolchainFile,

    [Parameter(Mandatory)]
    [string]$InstalledDir,

    [Parameter(Mandatory)]
    [string]$Triplet,

    [Parameter(Mandatory)]
    [string]$BuildDir,

    [Parameter(Mandatory)]
    [string]$InstallDir,

    [Parameter(Mandatory)]
    [string]$Semver,

    [Parameter(Mandatory)]
    [string]$InstallerFileBase,

    [switch]$CCache
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

$sourceDir = Join-Path $PSScriptRoot '../..'
$configureOptions = @(
    "-DAPPLICATION_SEMVER:STRING=$Semver"
    '-DCMAKE_BUILD_TYPE=RelWithDebInfo'
    "-DCMAKE_TOOLCHAIN_FILE=$ToolchainFile"
    "-DVCPKG_INSTALLED_DIR=$InstalledDir"
    "-DVCPKG_TARGET_TRIPLET=$Triplet"
    "-DVCPKG_HOST_TRIPLET=$Triplet"
    '-DVCPKG_MANIFEST_MODE=OFF'
    "-DCMAKE_INSTALL_PREFIX=$InstallDir"
)
if ($IsWindows -or $IsMacOS) {
    $configureOptions += '-DAPPLICATION_CONFIGURE_INSTALLER=ON',
        "-DAPPLICATION_INSTALLER_FILE_BASE=$InstallerFileBase"
}
if ($IsWindows) {
    $configureOptions += '-DCMAKE_POLICY_DEFAULT_CMP0141=NEW', '-DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded'
    $configureOptions += '-DINNOSETUP_USE_UNOFFICIAL_LANGUAGE=ON'
}
if ($CCache) {
    $configureOptions += '-DCMAKE_C_COMPILER_LAUNCHER=ccache', '-DCMAKE_CXX_COMPILER_LAUNCHER=ccache'
}

$targets = @('DiffScopeBridge_VST3', 'DiffScopeBridge_LV2')
if ($IsMacOS) {
    $configureOptions += '-DCMAKE_OSX_ARCHITECTURES=arm64'
    $targets += 'DiffScopeBridge_AU'
}

cmake -S $sourceDir -B $BuildDir -G Ninja @configureOptions
cmake --build $BuildDir --target @targets
cmake --install $BuildDir
