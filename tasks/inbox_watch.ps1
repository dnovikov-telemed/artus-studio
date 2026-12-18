# inbox_watch.ps1 - "почтовый ящик" C:\rx\tasks (TASK_inbox_mode.md, 18.12.2026)
# Every poll_sec seconds (inbox.ini, read on every check) looks at C:\rx\tasks\inbox:
#   TASK_*.md   - starts after settle_task_min minutes without change (one task at a time, in order of arrival);
#   ANSWER_*.md - after settle_answer_min minutes goes to the task waiting for it (tasks\running);
#   HOLD        - an (empty) file: nothing starts while it lies there.
# A task runs as Claude Code without interface (claude -p) in C:\rx, permissions from tasks\inbox_permissions.json
# (mode dontAsk: everything not in the allow list is refused). Messages: console window (title + coloured line),
# Windows notification, beep; journal tasks\inbox_log.txt.
# Start: tasks\inbox_start.bat. Stop: Ctrl+C or close the window (a running claude is stopped as well, see the report).

$ErrorActionPreference = 'Stop'
$Root  = 'C:\rx'
$T     = Join-Path $Root 'tasks'
$Inbox = Join-Path $T 'inbox'; $Run = Join-Path $T 'running'; $Done = Join-Path $T 'done'
$Out   = Join-Path $T 'outbox'; $Hold = Join-Path $T 'hold'; $Rej = Join-Path $T 'rejected'; $Logs = Join-Path $T 'logs'
$IniPath = Join-Path $T 'inbox.ini'; $LogF = Join-Path $T 'inbox_log.txt'; $Perm = Join-Path $T 'inbox_permissions.json'
foreach ($d in @($Inbox, $Run, $Done, $Out, $Hold, $Rej, $Logs)) { if (-not (Test-Path $d)) { New-Item -ItemType Directory $d | Out-Null } }
$Utf8 = New-Object System.Text.UTF8Encoding($false)

# ---------- one instance ----------
$mtx = New-Object System.Threading.Mutex($false, 'Global\rx_inbox_watch')
if (-not $mtx.WaitOne(0)) { Write-Host 'inbox_watch is already running (another window). This window closes in 10 s.' -ForegroundColor Red; Start-Sleep 10; exit 1 }

# ---------- messages ----------
function Write-Log([string]$file, [string]$event) {
    $line = "{0}`t{1}`t{2}" -f (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'), $file, $event
    [System.IO.File]::AppendAllText($LogF, $line + "`r`n", $Utf8)
}
function Show-Toast([string]$text) {
    try {
        [void][Windows.UI.Notifications.ToastNotificationManager, Windows.UI.Notifications, ContentType = WindowsRuntime]
        [void][Windows.Data.Xml.Dom.XmlDocument, Windows.Data.Xml.Dom.XmlDocument, ContentType = WindowsRuntime]
        $x = New-Object Windows.Data.Xml.Dom.XmlDocument
        $esc = [System.Security.SecurityElement]::Escape($text)
        $x.LoadXml("<toast><visual><binding template=`"ToastGeneric`"><text>ArtUs inbox</text><text>$esc</text></binding></visual></toast>")
        $app = '{1AC14E77-02E7-4E5D-B744-2EB1AE5198B7}\WindowsPowerShell\v1.0\powershell.exe'
        [Windows.UI.Notifications.ToastNotificationManager]::CreateToastNotifier($app).Show([Windows.UI.Notifications.ToastNotification]::new($x))
    } catch { }
}
function Show-Msg([string]$text, [string]$kind = 'info', [string]$file = '', [string]$event = '') {
    # kind: info (no sound), ok (two rising tones), attn (one tone), err (two low tones)
    $col = @{ info = 'Gray'; ok = 'Green'; attn = 'Yellow'; err = 'Red' }[$kind]
    Write-Host ('{0}  {1}' -f (Get-Date -Format 'HH:mm:ss'), $text) -ForegroundColor $col
    try { $Host.UI.RawUI.WindowTitle = 'Inbox: ' + $text } catch { }
    if ($kind -ne 'info') { Show-Toast $text }
    switch ($kind) {
        'ok'   { [console]::beep(880, 300); [console]::beep(1175, 400) }
        'attn' { [console]::beep(988, 350) }
        'err'  { [console]::beep(440, 500); [console]::beep(330, 700) }
    }
    if ($event -ne '') { Write-Log $file $event } elseif ($kind -ne 'info') { Write-Log $file $text }
}

# ---------- settings ----------
function Read-Ini {
    $h = @{ settle_task_min = 15.0; settle_answer_min = 2.0; poll_sec = 20; model = '' }
    if (Test-Path $IniPath) {
        foreach ($l in [System.IO.File]::ReadAllLines($IniPath, $Utf8)) {
            if ($l -match '^\s*([A-Za-z_]+)\s*=\s*(.*?)\s*$') {
                $k = $Matches[1]; $v = $Matches[2]
                if ($k -eq 'model') { $h.model = $v }
                elseif ($h.ContainsKey($k)) { $d = 0.0; if ([double]::TryParse($v, [Globalization.NumberStyles]::Float, [Globalization.CultureInfo]::InvariantCulture, [ref]$d) -and $d -gt 0) { $h[$k] = $d } }
            }
        }
    }
    if ($h.poll_sec -gt 50) { $h.poll_sec = 50 }    # a new file must be noticed within 1 minute
    return $h
}

# ---------- Claude Code without interface ----------
$Claude = Join-Path $env:USERPROFILE '.local\bin\claude.exe'
if (-not (Test-Path $Claude)) { $c = Get-Command claude -ErrorAction SilentlyContinue; if ($c) { $Claude = $c.Source } }

function Get-Prompt([string]$name) {
    $base = [IO.Path]::GetFileNameWithoutExtension($name)
@"
Сейчас $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') (время запуска; для отметок времени команды не нужны).
Режим «почтового ящика» (C:\rx\CLAUDE.md, раздел «Почтовый ящик»). Выполни задание C:\rx\tasks\running\$name полностью, по его тексту и по C:\rx\CLAUDE.md.
Ты работаешь без интерфейса: Дмитрий не видит этот диалог и не может ответить в нём. Разрешения заданы заранее (C:\rx\tasks\inbox_permissions.json); отказ в разрешении не обходить.
Команды оболочки — по одной, без цепочек (; && |), подстановок `$(...) и перенаправлений > (такие отклоняются); файлы писать инструментами Write/Edit; Python вызывать как py.
- Если без ответа продолжать нельзя (неясность, противоречие с CLAUDE.md, неожиданный результат проверки): запиши вопрос в C:\rx\tasks\outbox\QUESTION_${base}_<N>.md (N = 1, 2, ...; что выяснено, варианты, что предлагаешь) и закончи ответ последней строкой
  TASK_QUESTION: QUESTION_${base}_<N>.md
  Ответ придёт отдельным сообщением в этот же диалог.
- В конце запиши C:\rx\tasks\running\$base.result.md (5–10 строк по-русски: итог, путь к полному отчёту, коммит, что осталось Дмитрию) и закончи ответ последней строкой
  TASK_DONE: <путь к полному отчёту>
- Если задание выполнить нельзя: запиши тот же result.md с причиной и закончи строкой
  TASK_FAILED: <причина в одну строку>
"@
}

function Start-Claude([string]$name, [string]$prompt, [string]$resume) {
    $cfg = Read-Ini
    $base = [IO.Path]::GetFileNameWithoutExtension($name)
    $ts = Get-Date -Format 'yyyyMMdd_HHmmss'
    $pf = Join-Path $Logs "${base}_${ts}_prompt.txt"; $of = Join-Path $Logs "${base}_${ts}.json"; $ef = Join-Path $Logs "${base}_${ts}_stderr.txt"
    [System.IO.File]::WriteAllText($pf, $prompt, $Utf8)
    # the prompt goes through stdin (no quoting problems with Russian text and quotes)
    $cargs = @('-p', '--output-format', 'json', '--permission-mode', 'dontAsk', '--settings', $Perm)
    if ($cfg.model -ne '') { $cargs += @('--model', $cfg.model) }
    if ($resume -ne '') { $cargs += @('--resume', $resume) }
    $p = Start-Process -FilePath $Claude -ArgumentList $cargs -WorkingDirectory $Root -RedirectStandardInput $pf -RedirectStandardOutput $of -RedirectStandardError $ef -NoNewWindow -PassThru
    $null = $p.Handle     # keeps the process handle: ExitCode is readable after the exit
    Write-Log $name ("claude started (pid {0}){1}; output {2}" -f $p.Id, $(if ($resume) { ", resume $resume" } else { '' }), $of)
    return @{ proc = $p; out = $of; err = $ef }
}

# ---------- state ----------
$seen = @{}          # inbox file name -> @{ first; lastChange; len; mtime; announced }
$cur = $null; $keep = $null   # running task: @{ name; base; proc; out; err; session; waiting; question; t0 }
$holdOn = $false
$ignored = @{}

function Save-State {
    if ($null -eq $cur) { return }
    $s = @{ name = $cur.name; session = $cur.session; waiting = $cur.waiting; question = $cur.question; started = $cur.t0.ToString('s') }
    [System.IO.File]::WriteAllText((Join-Path $Run ($cur.base + '.state.json')), ($s | ConvertTo-Json), $Utf8)
}

function Move-Safe([string]$src, [string]$dir) {
    $n = Split-Path $src -Leaf; $dst = Join-Path $dir $n
    if (Test-Path $dst) { $dst = Join-Path $dir (([IO.Path]::GetFileNameWithoutExtension($n)) + '_' + (Get-Date -Format 'yyyyMMdd_HHmmss') + [IO.Path]::GetExtension($n)) }
    Move-Item -LiteralPath $src -Destination $dst
    return $dst
}

function Finish-Task([bool]$ok, [string]$why, [string]$report) {
    $name = $cur.name; $base = $cur.base
    $rf = Join-Path $Run ($base + '.result.md')
    if (-not (Test-Path $rf)) {
        $txt = "# $name`r`n`r`n(result.md not written by the task; written by inbox_watch.ps1)`r`n`r`n" + $(if ($ok) { "Done. Report: $report" } else { "FAILED: $why" }) + "`r`nClaude output: $($cur.out)`r`n"
        [System.IO.File]::WriteAllText($rf, $txt, $Utf8)
    }
    foreach ($f in @(Get-ChildItem -LiteralPath $Run -File | Where-Object { $_.Name -like "$base*" -or $_.Name -like "ANSWER_${base}_*" })) {
        if ($f.Name -like '*.state.json') { Remove-Item -LiteralPath $f.FullName; continue }   # internal, not a task file
        [void](Move-Safe $f.FullName $Done)
    }
    if ($ok) { Show-Msg "TASK done: $name, report: $report" 'ok' $name "done; report $report; result tasks\done\$base.result.md" }
    else     { Show-Msg "TASK failed: ${name}: $why" 'err' $name "failed: $why" }
    $script:cur = $null
}

function Check-Claude {
    if ($null -eq $cur -or $null -eq $cur.proc -or -not $cur.proc.HasExited) { return }
    $res = ''; $isErr = $true; $sid = $cur.session
    try {
        $j = [System.IO.File]::ReadAllText($cur.out, $Utf8) | ConvertFrom-Json
        $res = [string]$j.result; $isErr = [bool]$j.is_error; if ($j.session_id) { $sid = [string]$j.session_id }
        $den = @($j.permission_denials).Count
        Write-Log $cur.name ("claude finished: exit {0}, is_error {1}, permission denials {2}, cost {3:N2} USD, {4:N0} s" -f $cur.proc.ExitCode, $isErr, $den, [double]$j.total_cost_usd, ([double]$j.duration_ms / 1000))
    } catch { Write-Log $cur.name ("claude output not readable: " + $_.Exception.Message) }
    $cur.session = $sid; $cur.proc = $null
    $last = ''
    foreach ($l in ($res -split "`r?`n")) { if ($l -match '^\s*TASK_(DONE|FAILED|QUESTION)\s*:') { $last = $l.Trim() } }
    if ($last -match '^TASK_QUESTION\s*:\s*(.+)$') {
        $q = $Matches[1].Trim(); $qf = Join-Path $Out (Split-Path $q -Leaf)
        if (-not (Test-Path $qf)) { Finish-Task $false "question announced but $qf not found" ''; return }
        $cur.waiting = $true; $cur.question = (Split-Path $q -Leaf); Save-State
        Show-Msg "TASK waiting for answer: $($cur.name) (question: tasks\outbox\$($cur.question))" 'attn' $cur.name "waiting for answer; question $qf"
        return
    }
    if ($last -match '^TASK_DONE\s*:\s*(.+)$' -and -not $isErr) { Finish-Task $true '' $Matches[1].Trim(); return }
    if ($last -match '^TASK_FAILED\s*:\s*(.+)$') { Finish-Task $false $Matches[1].Trim() ''; return }
    $why = if ($isErr) { 'Claude Code ended with an error (see ' + $cur.out + ')' } else { 'no end line TASK_DONE / TASK_FAILED / TASK_QUESTION (see ' + $cur.out + ')' }
    Finish-Task $false $why ''
}

function Start-Task([string]$name) {
    $src = Join-Path $Inbox $name
    $head = (Get-Content -LiteralPath $src -Encoding UTF8 -TotalCount 12) -join "`n"
    if ($head -notmatch 'Автор\s*[—–-]+\s*Claude\s*\(чат') {
        $dst = Move-Safe $src $Rej
        Show-Msg "TASK rejected: ${name}: no header line 'Автор — Claude (чат ...)'; moved to $dst" 'err' $name "rejected (no author line); moved to $dst"
        return
    }
    $dst = Move-Safe $src $Run
    $n = Split-Path $dst -Leaf
    $script:cur = @{ name = $n; base = [IO.Path]::GetFileNameWithoutExtension($n); proc = $null; out = ''; err = ''; session = ''; waiting = $false; question = ''; t0 = Get-Date }
    Show-Msg "TASK started: $n" 'ok' $n 'started; inbox -> running'
    $c = Start-Claude $n (Get-Prompt $n) ''
    $cur.proc = $c.proc; $cur.out = $c.out; $cur.err = $c.err; Save-State
}

function Give-Answer([string]$name) {
    $dst = Move-Safe (Join-Path $Inbox $name) $Run
    Show-Msg "ANSWER received: $name -> task $($cur.name) continues" 'ok' $name "answer -> running; task $($cur.name) resumed"
    $p = "Сейчас $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss'). Пришёл ответ на вопрос tasks\outbox\$($cur.question): файл $dst. Прочитай его и продолжай задание C:\rx\tasks\running\$($cur.name) по тем же правилам (команды оболочки по одной, без цепочек, `$(...) и >; файлы - Write/Edit; последняя строка ответа: TASK_DONE / TASK_FAILED / TASK_QUESTION)."
    $cur.waiting = $false; $cur.question = ''
    $c = Start-Claude $cur.name $p $cur.session
    $cur.proc = $c.proc; $cur.out = $c.out; $cur.err = $c.err; Save-State
}

# ---------- after a restart: a task left in running ----------
foreach ($tf in @(Get-ChildItem -LiteralPath $Run -Filter 'TASK_*.md' -File | Where-Object { $_.Name -notlike '*.result.md' } | Sort-Object LastWriteTime)) {
    $base = [IO.Path]::GetFileNameWithoutExtension($tf.Name)
    $sf = Join-Path $Run ($base + '.state.json')
    $s = $null; if (Test-Path $sf) { try { $s = [System.IO.File]::ReadAllText($sf, $Utf8) | ConvertFrom-Json } catch { } }
    $cur = @{ name = $tf.Name; base = $base; proc = $null; out = ''; err = ''; session = ''; waiting = $false; question = ''; t0 = $tf.LastWriteTime }
    if ($s) { $cur.session = [string]$s.session; $cur.waiting = [bool]$s.waiting; $cur.question = [string]$s.question }
    if ($cur.waiting -and $null -eq $script:keep) {
        $script:keep = $cur
        Show-Msg "TASK waiting for answer: $($cur.name) (question: tasks\outbox\$($cur.question)) - continued after restart" 'attn' $cur.name 'watcher restarted; task still waiting for answer'
    }
    else { Finish-Task $false 'the watcher was stopped while the task was running (its claude stopped with it)' '' }
}
$cur = $keep

$cfg0 = Read-Ini
Show-Msg ("Inbox watching {0} (check every {1} s; settle: TASK {2} min, ANSWER {3} min). Stop: Ctrl+C or close this window." -f $Inbox, $cfg0.poll_sec, $cfg0.settle_task_min, $cfg0.settle_answer_min) 'info' '' 'watcher started'
Write-Log '' ("watcher started (pid {0}, claude {1})" -f $PID, $Claude)

try {
    while ($true) {
      $cfg = Read-Ini
      try {
        $now = Get-Date
        Check-Claude

        # HOLD
        $h = Test-Path (Join-Path $Inbox 'HOLD')
        if ($h -and -not $holdOn) { Show-Msg 'Inbox on hold (file tasks\inbox\HOLD): nothing starts until it is removed' 'attn' 'HOLD' 'hold on' }
        if (-not $h -and $holdOn) { Show-Msg 'Inbox hold released (HOLD removed)' 'attn' 'HOLD' 'hold off' }
        $holdOn = $h

        # files in inbox: arrival, change, removal
        $files = @{}
        foreach ($f in @(Get-ChildItem -LiteralPath $Inbox -File)) { $files[$f.Name] = $f }
        foreach ($k in @($seen.Keys)) {
            if (-not $files.ContainsKey($k)) {
                $where = if (Test-Path (Join-Path $Hold $k)) { 'moved to hold' } else { 'removed from inbox' }
                Show-Msg "$k $where - will not start" 'attn' $k $where
                $seen.Remove($k)
            }
        }
        foreach ($f in $files.Values) {
            $n = $f.Name
            $isTask = $n -like 'TASK_*.md'; $isAns = $n -like 'ANSWER_*.md'
            if (-not ($isTask -or $isAns)) {
                if ($n -ne 'HOLD' -and -not $ignored.ContainsKey($n)) { $ignored[$n] = 1; Write-Log $n 'ignored (not TASK_*.md / ANSWER_*.md / HOLD)' }
                continue
            }
            $settle = if ($isTask) { $cfg.settle_task_min } else { $cfg.settle_answer_min }
            if (-not $seen.ContainsKey($n)) {
                $seen[$n] = @{ first = $now; lastChange = $now; len = $f.Length; mtime = $f.LastWriteTimeUtc }
                $at = $now.AddMinutes($settle)
                Show-Msg ("{0} received: {1}, starts at {2:HH:mm} unless held" -f $(if ($isTask) { 'TASK' } else { 'ANSWER' }), $n, $at) 'attn' $n ("received; settle {0} min; starts at {1:HH:mm}" -f $settle, $at)
                continue
            }
            $s = $seen[$n]
            if ($f.Length -ne $s.len -or $f.LastWriteTimeUtc -ne $s.mtime) {
                $s.len = $f.Length; $s.mtime = $f.LastWriteTimeUtc; $s.lastChange = $now
                Show-Msg ("{0} changed - countdown restarted, starts at {1:HH:mm}" -f $n, $now.AddMinutes($settle)) 'info' $n 'changed; countdown restarted'
            }
        }

        # what may start now
        if (-not $holdOn) {
            $ready = @($seen.GetEnumerator() | Where-Object {
                $st = if ($_.Key -like 'TASK_*') { $cfg.settle_task_min } else { $cfg.settle_answer_min }
                ($now - $_.Value.lastChange).TotalMinutes -ge $st } | Sort-Object { $_.Value.first })
            # an answer for the waiting task
            if ($null -ne $cur -and $cur.waiting) {
                $qb = [IO.Path]::GetFileNameWithoutExtension($cur.question) -replace '^QUESTION_', ''
                $a = $ready | Where-Object { $_.Key -eq "ANSWER_$qb.md" } | Select-Object -First 1
                if ($a) { $seen.Remove($a.Key); Give-Answer $a.Key }
            }
            # answers nobody waits for
            foreach ($a in @($ready | Where-Object { $_.Key -like 'ANSWER_*' })) {
                if (-not $seen.ContainsKey($a.Key)) { continue }
                $waitedFor = ($null -ne $cur -and $cur.waiting -and $a.Key -eq ('ANSWER_' + ([IO.Path]::GetFileNameWithoutExtension($cur.question) -replace '^QUESTION_', '') + '.md'))
                if (-not $waitedFor) { $seen.Remove($a.Key); $d = Move-Safe (Join-Path $Inbox $a.Key) $Rej; Show-Msg "ANSWER without a waiting question: $($a.Key) moved to $d" 'err' $a.Key "rejected (no waiting question); moved to $d" }
            }
            # next task
            if ($null -eq $cur) {
                $nt = $ready | Where-Object { $_.Key -like 'TASK_*' } | Select-Object -First 1
                if ($nt) { $seen.Remove($nt.Key); Start-Task $nt.Key }
            }
        }
      }
      catch {
        # an error of one check must not stop the watcher; a task whose start failed is finished as failed
        $msg = $_.Exception.Message + ' (line ' + $_.InvocationInfo.ScriptLineNumber + ')'
        if ($null -ne $cur -and $null -eq $cur.proc -and -not $cur.waiting) { Finish-Task $false ('inbox_watch error: ' + $msg) '' }
        else { Show-Msg ('inbox_watch error: ' + $msg) 'err' '' ('error: ' + $msg) }
      }
        Start-Sleep -Seconds ([int]$cfg.poll_sec)
    }
}
finally {
    if ($null -ne $cur -and $null -ne $cur.proc -and -not $cur.proc.HasExited) {
        try { & taskkill.exe /PID $cur.proc.Id /T /F | Out-Null } catch { }
        Write-Log $cur.name 'watcher stopped: claude of the running task stopped'
    }
    Write-Log '' 'watcher stopped'
    $mtx.ReleaseMutex()
}
