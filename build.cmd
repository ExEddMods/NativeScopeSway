@echo off
setlocal
cd /d "%~dp0"
where cl.exe >nul 2>&1 || (echo Run from an x64 Visual Studio developer prompt. & exit /b 1)
set "opts=/nologo /std:c++20 /EHsc /O2 /MT /W4 /WX /Brepro"
rc /nologo version.rc || exit /b 1
cl %opts% /LD bridge.cpp version.res /link /Brepro /OUT:NativeScopeSway.dll || exit /b 1
python -E verify.py || exit /b 1
if "%~1"=="" exit /b 0
cl %opts% tests.cpp || exit /b 1
cl %opts% profiletest.cpp || exit /b 1
python -E regress.py "%~1" || exit /b 1
