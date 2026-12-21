# Compila l'app con Docker e la avvia nell'emulatore Citra.
#
#   .\tools\citra.ps1                  compila e avvia l'app del branch (NAME nel Software-Manifest)
#   .\tools\citra.ps1 -NoBuild         avvia l'ultimo .3dsx in output\ senza ricompilare
#   .\tools\citra.ps1 -App pokebanca   avvia un'altra app già presente in output\
#
# Citra si cerca in quest'ordine: variabile CITRA_EXE, collegamento "Citra" nel menu Start,
# citra-qt.exe nel PATH. La SD emulata è in %APPDATA%\Citra\sdmc.

param(
    [string]$App,
    [switch]$NoBuild
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot

function Find-Citra {
    if ($env:CITRA_EXE -and (Test-Path -LiteralPath $env:CITRA_EXE)) { return $env:CITRA_EXE }
    $menus = @("$env:APPDATA\Microsoft\Windows\Start Menu\Programs",
               "$env:ProgramData\Microsoft\Windows\Start Menu\Programs")
    $shell = New-Object -ComObject WScript.Shell
    foreach ($m in $menus) {
        $lnk = Get-ChildItem -LiteralPath $m -Recurse -Filter 'Citra*.lnk' -ErrorAction SilentlyContinue |
               Select-Object -First 1
        if ($lnk) {
            $target = $shell.CreateShortcut($lnk.FullName).TargetPath
            if ($target -and (Test-Path -LiteralPath $target)) { return $target }
        }
    }
    $cmd = Get-Command citra-qt.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw "Citra non trovato: imposta la variabile CITRA_EXE con il percorso di citra-qt.exe"
}

if (-not $App) {
    $manifest = Join-Path $repo 'project\meta\Software-Manifest'
    $line = Get-Content -LiteralPath $manifest | Where-Object { $_ -match '^\s*NAME\s*=' } | Select-Object -Last 1
    $App = ($line -replace '^\s*NAME\s*=\s*', '' -replace '\s+#.*$', '').Trim()
}

if (-not $NoBuild) {
    Push-Location $repo
    try {
        docker compose run --rm build
        if ($LASTEXITCODE -ne 0) { throw "Compilazione fallita (codice $LASTEXITCODE)" }
    } finally { Pop-Location }
}

$rom = Join-Path $repo "output\$App.3dsx"
if (-not (Test-Path -LiteralPath $rom)) { throw "File non trovato: $rom" }

$citra = Find-Citra
Write-Host "Avvio $App in Citra ($citra)"
Start-Process -FilePath $citra -ArgumentList "`"$rom`"" -WorkingDirectory (Split-Path -Parent $citra)
