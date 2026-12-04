$ErrorActionPreference = 'Stop'

$RecompRoot = "C:\Users\honeybun\home\foragy\BanjoOnline\BanjoCoop\vendor\BanjoRecomp"
$PatchesDir = Join-Path $RecompRoot "patches"
$Clang = "C:\Program Files\LLVM\bin\clang.exe"
$Lld = "C:\Program Files\LLVM\bin\ld.lld.exe"

Push-Location $PatchesDir
try {
    $CFlags = @(
        '-target', 'mips', '-mips2', '-mabi=32', '-O2', '-G0',
        '-mno-abicalls', '-mno-odd-spreg', '-mno-check-zero-division',
        '-fomit-frame-pointer', '-ffast-math', '-fno-unsafe-math-optimizations',
        '-fno-builtin-memset', '-funsigned-char', '-fno-builtin-sinf', '-fno-builtin-cosf',
        '-Wall', '-Wextra', '-Wno-incompatible-library-redeclaration', '-Wno-unused-parameter',
        '-Wno-unknown-pragmas', '-Wno-unused-variable', '-Wno-missing-braces',
        '-Wno-unsupported-floating-point-opt', '-Wno-error=incompatible-pointer-types',
        '-Wno-cast-function-type-mismatch', '-Werror=pointer-bool-conversion'
    )
    $CppFlags = @(
        '-nostdinc', '-D_LANGUAGE_C', '-DMIPS', '-DF3DEX_GBI',
        '-I', '../lib/bk-decomp/include',
        '-I', '../lib/bk-decomp/include/2.0L',
        '-I', '../lib/bk-decomp/include/2.0L/PR',
        '-I', '../lib/rt64/include',
        '-I', '../lib/N64ModernRuntime/ultramodern/include'
    )

    $Objs = @()
    $Srcs = Get-ChildItem -Filter "*.c"
    foreach ($s in $Srcs) {
        $obj = $s.Name -replace '\.c$', '.o'
        & $Clang @CFlags @CppFlags $s.Name -c -o $obj
        if ($LASTEXITCODE -ne 0) { throw "clang failed on $($s.Name)" }
        $Objs += $obj
    }

    $LdFlags = @('-nostdlib', '-T', 'patches.ld', '-T', 'syms.ld', '-Map', 'patches.map', '--unresolved-symbols=ignore-all', '--emit-relocs')
    & $Lld @Objs @LdFlags -o 'patches.elf'
    if ($LASTEXITCODE -ne 0) { throw "ld.lld failed" }
    Write-Host "Built patches.elf"
}
finally {
    Pop-Location
}
