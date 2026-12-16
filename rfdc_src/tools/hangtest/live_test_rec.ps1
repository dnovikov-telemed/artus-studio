# live_test.ps1 — проверка BUGS п.1/п.3 с прибором (ArtUs Studio): F4 вкл/выкл; 20 x галка FA, 20 x F2; «Сравнение» F11 / крестик.
# Зависание: [PERF] в sc_interp.log не пишется дольше 10 с или IsHungAppWindow — сразу стоп и отчёт.
param([string]$Exe = 'C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe', [string]$Out = 'C:\rx\results\artus_studio_bugs_livetest_rec.txt')
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System; using System.Text; using System.Runtime.InteropServices; using System.Collections.Generic;
public static class W {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool IsHungAppWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr h);
  [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr h, EnumProc f, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc f, IntPtr l);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  public static IntPtr FindChild(IntPtr parent, int id) { IntPtr r = IntPtr.Zero; EnumChildWindows(parent, (h, l) => { if (GetDlgCtrlID(h) == id) { r = h; return false; } return true; }, IntPtr.Zero); return r; }
  public static List<IntPtr> TopWindows(uint pid) { var r = new List<IntPtr>(); EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p); if (p == pid) r.Add(h); return true; }, IntPtr.Zero); return r; }
  public static string Text(IntPtr h) { var s = new StringBuilder(512); GetWindowText(h, s, 512); return s.ToString(); }
}
'@
$WM_KEYDOWN = 0x100; $WM_KEYUP = 0x101; $BM_CLICK = 0xF5; $WM_SYSCOMMAND = 0x112; $SC_CLOSE = 0xF060; $WM_CLOSE = 0x10
$log = Join-Path (Split-Path $Exe) 'sc_interp.log'
$report = New-Object System.Collections.Generic.List[string]
function Note($s) { $line = (Get-Date -Format 'HH:mm:ss') + '  ' + $s; $report.Add($line); Write-Output $line }
function LastPerfAge {
  $t = Get-Content $log -Tail 300 -Encoding UTF8 | Select-String '\[PERF\]' | Select -Last 1
  if (-not $t) { return 999 }
  $ts = [datetime]::ParseExact($t.Line.Substring(0, 12), 'HH:mm:ss.fff', $null)
  return ((Get-Date) - $ts).TotalSeconds
}
$script:hung = $false
function Check($what) {
  $age = LastPerfAge
  $h = [W]::IsHungAppWindow($script:main)
  if ($age -gt 10 -or $h) { $script:hung = $true; Note ("ЗАВИСАНИЕ после «$what»: последний [PERF] {0:N1} с назад, IsHungAppWindow={1}" -f $age, $h); throw 'hang' }
}
function Key($vk, $what) { [W]::PostMessage($script:main, $WM_KEYDOWN, [IntPtr]$vk, [IntPtr]0) | Out-Null; [W]::PostMessage($script:main, $WM_KEYUP, [IntPtr]$vk, [IntPtr]0) | Out-Null; Start-Sleep -Milliseconds 400; Check $what }
function CmpWnd { foreach ($h in [W]::TopWindows($script:proc.Id)) { if ([W]::IsWindowVisible($h) -and ([W]::Text($h)) -match 'Сравнение') { return $h } }; return [IntPtr]::Zero }
function CountLog($pat) { (Get-Content $log -Encoding UTF8 | Select-String $pat).Count }

function Phase($f4on) {
  $name = if ($f4on) { 'F4 ВКЛ' } else { 'F4 ВЫКЛ' }
  Note "=== Фаза: вывод ScInterp $name ==="
  # «Сравнение» открыть (F11)
  if ((CmpWnd) -eq [IntPtr]::Zero) { Key 0x7A 'F11 (открыть «Сравнение»)'; Start-Sleep 1 }
  Note ("«Сравнение» открыто: {0}" -f ((CmpWnd) -ne [IntPtr]::Zero))
  # как у Дмитрия (BUGS п.1/п.3): перед переключениями — запись входа 15 с кнопкой «Записать вход 15 с» (WM_APP+23, 5)
  $r0 = CountLog 'Запись входа: конец'
  [W]::PostMessage($script:main, 0x8000 + 23, [IntPtr]5, [IntPtr]0) | Out-Null
  for ($i = 0; $i -lt 20; $i++) { Start-Sleep 1; Check "запись входа 15 с ($i с)" }
  Note ("запись входа 15 с: {0}" -f ((Get-Content $log -Tail 200 -Encoding UTF8 | Select-String 'Запись входа: конец' | Select -Last 1).Line))
  # 20 x галка FA
  $chk = [W]::FindChild($script:main, 3001)
  $c0 = CountLog '\[FA\] \[галка\]'
  for ($i = 1; $i -le 20; $i++) { [W]::PostMessage($chk, $BM_CLICK, [IntPtr]0, [IntPtr]0) | Out-Null; Start-Sleep -Milliseconds 500; Check "галка FA #$i" }
  $c1 = CountLog '\[FA\] \[галка\]'
  Note ("галка FA: 20 нажатий (BM_CLICK), в логе «[FA] [галка]» +{0}" -f ($c1 - $c0))
  if ($c1 - $c0 -lt 20) {
    Note "  BM_CLICK по скрытой вкладке дошёл не весь — дополнительно 20 x то же сообщение, что шлёт галка (WM_APP+24, 4)"
    for ($i = 1; $i -le 20; $i++) { [W]::PostMessage($script:main, 0x8000 + 24, [IntPtr]4, [IntPtr]($i % 2)) | Out-Null; Start-Sleep -Milliseconds 400; Check "сообщение галки FA #$i" }
    Note ("  в логе «[FA] [галка]» всего +{0}" -f ((CountLog '\[FA\] \[галка\]') - $c0))
  }
  # 20 x F2
  $f0 = CountLog '\[FA\] \[F2\]'
  for ($i = 1; $i -le 20; $i++) { Key 0x71 "F2 #$i" }
  Note ("F2: 20 нажатий, в логе «[FA] [F2]» +{0}" -f ((CountLog '\[FA\] \[F2\]') - $f0))
  # «Сравнение»: закрыть крестиком, открыть, закрыть — 3 раза
  for ($i = 1; $i -le 3; $i++) {
    $cw = CmpWnd
    if ($cw -ne [IntPtr]::Zero) { [W]::PostMessage($cw, $WM_SYSCOMMAND, [IntPtr]$SC_CLOSE, [IntPtr]0) | Out-Null; Start-Sleep 1; Check "крестик «Сравнения» #$i" }
    Note ("крестик «Сравнения» #{0}: окно скрыто = {1}" -f $i, ((CmpWnd) -eq [IntPtr]::Zero))
    Key 0x7A "F11 #$i"; Start-Sleep 1; Check "F11 #$i"
  }
  $cw = CmpWnd; if ($cw -ne [IntPtr]::Zero) { [W]::PostMessage($cw, $WM_SYSCOMMAND, [IntPtr]$SC_CLOSE, [IntPtr]0) | Out-Null; Start-Sleep 1; Check 'крестик «Сравнения» (последний)' }
  Start-Sleep 3; Check "конец фазы $name"
  Note ("Фаза {0}: без зависаний; последний [PERF] {1:N1} с назад" -f $name, (LastPerfAge))
}

try {
  Note "Запуск $Exe"
  $script:proc = Start-Process -FilePath $Exe -WorkingDirectory (Split-Path $Exe) -PassThru
  # ждать сканирования: [PERF] со сбором > 0
  $ok = $false
  for ($i = 0; $i -lt 90; $i++) {
    Start-Sleep 1
    if (Test-Path $log) { $p = Get-Content $log -Tail 50 -Encoding UTF8 | Select-String '\[PERF\] Замер .* сбор ([0-9.]+)' | Select -Last 1; if ($p -and [double]$p.Matches[0].Groups[1].Value -gt 10) { $ok = $true; break } }
  }
  $script:proc.Refresh(); $script:main = $script:proc.MainWindowHandle
  Note ("Окно: {0}; сканирование: {1}" -f ([W]::Text($script:main)), $ok)
  if (-not $ok) { throw 'нет сканирования (сбор = 0) за 90 с' }
  Key 0x73 'F4 (вкл)'; Start-Sleep 3
  Note ("F4: {0}" -f ((Get-Content $log -Tail 80 -Encoding UTF8 | Select-String 'Вывод ScInterp \[F4\]' | Select -Last 1).Line))
  Phase $true
  Key 0x73 'F4 (выкл)'; Start-Sleep 3
  Note ("F4: {0}" -f ((Get-Content $log -Tail 80 -Encoding UTF8 | Select-String 'Вывод ScInterp \[F4\]' | Select -Last 1).Line))
  Phase $false
  Note "ИТОГ: зависаний нет"
}
catch { if (-not $script:hung) { Note ("ОСТАНОВЛЕНО: {0}" -f $_.Exception.Message) } }
finally {
  if ($script:proc -and -not $script:proc.HasExited -and -not $script:hung) {
    Note 'Закрываю программу (WM_CLOSE)'
    [W]::PostMessage($script:main, $WM_CLOSE, [IntPtr]0, [IntPtr]0) | Out-Null
    if (-not $script:proc.WaitForExit(30000)) { Note 'Программа не закрылась за 30 с — оставлена, не снимаю' } else { Note 'Программа закрыта' }
  }
  $hangs = Get-ChildItem (Split-Path $Exe) -Filter 'hang_*' -ErrorAction SilentlyContinue | ? { $_.LastWriteTime -gt (Get-Date).AddMinutes(-20) }
  Note ("файлы сторожа hang_* за последние 20 мин: {0}" -f (($hangs | % Name) -join ', '))
  $report | Out-File -Encoding utf8 $Out
}
