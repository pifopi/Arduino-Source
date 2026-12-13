param
(
    [ValidateSet("MSVC", "CLANG")]
    [string]$Compiler = "MSVC",

    [ValidateSet("NONE", "VCPKG", "CONAN")]
    [string]$PackageManager = "NONE"
)

enum Compiler
{
    MSVC
    CLANG
}
$CompilerAsEnum = [Compiler]::$Compiler
switch ($CompilerAsEnum)
{
    MSVC
    {
        $cmakeCompilerAdditionalParam = ""
    }
    CLANG
    {
        $cmakeCompilerAdditionalParam = "-T ClangCL"
    }
}

enum PackageManager
{
    NONE
    VCPKG
    CONAN
}
$PackageManagerAsEnum = [PackageManager]::$PackageManager
switch ($PackageManagerAsEnum)
{
    NONE
    {
        $cmakePackageManagerAdditionalParam = ""
    }
    VCPKG
    {
        $cmakePackageManagerAdditionalParam = "-DCMAKE_TOOLCHAIN_FILE=$PSScriptRoot\vcpkg\scripts\buildsystems\vcpkg.cmake"
    }
    CONAN
    {
        $cmakePackageManagerAdditionalParam = "-DCMAKE_TOOLCHAIN_FILE=conan_toolchain.cmake"
    }
}

Push-Location $PSScriptRoot
robocopy ..\Packages Packages /s /Purge
Set-Location SerialPrograms
$binDirectory = "bin\" + [PackageManager]::$PackageManager + "\" + [Compiler]::$Compiler
Write-Output "Building in $binDirectory"
if (-not(Test-Path $binDirectory -PathType Container))
{
    New-Item -path $binDirectory -ItemType Directory
}
Set-Location $binDirectory

switch ($PackageManagerAsEnum)
{
    CONAN
    {
        conan install ..\..\.. --output-folder=. --build=missing -s "&:build_type=RelWithDebInfo" -s build_type=Release -s compiler.cppstd=23
    }
}
cmake ..\..\.. $cmakeCompilerAdditionalParam $cmakePackageManagerAdditionalParam -DPA_SDL=ON -DCMAKE_PREFIX_PATH=C:\Qt\6.12.1\msvc2022_64
cmake --build . --config RelWithDebInfo
Pop-Location
