@echo off
rem Double-click to apply SuperFast Go low-data settings (asks for Administrator permission)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Enable-LowDataMode.ps1"
