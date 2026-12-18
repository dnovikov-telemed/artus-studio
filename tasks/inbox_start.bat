@echo off
rem Inbox of C:\rx\tasks: watches tasks\inbox and runs the tasks (TASK_inbox_mode.md). Stop: Ctrl+C or close the window.
title Inbox
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "C:\rx\tasks\inbox_watch.ps1"
pause
