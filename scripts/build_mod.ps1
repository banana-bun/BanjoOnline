$ErrorActionPreference = 'Stop'

$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Push-Location $Root
try {
    $LlvmBin = 'C:\Program Files\LLVM\bin'
    $Clang = Join-Path $LlvmBin 'clang.exe'
    $Lld = Join-Path $LlvmBin 'ld.lld.exe'
    $ModTool = Join-Path $Root 'build-tools\Release\RecompModTool.exe'

    if (-not (Test-Path $Clang)) { throw "clang.exe not found at $Clang" }
    if (-not (Test-Path $Lld)) { throw "ld.lld.exe not found at $Lld" }
    if (-not (Test-Path $ModTool)) { throw "RecompModTool.exe not found at $ModTool" }

    $BuildDir = Join-Path $Root 'build'
    $Template = Join-Path $Root 'vendor\BKRecompModTemplate'
    $LdScript = Join-Path $Template 'mod.ld'
    $Target = Join-Path $BuildDir 'mod.elf'

    New-Item -ItemType Directory -Path $BuildDir -Force | Out-Null

    $ArchFlags = @(
        '-target', 'mips', '-mips2', '-mabi=32', '-O2', '-G0',
        '-mno-abicalls', '-mno-odd-spreg', '-mno-check-zero-division',
        '-fomit-frame-pointer', '-ffast-math', '-fno-unsafe-math-optimizations',
        '-fno-builtin-memset', '-funsigned-char', '-fno-builtin-sinf', '-fno-builtin-cosf'
    )
    $WarnFlags = @(
        '-Wall', '-Wextra', '-Wno-incompatible-library-redeclaration', '-Wno-unused-parameter',
        '-Wno-unknown-pragmas', '-Wno-unused-variable', '-Wno-missing-braces',
        '-Wno-unsupported-floating-point-opt', '-Werror=section', '-Wno-visibility'
    )
    $CFlags = $ArchFlags + $WarnFlags + @('-D_LANGUAGE_C', '-nostdinc', '-ffunction-sections')
    $CppFlags = @(
        '-nostdinc', '-DMIPS', '-DF3DEX_GBI',
        '-I', 'src/native/include',
        '-I', "$Template/include",
        '-I', "$Template/include/dummy_headers",
        '-I', "$Template/bk-decomp/include",
        '-I', "$Template/bk-decomp/include/2.0L",
        '-I', "$Template/bk-decomp/include/2.0L/PR"
    )

    $CSrcs = Get-ChildItem -Path (Join-Path $Root 'src\mod') -Filter '*.c' -Recurse
    $Objs = @()
    foreach ($src in $CSrcs) {
        $rel = $src.FullName.Substring($Root.Length + 1)
        $obj = Join-Path $BuildDir ($rel -replace '\.c$', '.o')
        $objDir = Split-Path -Parent $obj
        New-Item -ItemType Directory -Path $objDir -Force | Out-Null

        Write-Host "CC $rel"
        & $Clang @CFlags @CppFlags $src.FullName -c -o $obj
        if ($LASTEXITCODE -ne 0) { throw "clang failed on $rel" }
        $Objs += $obj
    }

    Write-Host "LD build/mod.elf"
    $LdFlags = @(
        '-nostdlib', '-T', $LdScript, '-Map', (Join-Path $BuildDir 'mod.map'),
        '--unresolved-symbols=ignore-all', '--emit-relocs', '-e', '0', '--no-nmagic', '-gc-sections'
    )
    & $Lld @Objs @LdFlags -o $Target
    if ($LASTEXITCODE -ne 0) { throw "ld.lld failed" }

    Write-Host "RecompModTool config/mod.toml build"
    & $ModTool (Join-Path $Root 'config\mod.toml') $BuildDir
    if ($LASTEXITCODE -ne 0) { throw "RecompModTool failed" }

    Write-Host "Built: $(Join-Path $BuildDir 'banjocoop.nrm')"
}
finally {
    Pop-Location
}
