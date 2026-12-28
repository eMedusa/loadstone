param(
    [string]$OO_PS4_TOOLCHAIN = $(if ($env:OO_PS4_TOOLCHAIN) { $env:OO_PS4_TOOLCHAIN } else { "C:\OpenOrbis\OpenOrbis\PS4Toolchain" }),
    [string]$LLVM_BIN = $(if ($env:LLVM_BIN) { $env:LLVM_BIN } else { "C:\Program Files\LLVM\bin" }),
    [switch]$DiagnosticOnly
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$Sdk = Join-Path $Root "external\nexHEN_Plugins_SDK"
$Out = Join-Path $Root $(if ($DiagnosticOnly) { "build\nexhen-diagnostic" } else { "build\nexhen" })
$ObjDir = Join-Path $Out "obj"
$Elf = Join-Path $Out "Loadstone.elf"
$Oelf = Join-Path $Out "Loadstone.oelf"
$Prx = Join-Path $Out "Loadstone.prx"

$Clang = Join-Path $LLVM_BIN "clang.exe"
$ClangXX = Join-Path $LLVM_BIN "clang++.exe"
$Ld = Join-Path $LLVM_BIN "ld.lld.exe"
$Fself = Join-Path $OO_PS4_TOOLCHAIN "bin\windows\create-fself.exe"

function Require-Path([string]$Path, [string]$Description) {
    if (-not (Test-Path -LiteralPath $Path)) { throw "$Description not found: $Path" }
}
Require-Path $Clang "LLVM C compiler"
Require-Path $ClangXX "LLVM C++ compiler"
Require-Path $Ld "LLVM linker"
Require-Path (Join-Path $OO_PS4_TOOLCHAIN "link.x") "OpenOrbis linker script"
Require-Path $Fself "OpenOrbis create-fself"
Require-Path (Join-Path $OO_PS4_TOOLCHAIN "include\orbis\libkernel.h") "OpenOrbis headers"
Require-Path (Join-Path $OO_PS4_TOOLCHAIN "include\c++\v1") "OpenOrbis libc++ headers"
Require-Path (Join-Path $Sdk "include\nexHEN\Common.h") "nexHEN SDK headers"
Require-Path (Join-Path $Sdk "source\crtprx.c") "nexHEN CRT source"

New-Item -ItemType Directory -Force -Path $ObjDir | Out-Null

$TargetFlags = @(
    "--target=x86_64-pc-freebsd12-elf",
    "-D__ORBIS__=1", "-DPS4=1",
    "-D_GNU_SOURCE=1",
    "-D_LIBCPP_PROVIDES_DEFAULT_RUNE_TABLE=1",
    "-fPIC", "-funwind-tables",
    "-isysroot", $OO_PS4_TOOLCHAIN,
    "-isystem", (Join-Path $OO_PS4_TOOLCHAIN "include"),
    "-isystem", (Join-Path $OO_PS4_TOOLCHAIN "include\c++\v1"),
    "-I", (Join-Path $Root "source"),
    "-I", (Join-Path $Root "source\compiler"),
    "-I", (Join-Path $Root "source\compat"),
    "-I", (Join-Path $Sdk "include")
)
$DiagnosticFlags = if ($DiagnosticOnly) { @("-D_DEBUG=1", "-DLOADSTONE_DIAGNOSTIC_ONLY=1") } else { @() }
$CFlags = $TargetFlags + $DiagnosticFlags + @("-std=c11", "-O2")
$CXXFlags = $TargetFlags + $DiagnosticFlags + @("-std=c++20", "-stdlib=libc++", "-O2", "-frtti", "-fexceptions")

function Get-ObjectPath([string]$File, [string]$Prefix) {
    $relative = $File.Substring($Root.Length).TrimStart('\','/')
    $safe = $relative -replace '[\\/]', '_' -replace '[^A-Za-z0-9_.-]', '_'
    Join-Path $ObjDir ($Prefix + "_" + $safe + ".o")
}
function Invoke-Compile([string]$Compiler, [string[]]$Flags, [string]$File, [string]$Object) {
    Write-Host ("[BUILD] " + $File.Substring($Root.Length).TrimStart('\','/'))
    & $Compiler @Flags -c $File -o $Object
    if ($LASTEXITCODE -ne 0) { throw "Compilation failed: $File (exit $LASTEXITCODE)" }
}

$LoadstoneFiles = @(
    Get-ChildItem -LiteralPath (Join-Path $Root "source") -Recurse -File |
    Where-Object { $_.Extension -eq ".c" -or $_.Extension -eq ".cpp" } |
    Sort-Object FullName
)
if ($LoadstoneFiles.Count -eq 0) { throw "No Loadstone C/C++ source files found under source\" }

$Objects = [System.Collections.Generic.List[string]]::new()
foreach ($file in $LoadstoneFiles) {
    $object = Get-ObjectPath $file.FullName "loadstone"
    if ($file.Extension -eq ".c") { Invoke-Compile $Clang $CFlags $file.FullName $object }
    else { Invoke-Compile $ClangXX $CXXFlags $file.FullName $object }
    $Objects.Add($object)
}

# The Loadstone detour and HDE64 implementations are retained. Only the SDK
# CRT is needed here; compiling the SDK's own Detour/HDE64 sources as well
# would introduce duplicate decoder symbols and an unused second hook layer.
$Crt = Join-Path $ObjDir "nexhen_crtprx.o"
Invoke-Compile $Clang $CFlags (Join-Path $Sdk "source\crtprx.c") $Crt

Write-Host "[LINK] Loadstone.elf"
$LinkArgs = @(
    "-m", "elf_x86_64",
    "--pie",
    "--script", (Join-Path $OO_PS4_TOOLCHAIN "link.x"),
    "-e", "_init",
    "--eh-frame-hdr",
    "-L", (Join-Path $OO_PS4_TOOLCHAIN "lib")
) + $Objects.ToArray() + @(
    $Crt,
    "-lSceSysmodule",
    "-lkernel",
    "-lc++",
    "-lc++abi",
    "-lunwind",
    "-lm",
    "-lpthread",
    "-lSceLibcInternal",
    "-lc",
    "-lkernel",
    "-o", $Elf
)
& $Ld @LinkArgs
if ($LASTEXITCODE -ne 0) { throw "Link failed (exit $LASTEXITCODE)" }

Write-Host "[PACKAGE] Loadstone.prx"
$env:OO_PS4_TOOLCHAIN = $OO_PS4_TOOLCHAIN
if (Test-Path -LiteralPath $Oelf) { Remove-Item -LiteralPath $Oelf -Force }
if (Test-Path -LiteralPath $Prx) { Remove-Item -LiteralPath $Prx -Force }
& $Fself "-in=$Elf" "-out=$Oelf" "--lib=$Prx"
if ($LASTEXITCODE -ne 0) { throw "create-fself failed (exit $LASTEXITCODE)" }
if (-not (Test-Path -LiteralPath $Oelf) -or (Get-Item -LiteralPath $Oelf).Length -le 0) {
    throw "create-fself did not produce a valid intermediate OELF: $Oelf"
}
if (-not (Test-Path -LiteralPath $Prx) -or (Get-Item -LiteralPath $Prx).Length -le 0) {
    throw "create-fself did not produce a non-empty PRX: $Prx"
}

Write-Host "[SUCCESS] Build artifacts:"
Write-Host "  ELF: $Elf"
Write-Host "  OELF: $Oelf"
Write-Host "  PRX: $Prx"
Write-Host ("  PRX size: " + (Get-Item -LiteralPath $Prx).Length + " bytes")
if ($DiagnosticOnly) {
    Write-Host "DIAGNOSTIC ONLY: this PRX only lists loaded modules and resolves the pad export; it installs no hooks and modifies no game memory."
} else {
    Write-Host "Build success does not prove runtime compatibility. Do not load until the BO2 hook path is validated on the target title."
}
