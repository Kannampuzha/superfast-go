# =====================================================================
#  SuperFast Go - Lock-Brave.ps1
#  Permanently locks Brave into low-bandwidth mode with browser policies
#  (policies survive Brave updates; settings pages show "managed").
#  Undo-LowDataMode.ps1 also reverts everything done here.
# =====================================================================
$ErrorActionPreference = 'Continue'
function Out-Line([string]$s) { try { [Console]::Out.WriteLine($s); [Console]::Out.Flush() } catch {} }
function Step([string]$id, [string]$status, [string]$text) { Out-Line ("STEP|{0}|{1}|{2}" -f $id, $status, $text) }

$me = [Security.Principal.WindowsIdentity]::GetCurrent()
$isAdmin = (New-Object Security.Principal.WindowsPrincipal($me)).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) {
    if ($PSCommandPath) { try { Start-Process powershell.exe -ArgumentList ('-NoProfile -ExecutionPolicy Bypass -File "' + $PSCommandPath + '"') -Verb RunAs | Out-Null } catch {} }
    exit 1
}

if ([Environment]::UserInteractive -and -not [Console]::IsOutputRedirected) {
    Write-Host 'This adds Brave policies that turn off page preloading, autoplay, search suggestions, Rewards,' -ForegroundColor Cyan
    Write-Host 'Wallet, VPN, Leo AI, Brave News and usage pings, and adds low-data flags to Brave shortcuts.' -ForegroundColor Cyan
    Write-Host 'Undo-LowDataMode.ps1 reverts it.' -ForegroundColor Yellow
    if ((Read-Host 'Continue? Type Y and press Enter') -notmatch '^\s*[Yy]') { Write-Host 'Nothing was changed.'; exit 0 }
}

$DataDir    = Join-Path ([Environment]::GetFolderPath('CommonApplicationData')) 'SuperFastGo'
$BackupFile = Join-Path $DataDir 'backup.clixml'
if (-not (Test-Path $DataDir)) { New-Item -ItemType Directory -Path $DataDir -Force | Out-Null }
$Backup = @{}
if (Test-Path $BackupFile) { try { $Backup = Import-Clixml $BackupFile } catch {} }

function Set-Reg([string]$path, [string]$name, $value) {
    $key = "REG|$path|$name"
    if (-not $Backup.ContainsKey($key)) {
        $entry = @{ Kind = 'reg'; Path = $path; Name = $name; Existed = $false; Value = $null; Type = $null }
        if (Test-Path -LiteralPath $path) {
            $k = Get-Item -LiteralPath $path
            if ($k.GetValueNames() -contains $name) { $entry.Existed = $true; $entry.Value = $k.GetValue($name); $entry.Type = $k.GetValueKind($name).ToString() }
        }
        $Backup[$key] = $entry
    }
    # Test-Path first: "New-Item -Force" on an existing key would wipe its other values
    if (-not (Test-Path -LiteralPath $path)) { New-Item -Path $path -Force | Out-Null }
    New-ItemProperty -LiteralPath $path -Name $name -Value $value -PropertyType DWord -Force | Out-Null
}

Step 'brave' 'RUN' 'Locking Brave into low-data mode'
$p = 'HKLM:\SOFTWARE\Policies\BraveSoftware\Brave'
Set-Reg $p 'NetworkPredictionOptions' 2   # never preload pages
Set-Reg $p 'BackgroundModeEnabled'    0   # nothing keeps running after Brave is closed
Set-Reg $p 'BraveRewardsDisabled'     1
Set-Reg $p 'BraveWalletDisabled'      1
Set-Reg $p 'BraveVPNDisabled'         1
Set-Reg $p 'BraveAIChatEnabled'       0   # Leo AI
Set-Reg $p 'BraveNewsDisabled'        1   # news feed on new tab
Set-Reg $p 'BraveTalkDisabled'        1
Set-Reg $p 'BraveP3AEnabled'          0   # anonymous usage pings
Set-Reg $p 'BraveStatsPingEnabled'    0
Set-Reg $p 'BraveWebDiscoveryEnabled' 0
Set-Reg $p 'AutoplayAllowed'          0   # boolean policy: 0 = videos never autoplay
Set-Reg $p 'SearchSuggestEnabled'     0   # no network call per key press
Set-Reg $p 'DefaultAdsSetting'        2   # block intrusive ads everywhere
Set-Reg $p 'MetricsReportingEnabled'  0

# Shortcut flags on every Brave shortcut (desktop, Start menu, taskbar), not only the desktop one
$flags = '--disable-background-networking --dns-prefetch-disable --disable-component-update'
$dirs = @([Environment]::GetFolderPath('CommonDesktopDirectory'), [Environment]::GetFolderPath('CommonStartMenu'))
Get-ChildItem 'C:\Users' -Directory -ErrorAction SilentlyContinue | ForEach-Object {
    $dirs += (Join-Path $_.FullName 'Desktop'), (Join-Path $_.FullName 'OneDrive\Desktop'),
             (Join-Path $_.FullName 'AppData\Roaming\Microsoft\Windows\Start Menu'),
             (Join-Path $_.FullName 'AppData\Roaming\Microsoft\Internet Explorer\Quick Launch')
}
$shell = New-Object -ComObject WScript.Shell
$n = 0
foreach ($d in ($dirs | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -Unique)) {
    Get-ChildItem -LiteralPath $d -Filter '*.lnk' -Recurse -ErrorAction SilentlyContinue | ForEach-Object {
        try {
            $sc = $shell.CreateShortcut($_.FullName)
            if ([IO.Path]::GetFileName([string]$sc.TargetPath) -ne 'brave.exe') { return }
            $a = [string]$sc.Arguments
            if ($a -match '--app=|--app-id=' -or $a -like '*--dns-prefetch-disable*') { return }
            $key = 'LNK|' + $_.FullName
            if (-not $Backup.ContainsKey($key)) { $Backup[$key] = @{ Kind = 'lnk'; Path = $_.FullName; Args = $a } }
            $sc.Arguments = ($a + ' ' + $flags).Trim(); $sc.Save(); $n++
        } catch {}
    }
}
try { $Backup | Export-Clixml -Path $BackupFile -Force } catch {}
Step 'brave' 'OK' "Brave is permanently locked into low-bandwidth mode ($n shortcuts updated)"
Out-Line 'DONE|ok'
