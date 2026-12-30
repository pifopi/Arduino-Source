Push-Location $PSScriptRoot
robocopy ..\Packages Packages /s /Purge

$binDirectory = "SerialPrograms\bin"
Write-Output "Building in $binDirectory"
New-Item -Path $binDirectory -ItemType Directory -Force | Out-Null
Set-Location $binDirectory

cmake .. -DPA_SDL=ON -DCMAKE_PREFIX_PATH=C:\Qt\6.12.1\msvc2022_64
cmake --build . --config RelWithDebInfo
Pop-Location
