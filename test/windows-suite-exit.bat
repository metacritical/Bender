@rem Check the actual build_win suite loop with both signs of failure.
@rem The negative case returns a number without raising an exception.
@rem AI-authored by OpenAI GPT-6.3 Astra.
@echo off
setlocal EnableExtensions
set "runner=%CD%\build_win.bat"
set "dir=build\suite-exit-%RANDOM%-%RANDOM%"
mkdir "%dir%"
if errorlevel 1 exit /b 1
pushd "%dir%"
if errorlevel 1 exit /b 1
mkdir test
if errorlevel 1 goto fail
>test\suite-status.ben echo (def status (os/getenv "BENDER_TEST_STATUS"))
>>test\suite-status.ben echo (spit (string "ran-" status) status)
>>test\suite-status.ben echo (os/exit (scan-number status))
set "BENDER_TEST_STATUS=0"
call "%runner%" test
if errorlevel 1 goto fail
if not errorlevel 0 goto fail
if not exist ran-0 goto fail
for %%i in (17 -1073741819) do (
    set "BENDER_TEST_STATUS=%%i"
    call "%runner%" test >result.log 2>&1
    if not errorlevel 1 goto fail
    if errorlevel 2 goto fail
    if not exist ran-%%i goto fail
)
popd
rd /s /q "%dir%"
echo Win64 suite status checks passed
exit /b 0
:fail
popd
echo Win64 suite status check failed. See %dir%
exit /b 1
