# =====================================================================
#  SuperFast Go - Enable-LowDataMode.ps1
#  Makes a Windows 10 / Windows 11 PC use as little mobile data as possible.
#
#  Compatibility notes (why the script looks the way it does):
#   * Only Windows PowerShell 5.0/5.1 features (built into every Win10/11).
#   * Pure ASCII file, so it reads correctly on every system language.
#   * Never parses localized command output (works on any Windows language).
#   * Every change is written both as Group Policy AND as the normal
#     Settings value, because Windows Home ignores some policies.
#   * Every original value is backed up once, so Undo restores the exact
#     previous state.
#   * Works when started from a 32-bit PowerShell on 64-bit Windows.
#   * Can be run as a scriptblock, so it works even when a school/company
#     policy blocks .ps1 files (ExecutionPolicy AllSigned).
#
#  Parameters:
#   -Silent                re-apply mode used by the hidden scheduled task
#   -UserSid / -UserProfile  which user's settings to change (auto-detected)
#   -NoHostsBlock          do not install the ad-blocking hosts list
#   -NoPersist             do not install the auto re-apply task
#   -PauseBrowserUpdaters  also pause Chrome/Edge/Brave background updaters
# =====================================================================
param(
    [string]$UserSid = '',
    [string]$UserProfile = '',
    [switch]$Silent,
    [switch]$NoHostsBlock,
    [switch]$NoPersist,
    [switch]$PauseBrowserUpdaters
)

$ErrorActionPreference = 'Continue'
$ProgressPreference    = 'SilentlyContinue'
try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch {}

# ---------- tiny output protocol (the GUI reads these lines) ----------
function Out-Line([string]$s) { try { [Console]::Out.WriteLine($s); [Console]::Out.Flush() } catch {} }
function Step([string]$id, [string]$status, [string]$text) { Out-Line ("STEP|{0}|{1}|{2}" -f $id, $status, $text) }
function Log([string]$text) { Out-Line ("LOG|" + $text) }

# ---------- 1. Make sure we are Administrator (self-elevate) ----------
$me = [Security.Principal.WindowsIdentity]::GetCurrent()
$isAdmin = (New-Object Security.Principal.WindowsPrincipal($me)).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
$selfPath = $null
try { $selfPath = $PSCommandPath } catch {}
if (-not $selfPath) { try { $selfPath = $MyInvocation.MyCommand.Path } catch {} }

function Get-ForwardArgs {
    $a = @()
    if ($Silent)               { $a += '-Silent' }
    if ($NoHostsBlock)         { $a += '-NoHostsBlock' }
    if ($NoPersist)            { $a += '-NoPersist' }
    if ($PauseBrowserUpdaters) { $a += '-PauseBrowserUpdaters' }
    if ($UserSid)              { $a += @('-UserSid', $UserSid) }
    return $a
}

# 64-bit Windows but 32-bit PowerShell -> registry would be redirected. Relaunch 64-bit.
if ([Environment]::Is64BitOperatingSystem -and -not [Environment]::Is64BitProcess -and $selfPath) {
    $ps64 = Join-Path $env:windir 'Sysnative\WindowsPowerShell\v1.0\powershell.exe'
    if (Test-Path $ps64) {
        & $ps64 -NoProfile -ExecutionPolicy Bypass -File $selfPath @(Get-ForwardArgs)
        exit $LASTEXITCODE
    }
}

if (-not $isAdmin) {
    if (-not $UserSid) { $UserSid = $me.User.Value }   # keep changing the *real* user's settings
    if ($selfPath) {
        Write-Host "Asking Windows for Administrator permission..." -ForegroundColor Yellow
        $fwd = (Get-ForwardArgs) + @('-UserSid', $UserSid)
        $argLine = '-NoProfile -ExecutionPolicy Bypass -File "' + $selfPath + '" ' + ($fwd -join ' ')
        try { Start-Process -FilePath 'powershell.exe' -ArgumentList $argLine -Verb RunAs | Out-Null }
        catch { Write-Host "Administrator permission was refused. Nothing was changed." -ForegroundColor Red }
    } else {
        Step 'admin' 'FAIL' 'Administrator rights are required.'
    }
    exit 1
}

# ---------- 1b. Warn and ask before changing anything (when run by hand) ----------
# The SuperFast Go app shows its own confirmation and redirects output, so this only appears
# when the script is started directly (for example with "Enable SuperFast Go.bat").
if (-not $Silent -and [Environment]::UserInteractive -and -not [Console]::IsOutputRedirected) {
    Write-Host ''
    Write-Host 'SuperFast Go will change these Windows settings to save mobile data:' -ForegroundColor Cyan
    Write-Host '  - Mark Wi-Fi, hotspot and USB connections as metered'
    Write-Host '  - Turn off Windows Update sharing (peer-to-peer upload)'
    Write-Host '  - Turn off Microsoft Store automatic app updates'
    Write-Host '  - Turn off telemetry, Widgets/News, Spotlight, Copilot and web results in Start'
    Write-Host '  - Block apps from using the internet in the background'
    Write-Host '  - Stop OneDrive and other sync/updater apps from starting by themselves'
    Write-Host '  - Put installed browsers into low-data mode'
    if (-not $NoHostsBlock)        { Write-Host '  - Block ads and trackers in the hosts file (downloads a 3 MB list from GitHub)' }
    if (-not $NoPersist)           { Write-Host '  - Install a hidden task that re-applies these settings at start-up and on new networks' }
    if ($PauseBrowserUpdaters)     { Write-Host '  - Pause Chrome/Edge/Brave and Office background updaters' }
    Write-Host ''
    Write-Host 'Every original setting is backed up first. Undo-LowDataMode.ps1 restores everything.' -ForegroundColor Yellow
    $answer = Read-Host 'Continue? Type Y and press Enter'
    if ($answer -notmatch '^\s*[Yy]') { Write-Host 'Nothing was changed.'; exit 0 }
}

# ---------- 2. Paths, target user, backup ----------
$DataDir = Join-Path ([Environment]::GetFolderPath('CommonApplicationData')) 'SuperFastGo'
if (-not (Test-Path $DataDir)) { New-Item -ItemType Directory -Path $DataDir -Force | Out-Null }
# The re-apply task runs the copy in this folder as SYSTEM, so normal users must not be able
# to change it (otherwise any program could get admin rights through it). SIDs = any language.
if (-not $Silent) {
    & icacls.exe $DataDir /inheritance:r /grant:r '*S-1-5-18:(OI)(CI)F' '*S-1-5-32-544:(OI)(CI)F' '*S-1-5-32-545:(OI)(CI)RX' 2>$null | Out-Null
}
$BackupFile  = Join-Path $DataDir 'backup.clixml'
$OptionsFile = Join-Path $DataDir 'options.clixml'
$StatusFile  = Join-Path $DataDir 'last-run.txt'

# Silent (scheduled) runs re-use the options chosen in the app
if ($Silent -and (Test-Path $OptionsFile)) {
    try {
        $o = Import-Clixml $OptionsFile
        if ($o.NoHostsBlock)         { $NoHostsBlock = [switch]$true }
        if ($o.PauseBrowserUpdaters) { $PauseBrowserUpdaters = [switch]$true }
    } catch {}
} elseif (-not $Silent) {
    try { @{ NoHostsBlock = [bool]$NoHostsBlock; PauseBrowserUpdaters = [bool]$PauseBrowserUpdaters } | Export-Clixml -Path $OptionsFile -Force } catch {}
}

function Resolve-SidFromName([string]$name) {
    try { return (New-Object Security.Principal.NTAccount($name)).Translate([Security.Principal.SecurityIdentifier]).Value } catch { return $null }
}

# Who is the person sitting at the PC? (works as SYSTEM, as admin, in any language)
if (-not $UserSid) {
    try {
        $cs = Get-WmiObject -Class Win32_ComputerSystem -ErrorAction Stop
        if ($cs.UserName) { $UserSid = Resolve-SidFromName $cs.UserName }
    } catch {}
}
if (-not $UserSid) {
    try {
        $sess = (Get-Process -Id $PID).SessionId
        $exp = Get-WmiObject -Class Win32_Process -Filter "Name='explorer.exe'" -ErrorAction Stop |
               Where-Object { $_.SessionId -eq $sess } | Select-Object -First 1
        if (-not $exp) { $exp = Get-WmiObject -Class Win32_Process -Filter "Name='explorer.exe'" | Select-Object -First 1 }
        if ($exp) { $UserSid = $exp.GetOwnerSid().Sid }
    } catch {}
}
if (-not $UserSid -and $me.User.Value -ne 'S-1-5-18') { $UserSid = $me.User.Value }

if ($UserSid -and -not $UserProfile) {
    try { $UserProfile = (Get-ItemProperty "HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList\$UserSid" -ErrorAction Stop).ProfileImagePath } catch {}
}
$HKU = $null
if ($UserSid -and (Test-Path "Registry::HKEY_USERS\$UserSid")) { $HKU = "Registry::HKEY_USERS\$UserSid" }

$Backup = @{}
if (Test-Path $BackupFile) { try { $Backup = Import-Clixml $BackupFile } catch { $Backup = @{} } }
if (-not ($Backup -is [hashtable])) { $Backup = @{} }
function Save-Backup { try { $Backup | Export-Clixml -Path $BackupFile -Force } catch {} }

# ---------- 3. Helpers ----------
function Remember-Reg([string]$path, [string]$name) {
    $key = "REG|$path|$name"
    if ($Backup.ContainsKey($key)) { return }
    $entry = @{ Kind = 'reg'; Path = $path; Name = $name; Existed = $false; Value = $null; Type = $null }
    try {
        $k = Get-Item -LiteralPath $path -ErrorAction Stop
        if ($k.GetValueNames() -contains $name) {
            $entry.Existed = $true
            $entry.Value   = $k.GetValue($name, $null, 'DoNotExpandEnvironmentNames')
            $entry.Type    = $k.GetValueKind($name).ToString()
        }
    } catch {}
    $Backup[$key] = $entry
}

# NOTE: we never call "New-Item -Force" on a key that already exists, because in the
# registry that silently DELETES every other value in the key (a bug in many online scripts).
function Ensure-Key([string]$path) {
    if (-not (Test-Path -LiteralPath $path)) { New-Item -Path $path -Force -ErrorAction Stop | Out-Null }
}
function Set-Reg([string]$path, [string]$name, $value, [string]$type = 'DWord') {
    Remember-Reg $path $name
    try {
        Ensure-Key $path
        New-ItemProperty -LiteralPath $path -Name $name -Value $value -PropertyType $type -Force -ErrorAction Stop | Out-Null
        return $true
    } catch {
        Log ("  could not set {0}\{1}: {2}" -f $path, $name, $_.Exception.Message)
        return $false
    }
}
function Set-ServiceDisabled([string]$svc) {
    $p = "HKLM:\SYSTEM\CurrentControlSet\Services\$svc"
    if (-not (Test-Path $p)) { return $false }
    try { Stop-Service -Name $svc -Force -ErrorAction SilentlyContinue } catch {}
    return (Set-Reg $p 'Start' 4)
}
function Disable-Tasks([string]$pathPattern, [string]$namePattern) {
    $n = 0
    try {
        $tasks = Get-ScheduledTask -ErrorAction Stop | Where-Object { $_.TaskPath -like $pathPattern -and $_.TaskName -like $namePattern }
        foreach ($t in $tasks) {
            $key = "TASK|$($t.TaskPath)$($t.TaskName)"
            if (-not $Backup.ContainsKey($key)) {
                $Backup[$key] = @{ Kind = 'task'; TaskPath = $t.TaskPath; TaskName = $t.TaskName; WasEnabled = ($t.State -ne 'Disabled') }
            }
            if ($t.State -ne 'Disabled') {
                try { Disable-ScheduledTask -TaskPath $t.TaskPath -TaskName $t.TaskName -ErrorAction Stop | Out-Null; $n++ } catch {}
            }
        }
    } catch {
        # very old/broken Task Scheduler module: fall back to schtasks.exe
        $full = ($pathPattern.TrimEnd('*') + $namePattern.TrimEnd('*'))
        & schtasks.exe /Change /TN $full /Disable 2>$null | Out-Null
        if ($LASTEXITCODE -eq 0) { $n++ }
    }
    return $n
}

$results = @{}

# =====================================================================
# STEP: metered connections
# =====================================================================
Step 'metered' 'RUN' 'Marking Wi-Fi, hotspot and USB connections as Metered'
$meteredOk = $true

# 3a. Default cost for every connection type, including USB tethering (= Ethernet).
#     This key is owned by TrustedInstaller, so we take ownership first.
try {
    if (-not ('RDS.TokPriv' -as [type])) {
        Add-Type -ErrorAction Stop -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
namespace RDS {
public static class TokPriv {
  [StructLayout(LayoutKind.Sequential, Pack = 1)] struct TP { public int Count; public long Luid; public int Attr; }
  [DllImport("advapi32.dll", SetLastError = true)] static extern bool OpenProcessToken(IntPtr h, int acc, out IntPtr tok);
  [DllImport("advapi32.dll", SetLastError = true)] static extern bool LookupPrivilegeValue(string host, string name, out long luid);
  [DllImport("advapi32.dll", SetLastError = true)] static extern bool AdjustTokenPrivileges(IntPtr tok, bool dis, ref TP ns, int len, IntPtr prev, IntPtr rl);
  [DllImport("kernel32.dll")] static extern IntPtr GetCurrentProcess();
  public static bool Enable(string priv) {
    IntPtr tok; if (!OpenProcessToken(GetCurrentProcess(), 0x28, out tok)) return false;
    TP tp; tp.Count = 1; tp.Attr = 2; tp.Luid = 0;
    if (!LookupPrivilegeValue(null, priv, out tp.Luid)) return false;
    return AdjustTokenPrivileges(tok, false, ref tp, 0, IntPtr.Zero, IntPtr.Zero);
  }
}
}
'@
    }
    [void][RDS.TokPriv]::Enable('SeTakeOwnershipPrivilege')
    [void][RDS.TokPriv]::Enable('SeRestorePrivilege')
    $sub = 'SOFTWARE\Microsoft\Windows NT\CurrentVersion\NetworkList\DefaultMediaCost'
    $admins = New-Object Security.Principal.SecurityIdentifier('S-1-5-32-544')   # language-independent
    $k = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey($sub, [Microsoft.Win32.RegistryKeyPermissionCheck]::ReadWriteSubTree, [Security.AccessControl.RegistryRights]::TakeOwnership)
    if ($k) {
        $acl = $k.GetAccessControl([Security.AccessControl.AccessControlSections]::None)
        $acl.SetOwner($admins); $k.SetAccessControl($acl); $k.Close()
        $k = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey($sub, [Microsoft.Win32.RegistryKeyPermissionCheck]::ReadWriteSubTree, [Security.AccessControl.RegistryRights]::ChangePermissions)
        $acl = $k.GetAccessControl()
        $rule = New-Object Security.AccessControl.RegistryAccessRule($admins, 'FullControl', 'ContainerInherit', 'None', 'Allow')
        $acl.SetAccessRule($rule); $k.SetAccessControl($acl); $k.Close()
        $p = "HKLM:\$sub"
        foreach ($t in @('Ethernet', 'WiFi', '3G', '4G', '5G', 'Default')) {
            $exists = (Get-Item $p).GetValueNames() -contains $t
            if ($exists -or $t -eq 'Ethernet' -or $t -eq 'WiFi') { [void](Set-Reg $p $t 2) }
        }
        Log '  default cost for Ethernet/USB, Wi-Fi and mobile = Metered'
    }
} catch {
    $meteredOk = $false
    Log ("  default media cost: " + $_.Exception.Message)
}

# 3b. Every saved Wi-Fi network (read from the XML profiles, not from localized netsh text)
$wifiNames = @()
$wlanDir = Join-Path $env:ProgramData 'Microsoft\Wlansvc\Profiles\Interfaces'
if (Test-Path $wlanDir) {
    Get-ChildItem -Path $wlanDir -Recurse -Filter '*.xml' -ErrorAction SilentlyContinue | ForEach-Object {
        try { [xml]$x = Get-Content -LiteralPath $_.FullName -Raw -ErrorAction Stop; if ($x.WLANProfile.name) { $wifiNames += [string]$x.WLANProfile.name } } catch {}
    }
}
$wifiNames = $wifiNames | Select-Object -Unique
$wifiCount = 0
foreach ($n in $wifiNames) {
    & netsh.exe wlan set profileparameter name="$n" cost=Fixed 2>$null | Out-Null
    if ($LASTEXITCODE -eq 0) { $wifiCount++ }
}
Log "  $wifiCount saved Wi-Fi network(s) set to Metered"

# 3c. Network list profiles (UserCost) - as requested; harmless on builds that ignore it
$profilesPath = 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\NetworkList\Profiles'
if (Test-Path $profilesPath) {
    Get-ChildItem -Path $profilesPath -ErrorAction SilentlyContinue | ForEach-Object { [void](Set-Reg $_.PSPath.Replace('Microsoft.PowerShell.Core\Registry::', 'Registry::') 'UserCost' 2) }
}
# Never download Windows updates over a metered connection
[void](Set-Reg 'HKLM:\SOFTWARE\Microsoft\WindowsUpdate\UX\Settings' 'AllowAutoWindowsUpdateDownloadOverMeteredNetwork' 0)
Step 'metered' ($(if ($meteredOk) { 'OK' } else { 'WARN' })) "Connections set to Metered ($wifiCount Wi-Fi networks + USB/Ethernet)"

# =====================================================================
# STEP: Windows Update peer-to-peer
# =====================================================================
Step 'p2p' 'RUN' 'Stopping Windows Update from uploading to other PCs'
[void](Set-Reg 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\DeliveryOptimization' 'DODownloadMode' 0)
[void](Set-Reg 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\DeliveryOptimization\Config' 'DODownloadMode' 0)   # Home edition / Settings toggle
[void](Set-Reg 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\DeliveryOptimization' 'DOMaxUploadBandwidth' 1)
Step 'p2p' 'OK' 'Windows Update peer-to-peer sharing is off (permanent)'

# =====================================================================
# STEP: Microsoft Store auto-updates
# =====================================================================
Step 'store' 'RUN' 'Turning off Microsoft Store automatic app updates'
[void](Set-Reg 'HKLM:\SOFTWARE\Policies\Microsoft\WindowsStore' 'AutoDownload' 2)
[void](Set-Reg 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\WindowsStore\WindowsUpdate' 'AutoDownload' 2)
Step 'store' 'OK' 'Store apps will not update by themselves'

# =====================================================================
# STEP: telemetry & silent background downloads
# =====================================================================
Step 'telemetry' 'RUN' 'Stopping diagnostic uploads and silent downloads'
[void](Set-ServiceDisabled 'DiagTrack')            # Connected User Experiences and Telemetry
[void](Set-ServiceDisabled 'MapsBroker')           # Downloaded Maps Manager
[void](Set-Reg 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\DataCollection' 'AllowTelemetry' 0)
[void](Set-Reg 'HKLM:\SYSTEM\Maps' 'AutoUpdateEnabled' 0)
[void](Set-Reg 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\CloudContent' 'DisableWindowsConsumerFeatures' 1)
[void](Set-Reg 'HKLM:\SOFTWARE\Policies\Microsoft\Dsh' 'AllowNewsAndInterests' 0)                 # Windows 11 Widgets
[void](Set-Reg 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\Windows Feeds' 'EnableFeeds' 0)         # Windows 10 News & Interests
[void](Set-Reg 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\Windows Error Reporting' 'Disabled' 1)  # no crash-report uploads
[void](Set-Reg 'HKLM:\SOFTWARE\Microsoft\Windows\Windows Error Reporting' 'Disabled' 1)
# Defender keeps protecting and updating; it just stops uploading whole files for analysis.
[void](Set-Reg 'HKLM:\SOFTWARE\Policies\Microsoft\Windows Defender\Spynet' 'SubmitSamplesConsent' 2)
[void](Set-Reg 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\WindowsCopilot' 'TurnOffWindowsCopilot' 1)
$tcount = 0
$tcount += Disable-Tasks '\Microsoft\Windows\Application Experience\*' 'Microsoft Compatibility Appraiser*'
$tcount += Disable-Tasks '\Microsoft\Windows\Application Experience\*' 'ProgramDataUpdater'
$tcount += Disable-Tasks '\Microsoft\Windows\Customer Experience Improvement Program\*' '*'
$tcount += Disable-Tasks '\Microsoft\Windows\Feedback\Siuf\*' '*'
$tcount += Disable-Tasks '\Microsoft\Windows\Maps\*' '*'
if ($HKU) {
    $cdm = "$HKU\Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager"
    foreach ($v in @('SilentInstalledAppsEnabled', 'PreInstalledAppsEnabled', 'OemPreInstalledAppsEnabled', 'SystemPaneSuggestionsEnabled',
                     'SoftLandingEnabled', 'RotatingLockScreenEnabled', 'RotatingLockScreenOverlayEnabled', 'SubscribedContentEnabled', 'FeatureManagementEnabled')) {
        [void](Set-Reg $cdm $v 0)
    }
    [void](Set-Reg "$HKU\Software\Policies\Microsoft\Windows\CloudContent" 'DisableWindowsSpotlightFeatures' 1)
    [void](Set-Reg "$HKU\Software\Policies\Microsoft\Windows\Explorer" 'DisableSearchBoxSuggestions' 1)   # no web results in Start search
    [void](Set-Reg "$HKU\Software\Microsoft\Windows\CurrentVersion\Search" 'BingSearchEnabled' 0)
    [void](Set-Reg "$HKU\Software\Policies\Microsoft\Windows\WindowsCopilot" 'TurnOffWindowsCopilot' 1)
}
Step 'telemetry' 'OK' "Telemetry, Spotlight, Widgets and web search stopped ($tcount tasks paused)"

# =====================================================================
# STEP: background apps
# =====================================================================
Step 'bgapps' 'RUN' 'Blocking apps from using internet in the background'
[void](Set-Reg 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\AppPrivacy' 'LetAppsRunInBackground' 2)
if ($HKU) {
    [void](Set-Reg "$HKU\Software\Microsoft\Windows\CurrentVersion\BackgroundAccessApplications" 'GlobalUserDisabled' 1)   # Windows 10
    [void](Set-Reg "$HKU\Software\Microsoft\Windows\CurrentVersion\Search" 'BackgroundAppGlobalToggle' 0)                 # Windows 10/11
}
Step 'bgapps' 'OK' 'Store apps can no longer use data in the background'

# =====================================================================
# STEP: OneDrive and other sync/updater programs (permanent)
# =====================================================================
Step 'sync' 'RUN' 'Stopping OneDrive and other cloud-sync / updater programs'
$heavy = 'OneDrive|Dropbox|GoogleDrive|Google Drive|MEGAsync|pCloud|iCloud|Box ?Sync|Creative ?Cloud|Adobe ?(GC|ARM|Updater|CCX)|Spotify|Steam|Epic ?Games|EADM|EA ?Desktop|Origin|Ubisoft|Battle\.net|uTorrent|BitTorrent|qBittorrent|Teams|Skype|Zoom|Discord'
$killNow = @('OneDrive', 'OneDriveStandaloneUpdater', 'FileCoAuth', 'Dropbox', 'GoogleDriveFS', 'MEGAsync', 'qbittorrent', 'uTorrent', 'BitTorrent', 'iCloudDrive', 'Creative Cloud', 'AdobeARM')
$stopped = 0
foreach ($pn in $killNow) {
    $procs = Get-Process -Name $pn -ErrorAction SilentlyContinue
    if ($procs) { $procs | Stop-Process -Force -ErrorAction SilentlyContinue; $stopped++ }
}
# Disable their auto-start exactly like Task Manager does (StartupApproved), so it survives app updates.
$disabledStartup = @()
$runSets = @()
if ($HKU) { $runSets += ,@("$HKU\Software\Microsoft\Windows\CurrentVersion\Run", "$HKU\Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run") }
$runSets += ,@('HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Run', 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run')
$runSets += ,@('HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Run', 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run32')
$disabledBytes = [byte[]](3, 0, 0, 0) + [BitConverter]::GetBytes([DateTime]::Now.ToFileTime())
foreach ($rs in $runSets) {
    $runKey = $rs[0]; $appr = $rs[1]
    if (-not (Test-Path -LiteralPath $runKey)) { continue }
    $k = Get-Item -LiteralPath $runKey
    foreach ($vn in $k.GetValueNames()) {
        $cmd = [string]$k.GetValue($vn)
        if ($vn -match $heavy -or $cmd -match $heavy) {
            if ($vn -match 'SecurityHealth|Defender') { continue }
            if (Set-Reg $appr $vn $disabledBytes 'Binary') { $disabledStartup += $vn }
        }
    }
}
# Startup-folder shortcuts
$startupDirs = @([Environment]::GetFolderPath('CommonStartup'))
if ($UserProfile) { $startupDirs += (Join-Path $UserProfile 'AppData\Roaming\Microsoft\Windows\Start Menu\Programs\Startup') }
foreach ($sd in $startupDirs) {
    if (-not (Test-Path $sd)) { continue }
    $isCommon = ($sd -eq [Environment]::GetFolderPath('CommonStartup'))
    Get-ChildItem -LiteralPath $sd -Filter '*.lnk' -ErrorAction SilentlyContinue | Where-Object { $_.Name -match $heavy } | ForEach-Object {
        $appr = if ($isCommon) { 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\StartupFolder' } elseif ($HKU) { "$HKU\Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\StartupFolder" } else { $null }
        if ($appr -and (Set-Reg $appr $_.Name $disabledBytes 'Binary')) { $disabledStartup += $_.BaseName }
    }
}
# OneDrive's own updater/reporting tasks
$tcount2 = Disable-Tasks '\*' 'OneDrive*'
Log ("  auto-start disabled for: " + $(if ($disabledStartup.Count) { ($disabledStartup | Select-Object -Unique) -join ', ' } else { 'nothing found' }))
Step 'sync' 'OK' ("OneDrive and {0} sync/updater program(s) will not start by themselves" -f ([Math]::Max(0, ($disabledStartup | Select-Object -Unique).Count)))

# Optional: browser auto-updaters (off by default - browser updates are security updates)
if ($PauseBrowserUpdaters) {
    Step 'updaters' 'RUN' 'Pausing browser background updaters'
    foreach ($s in @('gupdate', 'gupdatem', 'GoogleUpdaterService*', 'edgeupdate', 'edgeupdatem', 'brave', 'bravem', 'BraveElevationService')) {
        Get-Service -Name $s -ErrorAction SilentlyContinue | ForEach-Object { [void](Set-ServiceDisabled $_.Name) }
    }
    [void](Disable-Tasks '\*' 'GoogleUpdate*')
    [void](Disable-Tasks '\*' 'GoogleUpdater*')
    [void](Disable-Tasks '\*' 'MicrosoftEdgeUpdate*')
    [void](Disable-Tasks '\*' 'BraveSoftwareUpdate*')
    [void](Disable-Tasks '\Microsoft\Office\*' 'Office Automatic Updates*')
    [void](Set-Reg 'HKLM:\SOFTWARE\Policies\Microsoft\office\16.0\common\officeupdate' 'enableautomaticupdates' 0)
    Step 'updaters' 'OK' 'Browser and Office updaters paused - run Undo on free Wi-Fi once a month to update'
}

# =====================================================================
# STEP: browsers (policies are permanent; shortcut flags as extra layer)
# =====================================================================
Step 'browsers' 'RUN' 'Putting every installed browser into low-data mode'
$found = @()

function Test-Installed([string[]]$rel) {
    foreach ($r in $rel) {
        foreach ($base in @($env:ProgramFiles, ${env:ProgramFiles(x86)}, $(if ($UserProfile) { Join-Path $UserProfile 'AppData\Local' }))) {
            if ($base -and (Test-Path (Join-Path $base $r))) { return $true }
        }
    }
    return $false
}

# Chromium policy set shared by Chrome / Edge / Brave
function Set-ChromiumPolicies([string]$p) {
    [void](Set-Reg $p 'NetworkPredictionOptions' 2)     # never preload pages
    [void](Set-Reg $p 'BackgroundModeEnabled' 0)        # nothing runs after the browser is closed
    [void](Set-Reg $p 'SearchSuggestEnabled' 0)         # no network call on each key press
    [void](Set-Reg $p 'AutoplayAllowed' 0)              # videos do not start by themselves
    [void](Set-Reg $p 'MetricsReportingEnabled' 0)
}
if (Test-Installed @('Google\Chrome\Application\chrome.exe')) {
    Set-ChromiumPolicies 'HKLM:\SOFTWARE\Policies\Google\Chrome'; $found += 'Chrome'
}
if (Test-Installed @('Microsoft\Edge\Application\msedge.exe')) {
    $e = 'HKLM:\SOFTWARE\Policies\Microsoft\Edge'
    Set-ChromiumPolicies $e
    [void](Set-Reg $e 'StartupBoostEnabled' 0)           # Edge pre-launches itself at logon otherwise
    [void](Set-Reg $e 'EdgeShoppingAssistantEnabled' 0)
    [void](Set-Reg $e 'ShowRecommendationsEnabled' 0)
    [void](Set-Reg $e 'NewTabPageContentEnabled' 0)      # no news feed on new tab
    [void](Set-Reg $e 'HubsSidebarEnabled' 0)
    $found += 'Edge'
}
$braveInstalled = Test-Installed @('BraveSoftware\Brave-Browser\Application\brave.exe')
if ($braveInstalled) {
    $b = 'HKLM:\SOFTWARE\Policies\BraveSoftware\Brave'
    Set-ChromiumPolicies $b
    [void](Set-Reg $b 'BraveRewardsDisabled' 1)
    [void](Set-Reg $b 'BraveWalletDisabled' 1)
    [void](Set-Reg $b 'BraveVPNDisabled' 1)
    [void](Set-Reg $b 'BraveAIChatEnabled' 0)
    [void](Set-Reg $b 'BraveNewsDisabled' 1)
    [void](Set-Reg $b 'BraveTalkDisabled' 1)
    [void](Set-Reg $b 'BraveP3AEnabled' 0)
    [void](Set-Reg $b 'BraveStatsPingEnabled' 0)
    [void](Set-Reg $b 'BraveWebDiscoveryEnabled' 0)
    [void](Set-Reg $b 'DefaultAdsSetting' 2)             # block intrusive ads everywhere
    $found += 'Brave'
}
$ffInstalled = (Test-Installed @('Mozilla Firefox\firefox.exe')) -or ($UserProfile -and (Test-Path (Join-Path $UserProfile 'AppData\Roaming\Mozilla\Firefox\Profiles')))
if ($ffInstalled) {
    $f = 'HKLM:\SOFTWARE\Policies\Mozilla\Firefox'
    [void](Set-Reg $f 'DisableTelemetry' 1)
    [void](Set-Reg $f 'DisableFirefoxStudies' 1)
    [void](Set-Reg $f 'DisablePocket' 1)
    [void](Set-Reg $f 'NetworkPrediction' 0)
    [void](Set-Reg $f 'SearchSuggestEnabled' 0)
    [void](Set-Reg $f 'CaptivePortal' 0)
    # user.js in every profile (normal install + Microsoft Store install). We APPEND a marked
    # block instead of overwriting, so existing user.js settings are kept.
    $ffPrefs = @(
        'user_pref("network.prefetch-next", false);',
        'user_pref("network.dns.disablePrefetch", true);',
        'user_pref("network.http.speculative-parallel-limit", 0);',
        'user_pref("network.predictor.enabled", false);',
        'user_pref("media.autoplay.default", 5);',
        'user_pref("browser.search.suggest.enabled", false);',
        'user_pref("toolkit.telemetry.enabled", false);',
        'user_pref("datareporting.healthreport.uploadEnabled", false);',
        'user_pref("browser.newtabpage.activity-stream.feeds.section.topstories", false);',
        'user_pref("extensions.pocket.enabled", false);'
    )
    $block = "// >>> SuperFastGo`r`n" + ($ffPrefs -join "`r`n") + "`r`n// <<< SuperFastGo`r`n"
    $ffRoots = @()
    if ($UserProfile) {
        $ffRoots += (Join-Path $UserProfile 'AppData\Roaming\Mozilla\Firefox\Profiles')
        Get-ChildItem (Join-Path $UserProfile 'AppData\Local\Packages') -Directory -Filter 'Mozilla.Firefox*' -ErrorAction SilentlyContinue |
            ForEach-Object { $ffRoots += (Join-Path $_.FullName 'LocalCache\Roaming\Mozilla\Firefox\Profiles') }
    }
    $ffCount = 0
    foreach ($root in $ffRoots) {
        if (-not (Test-Path $root)) { continue }
        foreach ($prof in (Get-ChildItem -LiteralPath $root -Directory -ErrorAction SilentlyContinue)) {
            $uj = Join-Path $prof.FullName 'user.js'
            $old = ''
            if (Test-Path $uj) { $old = [IO.File]::ReadAllText($uj) }
            $old = [regex]::Replace($old, '(?s)// >>> SuperFastGo.*?// <<< SuperFastGo\r?\n?', '')
            try { [IO.File]::WriteAllText($uj, $old + $block, (New-Object Text.UTF8Encoding($false))); $ffCount++ } catch {}
        }
    }
    Log "  Firefox: $ffCount profile(s) updated"
    $found += 'Firefox'
}
if (Test-Installed @('Opera\launcher.exe', 'Programs\Opera\launcher.exe', 'Programs\Opera GX\launcher.exe')) { $found += 'Opera' }
if (Test-Installed @('Vivaldi\Application\vivaldi.exe')) { $found += 'Vivaldi' }
if (Test-Installed @('Yandex\YandexBrowser\Application\browser.exe')) { $found += 'Yandex' }

# Shortcut flags on EVERY shortcut of a Chromium browser (desktop, public desktop, Start menu, taskbar pins).
$flagsChromium = '--disable-background-networking --dns-prefetch-disable --autoplay-policy=document-user-activation-required --disable-component-update'
$lnkDirs = @([Environment]::GetFolderPath('CommonDesktopDirectory'), [Environment]::GetFolderPath('CommonStartMenu'))
if ($HKU) {
    # real Desktop path of this user (handles OneDrive-moved and renamed Desktops)
    try {
        $usf = Get-ItemProperty "$HKU\Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders" -ErrorAction Stop
        if ($usf.Desktop) { $lnkDirs += ([string]$usf.Desktop).Replace('%USERPROFILE%', $UserProfile) }
    } catch {}
}
if ($UserProfile) {
    $lnkDirs += (Join-Path $UserProfile 'Desktop')
    $lnkDirs += (Join-Path $UserProfile 'AppData\Roaming\Microsoft\Windows\Start Menu')
    $lnkDirs += (Join-Path $UserProfile 'AppData\Roaming\Microsoft\Internet Explorer\Quick Launch')
}
$lnkDirs = $lnkDirs | Where-Object { $_ -and (Test-Path -LiteralPath $_) } | Select-Object -Unique
$shell = New-Object -ComObject WScript.Shell
$lnkCount = 0
foreach ($d in $lnkDirs) {
    foreach ($lf in (Get-ChildItem -LiteralPath $d -Filter '*.lnk' -Recurse -ErrorAction SilentlyContinue)) {
        try {
            $sc = $shell.CreateShortcut($lf.FullName)
            $tp = [string]$sc.TargetPath
            if (-not $tp) { continue }
            $exe = [IO.Path]::GetFileName($tp).ToLower()
            $isChromium = ($exe -in @('chrome.exe', 'msedge.exe', 'brave.exe', 'vivaldi.exe', 'chromium.exe')) -or
                          ($exe -eq 'launcher.exe' -and $tp -match '\\Opera') -or ($exe -eq 'opera.exe') -or
                          ($exe -eq 'browser.exe' -and $tp -match 'Yandex')
            if (-not $isChromium) { continue }
            $args0 = [string]$sc.Arguments
            if ($args0 -match '--app=|--app-id=') { continue }       # leave installed web-apps alone
            if ($args0 -like '*--dns-prefetch-disable*') { continue }  # already done
            $key = "LNK|" + $lf.FullName
            if (-not $Backup.ContainsKey($key)) { $Backup[$key] = @{ Kind = 'lnk'; Path = $lf.FullName; Args = $args0 } }
            $flags = $flagsChromium
            if ($exe -eq 'brave.exe') { $flags = '--disable-background-networking --dns-prefetch-disable --disable-component-update' }
            $sc.Arguments = ($args0 + ' ' + $flags).Trim()
            $sc.Save()
            $lnkCount++
        } catch {}
    }
}
Log "  $lnkCount browser shortcut(s) updated with low-data flags"
Step 'browsers' 'OK' ("Low-data mode for: " + $(if ($found.Count) { $found -join ', ' } else { 'no browsers found' }))

# =====================================================================
# STEP: system-wide ad blocking (hosts file)
# =====================================================================
$HostsPath = Join-Path $env:SystemRoot 'System32\drivers\etc\hosts'
$cache = Join-Path $DataDir 'blocklist.txt'
$markBegin = '# >>> SuperFastGo ad block'
$markEnd   = '# <<< SuperFastGo ad block'
if (-not $NoHostsBlock) {
    Step 'hosts' 'RUN' 'Blocking ads and trackers for the whole PC'
    $hostsText = ''
    try { $hostsText = [IO.File]::ReadAllText($HostsPath) } catch {}
    if ($hostsText -like "*$markBegin*") {
        Step 'hosts' 'OK' 'Ad blocking already active'
    } else {
        $domains = $null
        if (Test-Path $cache) { $domains = [IO.File]::ReadAllLines($cache) }
        if (-not $domains -and -not $Silent) {
            try {
                # TLS 1.2 is not enabled by default in .NET on older Windows 10 builds
                [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor 3072
                $wc = New-Object Net.WebClient
                $wc.Headers.Add('User-Agent', 'SuperFastGo')
                Log '  downloading the blocklist once (about 3-4 MB)...'
                $raw = $wc.DownloadString('https://raw.githubusercontent.com/StevenBlack/hosts/master/hosts')
                $domains = New-Object System.Collections.Generic.List[string]
                foreach ($line in ($raw -split "`n")) {
                    $l = $line.Trim()
                    if ($l -match '^0\.0\.0\.0\s+([A-Za-z0-9\.\-_]+)\s*(#.*)?$') {
                        $d = $Matches[1]
                        if ($d -ne '0.0.0.0' -and $d -notmatch '(^|\.)(microsoft|windowsupdate|windows)\.com$') { $domains.Add($d) }
                    }
                }
                $domains = $domains.ToArray()
                if ($domains.Count -gt 1000) { [IO.File]::WriteAllLines($cache, $domains) } else { $domains = $null }
            } catch { Log ("  download failed: " + $_.Exception.Message) }
        }
        if ($domains -and $domains.Count -gt 1000) {
            if (-not (Test-Path (Join-Path $DataDir 'hosts.original'))) { try { Copy-Item $HostsPath (Join-Path $DataDir 'hosts.original') -Force } catch {} }
            # 9 names per line: Windows' DNS client handles a short hosts file much faster
            $sb = New-Object Text.StringBuilder
            [void]$sb.AppendLine(''); [void]$sb.AppendLine($markBegin)
            for ($i = 0; $i -lt $domains.Count; $i += 9) {
                $end = [Math]::Min($i + 8, $domains.Count - 1)
                [void]$sb.AppendLine('0.0.0.0 ' + ($domains[$i..$end] -join ' '))
            }
            [void]$sb.AppendLine($markEnd)
            try {
                $fi = Get-Item $HostsPath -Force -ErrorAction SilentlyContinue
                if ($fi -and $fi.IsReadOnly) { $fi.IsReadOnly = $false }
                [IO.File]::AppendAllText($HostsPath, $sb.ToString(), [Text.Encoding]::ASCII)
                & ipconfig.exe /flushdns | Out-Null
                Step 'hosts' 'OK' ("{0:N0} ad and tracker websites blocked" -f $domains.Count)
            } catch {
                Step 'hosts' 'WARN' 'Antivirus protected the hosts file - ad block skipped (everything else works)'
            }
        } else {
            Step 'hosts' 'WARN' 'Could not download the ad list now - it will be retried next time you open the app'
        }
    }
}

# =====================================================================
# STEP: keep it permanent (re-apply at every start and on every new network)
# =====================================================================
if (-not $NoPersist -and -not $Silent) {
    Step 'persist' 'RUN' 'Making the changes permanent'
    $taskXml = @'
<?xml version="1.0" encoding="UTF-16"?>
<Task version="1.2" xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task">
  <RegistrationInfo><Description>SuperFast Go: re-applies low-data settings after restarts, Windows updates and when a new network is connected.</Description></RegistrationInfo>
  <Triggers>
    <BootTrigger><Enabled>true</Enabled><Delay>PT2M</Delay></BootTrigger>
    <LogonTrigger><Enabled>true</Enabled><Delay>PT1M</Delay></LogonTrigger>
    <EventTrigger><Enabled>true</Enabled><Delay>PT20S</Delay>
      <Subscription>&lt;QueryList&gt;&lt;Query Id="0" Path="Microsoft-Windows-NetworkProfile/Operational"&gt;&lt;Select Path="Microsoft-Windows-NetworkProfile/Operational"&gt;*[System[(EventID=10000)]]&lt;/Select&gt;&lt;/Query&gt;&lt;/QueryList&gt;</Subscription>
    </EventTrigger>
  </Triggers>
  <Principals><Principal id="Author"><UserId>S-1-5-18</UserId><RunLevel>HighestAvailable</RunLevel></Principal></Principals>
  <Settings>
    <MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>
    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>
    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>
    <StartWhenAvailable>true</StartWhenAvailable>
    <RunOnlyIfNetworkAvailable>false</RunOnlyIfNetworkAvailable>
    <IdleSettings><StopOnIdleEnd>false</StopOnIdleEnd><RestartOnIdle>false</RestartOnIdle></IdleSettings>
    <AllowStartOnDemand>true</AllowStartOnDemand>
    <Enabled>true</Enabled>
    <Hidden>true</Hidden>
    <ExecutionTimeLimit>PT15M</ExecutionTimeLimit>
    <Priority>7</Priority>
  </Settings>
  <Actions Context="Author">
    <Exec>
      <Command>%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe</Command>
      <Arguments>-NoProfile -NonInteractive -WindowStyle Hidden -ExecutionPolicy Bypass -Command "&amp; ([scriptblock]::Create([IO.File]::ReadAllText([Environment]::GetFolderPath('CommonApplicationData') + '\SuperFastGo\Enable-LowDataMode.ps1'))) -Silent"</Arguments>
    </Exec>
  </Actions>
</Task>
'@
    # make sure a copy of this script lives in ProgramData for the task
    $target = Join-Path $DataDir 'Enable-LowDataMode.ps1'
    if ($selfPath -and (Test-Path $selfPath) -and ($selfPath -ne $target)) { try { Copy-Item $selfPath $target -Force } catch {} }
    $xmlFile = Join-Path $DataDir 'task.xml'
    [IO.File]::WriteAllText($xmlFile, $taskXml, [Text.Encoding]::Unicode)
    & schtasks.exe /Create /TN 'SuperFastGo\Reapply' /XML $xmlFile /F 2>$null | Out-Null
    if ($LASTEXITCODE -eq 0 -and (Test-Path $target)) {
        Step 'persist' 'OK' 'Settings are re-applied automatically at every start and every new network'
    } else {
        Step 'persist' 'WARN' 'Could not create the auto-repair task - please open this app again after each restart'
    }
}

Save-Backup
try { ("{0:yyyy-MM-dd HH:mm}  silent={1}" -f (Get-Date), [bool]$Silent) | Set-Content -Path $StatusFile -Encoding ASCII } catch {}
Out-Line 'DONE|ok'
if (-not $Silent -and $selfPath -and [Environment]::UserInteractive -and -not [Console]::IsOutputRedirected) {
    Write-Host ''
    Write-Host 'Done! Restart your PC or reconnect to the network for every change to take effect.' -ForegroundColor Yellow
    Read-Host 'Press Enter to close' | Out-Null
}
