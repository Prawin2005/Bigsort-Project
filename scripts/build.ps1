param(
    [ValidateSet("NONE", "F01", "F02", "F03", "F04")]
    [string]$FaultCase = "NONE",
    [string]$OutElf = "build/ros.elf"
)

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
    "-I", "drivers/uart",
    "-I", "include",
    "-I", "kernel",
    "-I", "memory",
    "-I", "thread",
    "-I", "tests"
)

if ($FaultCase -ne "NONE") {
    $Flags += "-DROS_FAULT_INJECT_$FaultCase"
    Write-Host "[BUILD] Test-only fault injection enabled: $FaultCase"
}

$Sources = @(
    @{ Source = "boot/entry.S";                    Output = "build/entry.o" },
    @{ Source = "kernel/core/boot.c";              Output = "build/boot.o" },
    @{ Source = "kernel/core/fault_report.c";      Output = "build/fault_report.o" },
    @{ Source = "kernel/core/main.c";              Output = "build/main.o" },
    @{ Source = "kernel/scheduler.c";              Output = "build/scheduler.o" },
    @{ Source = "kernel/scheduler_policy.c";       Output = "build/scheduler_policy.o" },
    @{ Source = "kernel/scheduler_telemetry.c";    Output = "build/scheduler_telemetry.o" },
    @{ Source = "kernel/ipc/ipc_queue.c";          Output = "build/ipc_queue.o" },
    @{ Source = "kernel/ipc/ipc_message.c";        Output = "build/ipc_message.o" },
    @{ Source = "kernel/ipc/ipc_permission.c";     Output = "build/ipc_permission.o" },
    @{ Source = "kernel/ipc/ipc_timeout.c";        Output = "build/ipc_timeout.o" },
    @{ Source = "kernel/ipc/ipc_endpoint.c";       Output = "build/ipc_endpoint.o" },
    @{ Source = "kernel/ipc/ipc_request_reply.c";  Output = "build/ipc_request_reply.o" },
    @{ Source = "drivers/uart/uart.c";             Output = "build/uart.o" },
    @{ Source = "kernel/arch/arm64/vectors.S";     Output = "build/vectors.o" },
    @{ Source = "kernel/arch/arm64/user_mode.S";   Output = "build/user_mode.o" },
    @{ Source = "kernel/arch/arm64/exception.c";   Output = "build/exception.o" },
    @{ Source = "kernel/arch/arm64/gic.c";         Output = "build/gic.o" },
    @{ Source = "kernel/arch/arm64/timer.c";       Output = "build/timer.o" },
    @{ Source = "kernel/arch/arm64/interrupt.c";   Output = "build/interrupt.o" },
    @{ Source = "arch/arm64/context_switch.S";     Output = "build/context_switch.o" },
    @{ Source = "arch/arm64/thread_entry.S";       Output = "build/thread_entry.o" },
    @{ Source = "memory/memory_map.c";             Output = "build/memory_map.o" },
    @{ Source = "memory/page_allocator.c";         Output = "build/page_allocator.o" },
    @{ Source = "memory/paging.c";                 Output = "build/paging.o" },
    @{ Source = "memory/page_table.c";             Output = "build/page_table.o" },
    @{ Source = "memory/address_space.c";          Output = "build/address_space.o" },
    @{ Source = "memory/virtual_memory.c";         Output = "build/virtual_memory.o" },
    @{ Source = "memory/memory_test.c";            Output = "build/memory_test.o" },
    @{ Source = "thread/thread.c";                 Output = "build/thread.o" },
    @{ Source = "thread/thread_context.c";         Output = "build/thread_context.o" },
    @{ Source = "thread/thread_queue.c";           Output = "build/thread_queue.o" },
    @{ Source = "tests/test_address_space.c";      Output = "build/test_address_space.o" },
    @{ Source = "tests/test_memory_permissions.c"; Output = "build/test_memory_permissions.o" },
    @{ Source = "tests/test_process_isolation.c";  Output = "build/test_process_isolation.o" },
    @{ Source = "tests/test_threads.c";            Output = "build/test_threads.o" },
    @{ Source = "tests/scheduler_test.c";          Output = "build/scheduler_test.o" },
    @{ Source = "tests/preemption_test.c";         Output = "build/preemption_test.o" },
    @{ Source = "tests/workload_test.c";           Output = "build/workload_test.o" },
    @{ Source = "tests/test_ipc.c";                Output = "build/test_ipc.o" }
)

$Objects = @()
foreach ($Item in $Sources) {
    Write-Host "[BUILD] $($Item.Source)"
    & $Clang @Flags -c $Item.Source -o $Item.Output
    if ($LASTEXITCODE -ne 0) {
        throw "Compilation failed: $($Item.Source)"
    }
    $Objects += $Item.Output
}

Write-Host "[LINK] Creating R OS ELF image: $OutElf"

& $LLD `
    -T arch/arm64/linker.ld `
    -nostdlib `
    -static `
    -o $OutElf `
    @Objects

if ($LASTEXITCODE -ne 0) {
    throw "Linking failed"
}

Write-Host "[SUCCESS] R OS ELF image created: $OutElf"
