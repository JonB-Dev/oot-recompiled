# Does the traced lighting stop where a texture pack's drawn edge stops?
#
#   tools\harness\packedge.ps1 -Tag edge
#
# The user, 2026-10-07, two frames of a Hyrule Field cliff at noon with the pack on: the rock is
# drawn well above the line where the Shadows view says the surface ends, and that line is jagged.
# Patch 0024 makes the traced alpha test read the replacement at the coordinate the raster reads.
# This takes the ordinary picture and the Shadows view from the same frozen frame of the same
# arrival, so the edge can be compared in place rather than argued about. (It also took the Shadows
# view on the Experiment row's rung 34, the old raw coordinate, until that row was removed on
# 2026-12-03.)
#
# THE ARRIVAL IS abshots.ps1's, for the same reasons: the entrance is given twice (a launch warp
# lapses in the intro and the queued copy is taken after the dwell), the game's random numbers are
# seeded, the clock is set to noon on arrival, and the game freezes itself a fixed number of updates
# after arriving (the update stops, the draw runs on), so every capture is the same frame.
# `--rt-debug shadow` is the Shadows view.
#
# Runs the INSTALLED copy (the pack's path is short there; see texturepack.ps1) with autosave, save
# on quit and resume on start off, and puts the settings and lighting files back exactly as they
# were, crash or not.
# Its streams are redirected to files here, which the program keeps, so the trace can be read live.
param(
    [string]$Tag = "edge",
    [string]$Entrance = "0x00CD",
    [uint32]$FreezeTicks = 100,
    [string]$Clock = "0x8000",
    # Which pack, as the row counts them (1 is the first in the folder's sorted list), and the
    # detail row's step (0 Quarter, 1 Half, 2 Full since 2026-10-08). -PictureOnly takes just the ordinary picture,
    # for comparing the same frozen frame across pack formats (2026-10-07: PNG folder, DDS folder,
    # .rtz).
    [int]$Pack = 1,
    [int]$Detail = 2,
    [switch]$PictureOnly,
    [string]$Exe = "$env:LOCALAPPDATA\OoT Recompiled\bin\OoTRecompiled.exe"
)

. (Join-Path $PSScriptRoot 'drive.ps1')
$out = Join-Path $script:HarnessOut 'packs'
New-Item -ItemType Directory -Force -Path $out | Out-Null

if (Get-Process OoTRecompiled -ErrorAction SilentlyContinue) {
    Write-Output "PACKEDGE_FAIL the program is already running; close it first (it may be the user's game)"
    exit 1
}

$data = Split-Path -Parent (Split-Path -Parent $Exe)
$settingsFile = Join-Path $data 'settings.txt'
$savedSettings = if (Test-Path $settingsFile) { @(Get-Content $settingsFile) } else { $null }
# The lighting file too: setting a rung through the Debugging menu SAVES it (the menu says "Saved
# as you change it"), and the first version of this script left the person's file on rung 34.
$lightingFile = Join-Path $data 'lighting.txt'
$savedLighting = if (Test-Path $lightingFile) { @(Get-Content $lightingFile) } else { $null }

function Take {
    param([string]$name, [string[]]$extra)
    $err = Join-Path $out "$Tag-$name.stderr.txt"
    $std = Join-Path $out "$Tag-$name.stdout.txt"
    $launch = @('--play', '--warp', "$Entrance,$Entrance", '--dwell', '100', '--seed', '1',
                '--freeze', "$Entrance,$FreezeTicks", '--freeze-clock', $Clock) + $extra
    $p = Start-Process -FilePath $Exe -WorkingDirectory (Split-Path -Parent $Exe) -ArgumentList $launch `
            -RedirectStandardOutput $std -RedirectStandardError $err -PassThru
    try {
        Find-Game $p.Id | Out-Null
        Enter-Play
        $frozen = $false
        for ($i = 0; $i -lt 120; $i++) {
            if ($p.HasExited) { break }
            $trace = Get-Content $err -ErrorAction SilentlyContinue
            if ($trace | Where-Object { $_ -match '^\[shot\] frozen' }) { $frozen = $true; break }
            Start-Sleep -Seconds 1
        }
        if (-not $frozen) { Write-Output "$name : never froze, capture not taken"; return }
        Start-Sleep -Seconds 1
        Shot (Join-Path $out "$Tag-$name.png")
    }
    finally {
        if (-not $p.HasExited) { Close-Game $p.Id | Out-Null }
        Start-Sleep -Seconds 2
    }
}

try {
    $lines = @()
    $forced = @{ texturepack = "$Pack"; texturedetail = "$Detail"; autosave = '0'; saveonquit = '0'; resumeonstart = '0' }
    if ($null -ne $savedSettings) {
        $lines = $savedSettings | Where-Object {
            $line = $_
            -not ($forced.Keys | Where-Object { $line -match "^\s*$_\s*=" })
        }
    }
    foreach ($k in $forced.Keys) { $lines += "$k = $($forced[$k])" }
    Set-Content -Path $settingsFile -Value $lines -Encoding ASCII

    Take 'picture' @()
    if (-not $PictureOnly) {
        Take 'shadows' @('--rt-debug', 'shadow')
    }
}
finally {
    if ($null -ne $savedSettings) { Set-Content -Path $settingsFile -Value $savedSettings -Encoding ASCII }
    if ($null -ne $savedLighting) { Set-Content -Path $lightingFile -Value $savedLighting -Encoding ASCII }
}
Write-Output "=== $Tag : captures under $out ($Tag-picture, $Tag-shadows) ==="
