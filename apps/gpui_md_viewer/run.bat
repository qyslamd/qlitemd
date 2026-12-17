@echo off
setlocal
set RUSTC_BOOTSTRAP=1
set "ROOT=%~dp0..\.."
set "PATH=%ROOT%\build_core_x64\bin;%PATH%"
cd /d "%~dp0rust"
cargo +1.95.0 run -- %*
