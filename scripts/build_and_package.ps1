param(
    [string]$Abi = "arm64-v8a",
    [string]$Ndk = "",
    [string]$AndroidPlatform = "android-28"
)

$ErrorActionPreference = "Stop"

if ([string]::IsNullOrEmpty($Ndk)) {
    if ($env:ANDROID_NDK_HOME) { $Ndk = $env:ANDROID_NDK_HOME }
    elseif ($env:ANDROID_NDK_ROOT) { $Ndk = $env:ANDROID_NDK_ROOT }
    elseif ($env:ANDROID_HOME) { $Ndk = Join-Path $env:ANDROID_HOME "ndk\28.2.13676358" }
    elseif ($env:ANDROID_SDK_ROOT) { $Ndk = Join-Path $env:ANDROID_SDK_ROOT "ndk\28.2.13676358" }
    else { throw "Set ANDROID_NDK_HOME, ANDROID_HOME, or pass -Ndk <path>." }
}

$Toolchain = Join-Path $Ndk "build\cmake\android.toolchain.cmake"
if (-not (Test-Path $Toolchain)) {
    throw "Android toolchain not found at $Toolchain"
}

$BuildDir = "build-$Abi"
$DistDir = "dist\$Abi"

cmake -S . -B $BuildDir `
    -G Ninja `
    -DCMAKE_TOOLCHAIN_FILE="$Toolchain" `
    -DCMAKE_BUILD_TYPE=Release `
    -DANDROID_ABI=$Abi `
    -DANDROID_PLATFORM=$AndroidPlatform `
    -DANDROID_STL=c++_shared `
    -DMOD_NAME="Volume Key Observer" `
    -DMOD_AUTHOR="developer" `
    -DMOD_VERSION="0.2.0" `
    -DMOD_LIBRARY_NAME="key_observer_mod" `
    -DMOD_MINECRAFT_VERSIONS='["1.21.*","1.26.*","1.26.71.1"]'

cmake --build $BuildDir --target levi_package

New-Item -ItemType Directory -Force -Path $DistDir | Out-Null
Copy-Item "$BuildDir\LeviLauncher_Native_Mod.levipack" "$DistDir\LeviLauncher_Native_Mod.levipack" -Force

tar -tf "$DistDir\LeviLauncher_Native_Mod.levipack"
Write-Host "Done: $DistDir\LeviLauncher_Native_Mod.levipack"
