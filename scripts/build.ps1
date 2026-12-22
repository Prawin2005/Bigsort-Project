$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root

if (-not (Get-Command clang -ErrorAction SilentlyContinue) -and (Test-Path "C:\Program Files\LLVM\bin")) {
    $env:Path += ";C:\Program Files\LLVM\bin"
}

New-Item -ItemType Directory -Force build | Out-Null

$Clang = (Get-Command clang -ErrorAction Stop).Source
$LLD = (Get-Command ld.lld -ErrorAction Stop).Source

$Flags = @(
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

$Sources = @(
    @{
        Source = "boot/entry.S"
        Output = "build/entry.o"
    },
    @{
        Source = "kernel/core/boot.c"
        Output = "build/boot.o"
    },
    @{
        Source = "kernel/core/main.c"
        Output = "build/main.o"
    },
    @{
        Source = "drivers/uart/uart.c"
        Output = "build/uart.o"
    }
)

foreach ($Item in $Sources) {

    Write-Host "[BUILD] $($Item.Source)"

    & $Clang @Flags -c $Item.Source -o $Item.Output

    if ($LASTEXITCODE -ne 0) {
        throw "Compilation failed: $($Item.Source)"
    }
}

Write-Host "[LINK] Creating R OS ELF image"

& $LLD `
    -T arch/arm64/linker.ld `
    -nostdlib `
    -static `
    -o build/ros.elf `
    build/entry.o `
    build/boot.o `
    build/main.o `
    build/uart.o

if ($LASTEXITCODE -ne 0) {
    throw "Linking failed"
}

Write-Host "[SUCCESS] R OS ELF image created"
