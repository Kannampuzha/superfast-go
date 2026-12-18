# =====================================================================
#  SuperFast Go - Undo-LowDataMode.ps1
#  Puts every setting back exactly as it was before Enable-LowDataMode.ps1.
#  Use it when you are back on unlimited Wi-Fi (for example to install
#  a month of updates), then run Enable again before going back to 4G.
# =====================================================================
param([switch]$KeepTask)

$ErrorActionPreference = 'Continue'
$ProgressPreference    = 'SilentlyContinue'
function Out-Line([string]$s) { try { [Console]::Out.WriteLine($s); [Console]::Out.Flush() } catch {} }
function Step([string]$id, [string]$status, [string]$text) { Out-Line ("STEP|{0}|{1}|{2}" -f $id, $status, $text) }
function Log([string]$text) { Out-Line ("LOG|" + $text) }

$me = [Security.Principal.WindowsIdentity]::GetCurrent()
$isAdmin = (New-Object Security.Principal.WindowsPrincipal($me)).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
$selfPath = $PSCommandPath
if ([Environment]::Is64BitOperatingSystem -and -not [Environment]::Is64BitProcess -and $selfPath) {
    $ps64 = Join-Path $env:windir 'Sysnative\WindowsPowerShell\v1.0\powershell.exe'
    if (Test-Path $ps64) { & $ps64 -NoProfile -ExecutionPolicy Bypass -File $selfPath; exit $LASTEXITCODE }
}
if (-not $isAdmin) {
    if ($selfPath) {
        try { Start-Process powershell.exe -ArgumentList ('-NoProfile -ExecutionPolicy Bypass -File "' + $selfPath + '"') -Verb RunAs | Out-Null }
        catch { Write-Host 'Administrator permission was refused. Nothing was changed.' -ForegroundColor Red }
    }
    exit 1
}

$DataDir    = Join-Path ([Environment]::GetFolderPath('CommonApplicationData')) 'SuperFastGo'
$BackupFile = Join-Path $DataDir 'backup.clixml'

# 1. Stop the auto re-apply task first, so it cannot undo the undo.
Step 'persist' 'RUN' 'Removing the automatic re-apply task'
if (-not $KeepTask) { & schtasks.exe /Delete /TN 'SuperFastGo\Reapply' /F 2>$null | Out-Null }
Step 'persist' 'OK' 'Automatic re-apply task removed'

$Backup = @{}
if (Test-Path $BackupFile) { try { $Backup = Import-Clixml $BackupFile } catch {} }

# 2. Registry values (services' Start values are included here)
Step 'registry' 'RUN' 'Restoring Windows settings'
$restored = 0
$services = @()
foreach ($k in @($Backup.Keys)) {
    $e = $Backup[$k]
    if ($e.Kind -ne 'reg') { continue }
    try {
        if ($e.Existed) {
            if (-not (Test-Path -LiteralPath $e.Path)) { New-Item -Path $e.Path -Force | Out-Null }
            $type = if ($e.Type) { $e.Type } else { 'DWord' }
            New-ItemProperty -LiteralPath $e.Path -Name $e.Name -Value $e.Value -PropertyType $type -Force -ErrorAction Stop | Out-Null
        } elseif (Test-Path -LiteralPath $e.Path) {
            Remove-ItemProperty -LiteralPath $e.Path -Name $e.Name -ErrorAction SilentlyContinue
        }
        $restored++
        if ($e.Path -match '\\Services\\([^\\]+)$' -and $e.Name -eq 'Start') { $services += $Matches[1] }
    } catch { Log ("  could not restore {0}\{1}" -f $e.Path, $e.Name) }
}
foreach ($s in $services) { try { Start-Service -Name $s -ErrorAction SilentlyContinue } catch {} }
Step 'registry' 'OK' "$restored settings restored"

# 3. Scheduled tasks
Step 'tasks' 'RUN' 'Turning Windows background tasks back on'
$tn = 0
foreach ($k in @($Backup.Keys)) {
    $e = $Backup[$k]
    if ($e.Kind -eq 'task' -and $e.WasEnabled) {
        try { Enable-ScheduledTask -TaskPath $e.TaskPath -TaskName $e.TaskName -ErrorAction Stop | Out-Null; $tn++ } catch {}
    }
}
Step 'tasks' 'OK' "$tn background tasks re-enabled"

# 4. Browser shortcuts
Step 'shortcuts' 'RUN' 'Restoring browser shortcuts'
$shell = New-Object -ComObject WScript.Shell
$ln = 0
foreach ($k in @($Backup.Keys)) {
    $e = $Backup[$k]
    if ($e.Kind -eq 'lnk' -and (Test-Path -LiteralPath $e.Path)) {
        try { $sc = $shell.CreateShortcut($e.Path); $sc.Arguments = [string]$e.Args; $sc.Save(); $ln++ } catch {}
    }
}
Step 'shortcuts' 'OK' "$ln shortcuts restored"

# 5. Wi-Fi networks back to unrestricted (Windows re-detects phone hotspots by itself)
Step 'wifi' 'RUN' 'Setting saved Wi-Fi networks back to normal'
$wlanDir = Join-Path $env:ProgramData 'Microsoft\Wlansvc\Profiles\Interfaces'
$wn = 0
if (Test-Path $wlanDir) {
    Get-ChildItem -Path $wlanDir -Recurse -Filter '*.xml' -ErrorAction SilentlyContinue | ForEach-Object {
        try {
            [xml]$x = Get-Content -LiteralPath $_.FullName -Raw
            $n = [string]$x.WLANProfile.name
            if ($n) { & netsh.exe wlan set profileparameter name="$n" cost=Unrestricted 2>$null | Out-Null; if ($LASTEXITCODE -eq 0) { $wn++ } }
        } catch {}
    }
}
Step 'wifi' 'OK' "$wn Wi-Fi networks set back to unrestricted"

# 6. Firefox user.js blocks and hosts-file ad block
Step 'files' 'RUN' 'Removing Firefox tweaks and ad-block list'
$pattern = '(?s)\r?\n?// >>> SuperFastGo.*?// <<< SuperFastGo\r?\n?'
Get-ChildItem 'C:\Users' -Directory -ErrorAction SilentlyContinue | ForEach-Object {
    $roots = @(Join-Path $_.FullName 'AppData\Roaming\Mozilla\Firefox\Profiles')
    Get-ChildItem (Join-Path $_.FullName 'AppData\Local\Packages') -Directory -Filter 'Mozilla.Firefox*' -ErrorAction SilentlyContinue |
        ForEach-Object { $roots += (Join-Path $_.FullName 'LocalCache\Roaming\Mozilla\Firefox\Profiles') }
    foreach ($r in $roots) {
        Get-ChildItem -LiteralPath $r -Filter 'user.js' -Recurse -Depth 1 -ErrorAction SilentlyContinue | ForEach-Object {
            $t = [IO.File]::ReadAllText($_.FullName)
            $n = [regex]::Replace($t, $pattern, '')
            if ($n -ne $t) {
                if ($n.Trim().Length -eq 0) { Remove-Item -LiteralPath $_.FullName -Force } else { [IO.File]::WriteAllText($_.FullName, $n) }
            }
        }
    }
}
$HostsPath = Join-Path $env:SystemRoot 'System32\drivers\etc\hosts'
try {
    $h = [IO.File]::ReadAllText($HostsPath)
    $h2 = [regex]::Replace($h, '(?s)\r?\n?# >>> SuperFastGo ad block.*?# <<< SuperFastGo ad block\r?\n?', '')
    if ($h2 -ne $h) { [IO.File]::WriteAllText($HostsPath, $h2, [Text.Encoding]::ASCII); & ipconfig.exe /flushdns | Out-Null }
    Step 'files' 'OK' 'Firefox and ad-block changes removed'
} catch { Step 'files' 'WARN' 'Could not edit the hosts file (antivirus?)' }

# 7. Remove everything SuperFast Go left behind (= full uninstall; the app itself is just one .exe):
#    the sign-in check-up entry of every user, and the ProgramData folder (backup, task script, lists).
Get-ChildItem 'Registry::HKEY_USERS' -ErrorAction SilentlyContinue | ForEach-Object {
    $run = "Registry::HKEY_USERS\$($_.PSChildName)\Software\Microsoft\Windows\CurrentVersion\Run"
    if (Test-Path -LiteralPath $run) { Remove-ItemProperty -LiteralPath $run -Name 'SuperFastGo' -ErrorAction SilentlyContinue }
}
if (-not $KeepTask) {
    try { Remove-Item -LiteralPath $DataDir -Recurse -Force -ErrorAction Stop } catch { try { Remove-Item $BackupFile -Force -ErrorAction SilentlyContinue } catch {} }
} else {
    try { Remove-Item $BackupFile -Force -ErrorAction SilentlyContinue } catch {}
}
Out-Line 'DONE|ok'
if ($selfPath -and [Environment]::UserInteractive -and -not [Console]::IsOutputRedirected) {
    Write-Host "`nEverything is back to normal. Restart the PC to finish." -ForegroundColor Yellow
    Read-Host 'Press Enter to close' | Out-Null
}
