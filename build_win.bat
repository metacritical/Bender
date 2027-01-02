@rem Build bender on windows
@rem
@rem Open a "Windows SDK Command Shell" and cd to the bender directory
@rem Then run this script with no arguments to build the executable

@echo off

@rem Ensure correct command prompt
@if not defined INCLUDE goto :BADCMD

@rem Sub commands
@if "%1"=="help" goto HELP
@if "%1"=="clean" goto CLEAN
@if "%1"=="test" goto TEST
@if "%1"=="test-context" goto TESTCONTEXT
@if "%1"=="dist" goto DIST
@if "%1"=="install" goto INSTALL
@if "%1"=="all" goto ALL

@rem Set compile and link options here
@setlocal

@rem Example use asan
@rem set BENDER_COMPILE=cl /std:c11 /nologo /Isrc\include /Isrc\conf /c /O2 /W3 /D_CRT_SECURE_NO_WARNINGS /MD /fsanitize=address /Zi
@rem set BENDER_LINK=link /nologo clang_rt.asan_dynamic-x86_64.lib clang_rt.asan_dynamic_runtime_thunk-x86_64.lib

if DEFINED CLANG (
    @set "COMPILER=clang-cl.exe /clang:-std=c11"
) else (
    @set "COMPILER=cl.exe /std:c11"
)
if DEFINED SANITIZE (
    @set "SANITIZERS=/fsanitize=address"
) else (
    @set "SANITIZERS="
)
@set BENDER_COMPILE=%COMPILER% /nologo /Isrc\include /Isrc\conf /c /O2 /W3 /D_CRT_SECURE_NO_WARNINGS /MD %SANITIZERS%
@rem C functions are registry keys, even for identical unavailable-device stubs.
@rem AI-authored by OpenAI GPT-6.3 Astra.
@set BENDER_LINK=link /nologo /OPT:NOICF

@set BENDER_LINK_STATIC=lib /nologo

@rem Add bender build tag
if not "%BENDER_BUILD%" == "" (
    @set BENDER_COMPILE=%BENDER_COMPILE% /DBENDER_BUILD="\"%BENDER_BUILD%\""
)

if not exist build mkdir build
if not exist build\core mkdir build\core
if not exist build\c mkdir build\c
if not exist build\boot mkdir build\boot

@rem MSVC x64 uses a separate switch object. Clang keeps its inline assembly.
@set "BENDER_CONTEXT_OBJ="
if not defined CLANG (
    ml64 /nologo /c /Fobuild\fiber_win64.obj src\core\fiber_win64.asm
    @if errorlevel 1 goto :BUILDFAIL
    @set "BENDER_CONTEXT_OBJ=build\fiber_win64.obj"
)

@rem Build the bootstrap interpreter
for %%f in (src\core\*.c) do (
    %BENDER_COMPILE% /DBENDER_BOOTSTRAP /Fobuild\boot\%%~nf.obj %%f
    @if errorlevel 1 goto :BUILDFAIL
)
for %%f in (src\boot\*.c) do (
    %BENDER_COMPILE% /DBENDER_BOOTSTRAP /Fobuild\boot\%%~nf.obj %%f
    @if errorlevel 1 goto :BUILDFAIL
)
%BENDER_LINK% /out:build\bender_boot.exe build\boot\*.obj %BENDER_CONTEXT_OBJ%
@if errorlevel 1 goto :BUILDFAIL
@rem note that there is no default syspath being baked in
build\bender_boot . > build\c\bender.c
@if errorlevel 1 goto :BUILDFAIL

@rem Build the sources
%BENDER_COMPILE% /Fobuild\bender.obj build\c\bender.c
@if errorlevel 1 goto :BUILDFAIL
%BENDER_COMPILE% /Fobuild\shell.obj src\mainclient\shell.c
@if errorlevel 1 goto :BUILDFAIL

@rem Build the resources
rc /nologo /fobuild\bender_win.res bender_win.rc
@if errorlevel 1 goto :BUILDFAIL

@rem Link everything to main client
%BENDER_LINK% /out:bender.exe build\bender.obj build\shell.obj build\bender_win.res %BENDER_CONTEXT_OBJ%
@if errorlevel 1 goto :BUILDFAIL

@rem Build static library (libbender.lib)
%BENDER_LINK_STATIC% /out:build\libbender.lib build\bender.obj %BENDER_CONTEXT_OBJ%
@if errorlevel 1 goto :BUILDFAIL

@rem Build the test fixtures with the same compiler and sanitizer options.
%BENDER_COMPILE% /Fobuild\test-proc-map-saturated.obj test\c\test-proc-map-saturated.c
@if errorlevel 1 goto :BUILDFAIL
%BENDER_LINK% /out:build\test-proc-map-saturated.exe build\test-proc-map-saturated.obj build\libbender.lib
@if errorlevel 1 goto :BUILDFAIL
%BENDER_COMPILE% /Fobuild\windows-test-timeout.obj test\c\windows-test-timeout.c
@if errorlevel 1 goto :BUILDFAIL
%BENDER_LINK% /out:build\windows-test-timeout.exe build\windows-test-timeout.obj
@if errorlevel 1 goto :BUILDFAIL

echo === Successfully built bender.exe for Windows ===
echo === Run 'build_win test' to run tests. ==
echo === Run 'build_win clean' to delete build artifacts. ===
exit /b 0

@rem Not using correct command line
:BADCMD
@echo You must open an x64 Visual Studio Developer Command Prompt to run this script
exit /b 1

@rem Show help
:HELP
@echo.
@echo Usage: build_win [subcommand=clean,help,test,test-context,dist]
@echo.
@echo Script to build bender on Windows x64. Use the x64 Visual Studio
@echo command prompt.
exit /b 0

@rem Clean build artifacts
:CLEAN
del *.exe *.lib *.exp *.msi *.wixpdb
rd /s /q build
if exist dist (
    rd /s /q dist
)
exit /b 0

@rem Run tests
:TEST
@setlocal
@if not defined TMPDIR if defined TEMP set "TMPDIR=%TEMP%"
@if not defined TMPDIR if defined TMP set "TMPDIR=%TMP%"
@rem NT exception statuses can appear as negative signed values. Check
@rem both sides of zero inside the loop. AI-authored by OpenAI GPT-6.3 Astra.
for %%f in (test\suite*.ben) do (
    "%~dp0bender.exe" "%%f"
    @if errorlevel 1 goto TESTFAIL
    @if not errorlevel 0 goto TESTFAIL
)
exit /b 0

@rem Test the context switch and prime from the built static library.
:TESTCONTEXT
ml64 /nologo /c /Fobuild\windows-fiber-probe.obj test\c\windows-fiber-switch.asm
@if errorlevel 1 goto TESTFAIL
cl /nologo /O2 /W3 /MD /Isrc\include /Isrc\conf /Fobuild\windows-fiber-switch.obj /Febuild\windows-fiber-switch.exe test\c\windows-fiber-switch.c build\windows-fiber-probe.obj build\libbender.lib
@if errorlevel 1 goto TESTFAIL
build\windows-fiber-switch.exe
@if errorlevel 1 goto TESTFAIL
@if not errorlevel 0 goto TESTFAIL
cl /nologo /std:c11 /O2 /W3 /MD /Isrc\include /Isrc\conf /Fobuild\windows-fiber-bounds.obj /Febuild\windows-fiber-bounds.exe test\c\windows-fiber-bounds.c build\libbender.lib /link /OPT:NOICF
@if errorlevel 1 goto TESTFAIL
build\windows-fiber-bounds.exe
@if errorlevel 1 goto TESTFAIL
@if not errorlevel 0 goto TESTFAIL
call test\windows-suite-exit.bat
@if errorlevel 1 goto TESTFAIL
@if not errorlevel 0 goto TESTFAIL
exit /b 0

@rem Build a dist directory
:DIST
mkdir dist
bender.exe tools\gendoc.ben > dist\doc.html
bender.exe tools\removecr.ben dist\doc.html
bender.exe tools\removecr.ben build\c\bender.c

copy build\c\bender.c dist\bender.c
copy src\core\fiber_win64.asm dist\fiber_win64.asm
@if errorlevel 1 goto BUILDFAIL
copy src\mainclient\shell.c dist\shell.c
copy src\mainclient\repl-syntax.h dist\repl-syntax.h
copy bender.exe dist\bender.exe
copy LICENSE dist\LICENSE
copy README.md dist\README.md

copy bender.lib dist\bender.lib
copy bender.exp dist\bender.exp

bender.exe tools\patch-header.ben src\include\bender.h src\conf\benderconf.h build\bender.h
copy build\bender.h dist\bender.h
copy build\libbender.lib dist\libbender.lib

@rem Create installer
bender.exe -e "(->> bender/version (peg/match ''(* :d+ `.` :d+ `.` :d+)) first print)" > build\version.txt
bender.exe -e "(print (os/arch))" > build\arch.txt
set /p BENDER_VERSION= < build\version.txt
set /p BUILDARCH= < build\arch.txt
echo "BENDER_VERSION is %BENDER_VERSION%"
if defined APPVEYOR_REPO_TAG_NAME (
    set RELEASE_VERSION=%APPVEYOR_REPO_TAG_NAME%
) else (
    set RELEASE_VERSION=%BENDER_VERSION%
)
if defined CI (
    set WIXBIN="%WIX%bin\"
    echo WIXBIN = %WIXBIN%
) else (
    set WIXBIN=
)

set WIXARCH=%BUILDARCH%
if "%WIXARCH%"=="aarch64" (
    set WIXARCH=arm64
)

%WIXBIN%candle.exe tools\msi\bender.wxs -arch %WIXARCH% -out build\
%WIXBIN%light.exe "-sice:ICE38" -b tools\msi -ext WixUIExtension build\bender.wixobj -out bender-%RELEASE_VERSION%-windows-%BUILDARCH%-installer.msi
exit /b 0

@rem Run the installer. (Installs to the local user with default settings)
:INSTALL
FOR %%a in (bender-*-windows-*-installer.msi) DO (
    @echo Running Installer %%a...
    %%a /QN
)
exit /b 0

@rem build, test, dist, install. Useful for local dev.
:ALL
call %0 build
@if errorlevel 1 exit /b 1
call %0 test
@if errorlevel 1 exit /b 1
call %0 dist
@if errorlevel 1 exit /b 1
call %0 install
@if errorlevel 1 exit /b 1
@echo Done!
exit /b 0

:TESTFAIL
@echo.
@echo *******************************************************
@echo *** Tests FAILED -- Please check the error messages ***
@echo *******************************************************
exit /b 1

@rem Build failed
:BUILDFAIL
@echo.
@echo *******************************************************
@echo *** Build FAILED -- Please check the error messages ***
@echo *******************************************************
exit /b 1
