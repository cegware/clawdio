<#
.SYNOPSIS
    Builds the ClawdIO Windows installer end-to-end: Python venv -> PyInstaller onedir build
    -> Inno Setup compile -> installer/dist/ClawdIOSetup.exe (or whatever clawdio.iss names it).

.DESCRIPTION
    Run this from the repository root (or anywhere -- it resolves paths relative to its own
    location, not the caller's CWD):

        powershell -ExecutionPolicy Bypass -File installer\build.ps1

    Design choices (documented per the task spec):
      - Uses a dedicated venv at installer\.venv rather than the system Python. This keeps the
        build's dependency set reproducible and avoids polluting / being polluted by whatever
        the developer has globally installed. Delete installer\.venv to force a clean rebuild.
      - Fails fast: every step is checked for a non-zero exit code (or thrown exception) and the
        script aborts immediately with a clear message. This is a release-pipeline script for an
        open-source project -- a silent partial failure here means shipping a broken installer.
      - If Inno Setup's ISCC.exe cannot be found, the PyInstaller build still completes (the
        onedir app in installer\dist\ClawdIO\ is still useful on its own), but the script prints
        a clear actionable message and exits non-zero instead of silently skipping installer
        creation.
#>

[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

function Write-Step {
    param([string]$Message)
    Write-Host ""
    Write-Host "==> $Message" -ForegroundColor Cyan
}

function Write-ErrorAndExit {
    param([string]$Message)
    Write-Host ""
    Write-Host "ERROR: $Message" -ForegroundColor Red
    exit 1
}

function Invoke-Checked {
    <#
        Runs a native command and throws (aborting the script, since $ErrorActionPreference =
        'Stop' plus explicit checks below) if it returns a non-zero exit code. PowerShell does
        NOT automatically treat a non-zero exit code from a native exe as a terminating error,
        so this wrapper is required for real fail-fast behavior.
    #>
    param(
        [Parameter(Mandatory = $true)][string]$Exe,
        [Parameter(Mandatory = $true)][string[]]$Arguments,
        [string]$StepName = $Exe
    )
    Write-Host "    $Exe $($Arguments -join ' ')" -ForegroundColor DarkGray
    & $Exe @Arguments
    $exitCode = $LASTEXITCODE
    if ($exitCode -ne 0) {
        Write-ErrorAndExit "$StepName failed with exit code $exitCode."
    }
}

# ---------------------------------------------------------------------------
# Resolve paths (independent of caller's current directory)
# ---------------------------------------------------------------------------
$InstallerDir = $PSScriptRoot
$RepoRoot     = Resolve-Path (Join-Path $InstallerDir "..") | Select-Object -ExpandProperty Path
$VenvDir      = Join-Path $InstallerDir ".venv"
$VenvPython   = Join-Path $VenvDir "Scripts\python.exe"
$RequirementsFile = Join-Path $RepoRoot "daemon\requirements.txt"
$SpecFile     = Join-Path $InstallerDir "clawdio.spec"
$IssFile      = Join-Path $InstallerDir "clawdio.iss"
$DistPath     = Join-Path $InstallerDir "dist"
$WorkPath     = Join-Path $InstallerDir "build"

Write-Host "ClawdIO build script"
Write-Host "  Repo root : $RepoRoot"
Write-Host "  Installer : $InstallerDir"

if (-not (Test-Path $RequirementsFile)) {
    Write-ErrorAndExit "Could not find $RequirementsFile -- are you sure this checkout is intact?"
}
if (-not (Test-Path $SpecFile)) {
    Write-ErrorAndExit "Could not find $SpecFile."
}

# ---------------------------------------------------------------------------
# 1. Create / reuse a venv dedicated to the build, then install dependencies into it.
# ---------------------------------------------------------------------------
Write-Step "Setting up build virtual environment"

$systemPython = Get-Command python -ErrorAction SilentlyContinue
if (-not $systemPython) {
    Write-ErrorAndExit "python was not found on PATH. Install Python 3.12+ from https://python.org and re-run."
}

if (-not (Test-Path $VenvPython)) {
    Write-Host "    Creating venv at $VenvDir"
    Invoke-Checked -Exe "python" -Arguments @("-m", "venv", $VenvDir) -StepName "python -m venv"
} else {
    Write-Host "    Reusing existing venv at $VenvDir"
}

if (-not (Test-Path $VenvPython)) {
    Write-ErrorAndExit "venv creation appeared to succeed but $VenvPython is missing."
}

Write-Step "Installing dependencies (daemon/requirements.txt + pyinstaller)"
Invoke-Checked -Exe $VenvPython -Arguments @("-m", "pip", "install", "--upgrade", "pip") -StepName "pip upgrade"
Invoke-Checked -Exe $VenvPython -Arguments @("-m", "pip", "install", "-r", $RequirementsFile, "pyinstaller") -StepName "pip install"

# ---------------------------------------------------------------------------
# 2. Run PyInstaller against installer/clawdio.spec
# ---------------------------------------------------------------------------
Write-Step "Running PyInstaller (onedir build)"

if (Test-Path $DistPath) {
    Write-Host "    Removing previous dist output at $DistPath"
    Remove-Item -Recurse -Force $DistPath -Confirm:$false
}
if (Test-Path $WorkPath) {
    Write-Host "    Removing previous work output at $WorkPath"
    Remove-Item -Recurse -Force $WorkPath -Confirm:$false
}

Push-Location $RepoRoot
try {
    Invoke-Checked -Exe $VenvPython -Arguments @(
        "-m", "PyInstaller",
        $SpecFile,
        "--distpath", $DistPath,
        "--workpath", $WorkPath,
        "--noconfirm"
    ) -StepName "PyInstaller"
} finally {
    Pop-Location
}

$BuiltExe = Join-Path $DistPath "ClawdIO\ClawdIO.exe"
if (-not (Test-Path $BuiltExe)) {
    Write-ErrorAndExit "PyInstaller reported success but $BuiltExe was not found. Aborting."
}
Write-Host "    Built: $BuiltExe" -ForegroundColor Green

# ---------------------------------------------------------------------------
# 3. Locate Inno Setup's ISCC.exe and compile the installer script.
# ---------------------------------------------------------------------------
Write-Step "Locating Inno Setup (ISCC.exe)"

$isccCandidates = @()

$onPath = Get-Command iscc.exe -ErrorAction SilentlyContinue
if ($onPath) {
    $isccCandidates += $onPath.Source
}

$standardInstallPath = "C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
if (Test-Path $standardInstallPath) {
    $isccCandidates += $standardInstallPath
}

$standardInstallPath64 = "C:\Program Files\Inno Setup 6\ISCC.exe"
if (Test-Path $standardInstallPath64) {
    $isccCandidates += $standardInstallPath64
}

$iscc = $isccCandidates | Select-Object -First 1

if (-not $iscc) {
    Write-Host ""
    Write-Host "Inno Setup (ISCC.exe) was not found on PATH or in the standard install location." -ForegroundColor Yellow
    Write-Host "The PyInstaller onedir build succeeded and is available at:" -ForegroundColor Yellow
    Write-Host "    $DistPath\ClawdIO\" -ForegroundColor Yellow
    Write-Host ""
    Write-Host "To produce the final ClawdIO installer .exe, install Inno Setup 6 from:" -ForegroundColor Yellow
    Write-Host "    https://jrsoftware.org/isdl.php" -ForegroundColor Yellow
    Write-Host "and re-run this script." -ForegroundColor Yellow
    exit 1
}

Write-Host "    Found: $iscc"

if (-not (Test-Path $IssFile)) {
    Write-ErrorAndExit "Could not find $IssFile."
}

Write-Step "Compiling installer with Inno Setup"
Invoke-Checked -Exe $iscc -Arguments @($IssFile) -StepName "ISCC"

Write-Step "Build complete"
Write-Host "Onedir app : $DistPath\ClawdIO\ClawdIO.exe" -ForegroundColor Green
Write-Host "Installer  : see installer\dist\ (OutputDir set in clawdio.iss)" -ForegroundColor Green
