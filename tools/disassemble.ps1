[CmdletBinding()]
param([string]$GhidraHome = $env:GHIDRA_HOME)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
if (!$GhidraHome) {
    $referenceTools = Join-Path (Split-Path $root) 'Reverse engineering firmware ECROS-5300VI/.toolchain'
    $GhidraHome = Get-ChildItem -LiteralPath $referenceTools -Directory -Filter 'ghidra_*_PUBLIC' -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending | Select-Object -First 1 -ExpandProperty FullName
}
if (!$GhidraHome) { throw 'Set GHIDRA_HOME or pass -GhidraHome.' }
$analyzer = Join-Path $GhidraHome 'support/analyzeHeadless.bat'
$image = Join-Path $root 'src_firmware/PRODUCT_UV_5400_RU.bin'
if ((Get-FileHash -LiteralPath $image).Hash -ne '90C38DEF685CCEDC075E59FF1DFBE182E054623F4DD69D117BAED6152CEEF6C5') {
    throw 'Unexpected PE-5400UV 3.17.0 image SHA-256.'
}
$project = Join-Path $root 'build/ghidra'
$output = Join-Path $root 'analysis/disassembly'
$null = New-Item -ItemType Directory -Force $project, $output
# cmd.exe can drop quote protection when a script argument contains a path with spaces.
# Use paths relative to a known working directory for the headless JVM.
Push-Location -LiteralPath $root
try {
    & $analyzer 'build/ghidra' 'PE5400UV' -import 'src_firmware/PRODUCT_UV_5400_RU.bin' -overwrite `
        -loader BinaryLoader -loader-baseAddr 'CODE:0000' -processor '8051:BE:16:default' `
        -scriptPath 'tools/ghidra' -preScript PE5400Listing.java seed 'build/executed_addresses.txt' `
        -postScript PE5400Listing.java export 'analysis/disassembly' |
        Tee-Object -FilePath 'build/ghidra.log' | Select-Object -Last 30
    if ($LASTEXITCODE -ne 0) { throw "Ghidra exited with code $LASTEXITCODE." }
    $log = Get-Content -Raw 'build/ghidra.log'
    if ($log -notmatch 'PE5400_SEED_OK' -or $log -notmatch 'PE5400_LISTING_OK' -or $log -match 'SCRIPT ERROR') {
        throw 'Ghidra script failed. See build/ghidra.log.'
    }
} finally {
    Pop-Location
}
