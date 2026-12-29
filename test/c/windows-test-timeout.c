/* AI-authored Win32 subprocess deadline for tests.
 * Usage: windows-test-timeout.exe MILLISECONDS PROGRAM [ARGS...]
 * Timeout and runner failures use exit codes distinct from the test verdicts. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

static const char *child_command_line(void) {
    const char *arg = GetCommandLineA();
    /* Skip this runner's executable name, which may be quoted. */
    if (*arg == '"') {
        while (*++arg && *arg != '"') {}
        if (*arg) ++arg;
    } else {
        while (*arg && *arg != ' ' && *arg != '\t') ++arg;
    }
    while (*arg == ' ' || *arg == '\t') ++arg;
    /* Skip the decimal timeout. Preserve the child's original quoting. */
    while (*arg >= '0' && *arg <= '9') ++arg;
    while (*arg == ' ' || *arg == '\t') ++arg;
    return arg;
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fputs("usage: windows-test-timeout MILLISECONDS PROGRAM [ARGS...]\n", stderr);
        return 125;
    }
    char *end;
    unsigned long timeout = strtoul(argv[1], &end, 10);
    if (*argv[1] < '0' || *argv[1] > '9' || *end || timeout == 0 || timeout >= INFINITE) {
        fputs("invalid subprocess timeout\n", stderr);
        return 125;
    }

    /* CreateProcess can modify its command line. */
    char *command_line = _strdup(child_command_line());
    if (!command_line) {
        fputs("could not allocate subprocess command line\n", stderr);
        return 125;
    }
    STARTUPINFOA startup = {0};
    PROCESS_INFORMATION child = {0};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    BOOL started = CreateProcessA(NULL, command_line, NULL, NULL, TRUE, 0, NULL, NULL, &startup, &child);
    DWORD start_error = started ? ERROR_SUCCESS : GetLastError();
    free(command_line);
    if (!started) {
        fprintf(stderr, "could not start %s: Win32 error %lu\n", argv[2], (unsigned long) start_error);
        return 125;
    }
    CloseHandle(child.hThread);

    DWORD code = 125;
    DWORD result = WaitForSingleObject(child.hProcess, timeout);
    if (result == WAIT_OBJECT_0) {
        if (!GetExitCodeProcess(child.hProcess, &code)) code = 125;
    } else {
        if (result == WAIT_TIMEOUT) {
            fprintf(stderr, "%s timed out after %lu ms\n", argv[2], timeout);
            code = 124;
        } else {
            fprintf(stderr, "could not wait for %s: Win32 error %lu\n", argv[2], (unsigned long) GetLastError());
        }
        if (TerminateProcess(child.hProcess, code)) WaitForSingleObject(child.hProcess, 5000);
    }
    CloseHandle(child.hProcess);
    return (int) code;
}
