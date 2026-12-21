@echo off
setlocal
pushd "%~dp0" || exit /b 1
set "bundled=%USERPROFILE%\.cache\codex-runtimes\codex-primary-runtime\dependencies\python\python.exe"
where py.exe >nul 2>&1
if not errorlevel 1 (
    py -3 -B tools\regression.py %*
) else if exist "%bundled%" (
    "%bundled%" -B tools\regression.py %*
) else (
    python -B tools\regression.py %*
)
set "result=%errorlevel%"
popd
exit /b %result%
