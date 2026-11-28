@echo off
setlocal
cd /d "%~dp0"

echo ========================================================
echo              CHARADOKU SERVER LAUNCHER
echo ========================================================
echo.

:: 1. Gracefully stop any existing server process to free the port and executable file lock
taskkill /F /IM charadoku_server.exe >nul 2>&1
timeout /t 1 /nobreak >nul

:: 2. Compile latest server code with GCC if compiler is available
where gcc >nul 2>&1
if %errorlevel% equ 0 (
    echo Compiling C backend server with MinGW-w64 GCC...
    gcc -Wall -O2 c_backend\server.c -o charadoku_server.exe -lws2_32
    if errorlevel 1 (
        echo [WARNING] Recompilation failed. Checking for existing charadoku_server.exe...
        if not exist "charadoku_server.exe" (
            echo [ERROR] No existing charadoku_server.exe found. Build failed.
            pause
            exit /b 1
        )
        echo Using previously compiled charadoku_server.exe.
    ) else (
        echo Compilation succeeded!
    )
) else (
    echo GCC not found in PATH. Checking for existing charadoku_server.exe...
    if not exist "charadoku_server.exe" (
        echo [ERROR] charadoku_server.exe not found and GCC compiler is not installed.
        echo Please install MinGW-w64 GCC and add it to your PATH.
        pause
        exit /b 1
    )
    echo Using existing charadoku_server.exe build.
)

:: 3. Launch the game in the user's default browser
echo.
echo Opening game in your browser at http://127.0.0.1:8080 ...
start "" "http://127.0.0.1:8080"

:: 4. Start the server
echo Starting CharaDoku Server...
echo Press Ctrl+C in this window to stop the server.
echo.
charadoku_server.exe %*

pause
