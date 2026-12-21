$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root

if (-not (Get-Command clang -ErrorAction SilentlyContinue) -and (Test-Path "C:\Program Files\LLVM\bin")) {
    $env:Path += ";C:\Program Files\LLVM\bin"
}

New-Item -ItemType Directory -Force build | Out-Null

$Clang = (Get-Command clang -ErrorAction Stop).Source
$LLD = (Get-Command ld.lld -ErrorAction Stop).Source

$CommonFlags = @(
    "--target=aarch64-none-elf",
    "-mcpu=cortex-a57",
    "-ffreestanding",
    "-fno-builtin",
    "-fno-stack-protector",
    "-fno-pic",
    "-fno-common",
    "-fno-unwind-tables",
    "-fno-asynchronous-unwind-tables",
    "-mgeneral-regs-only",
    "-O2",
    "-Wall",
    "-Wextra",
    "-Werror",
    "-I",
    "drivers/uart"
)

Write-Host "[BUILD] Compiling ARM64 startup assembly..."

& $Clang @CommonFlags -c boot/entry.S -o build/entry.o
if ($LASTEXITCODE -ne 0) { throw "Assembly compilation failed." }

Write-Host "[BUILD] Compiling R OS boot routine..."

& $Clang @CommonFlags -c kernel/core/boot.c -o build/boot.o
if ($LASTEXITCODE -ne 0) { throw "Kernel compilation failed." }

Write-Host "[BUILD] Compiling UART driver..."

& $Clang @CommonFlags -c drivers/uart/uart.c -o build/uart.o
if ($LASTEXITCODE -ne 0) { throw "UART compilation failed." }

Write-Host "[BUILD] Linking R OS ARM64 ELF image..."

& $LLD -T arch/arm64/linker.ld -nostdlib -static `
    -o build/ros.elf `
    build/entry.o `
    build/boot.o `
    build/uart.o

if ($LASTEXITCODE -ne 0) { throw "Kernel linking failed." }

Write-Host ""
Write-Host "[SUCCESS] R OS ELF image created:"
Write-Host "build/ros.elf"
