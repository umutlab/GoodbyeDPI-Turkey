#include <windows.h>
#include <stdio.h>
#include "goodbyedpi.h"
#include "service.h"

#define SERVICE_NAME "GoodbyeDPI"

static SERVICE_STATUS ServiceStatus;
static SERVICE_STATUS_HANDLE hStatus;
static int service_argc = 0;
static char **service_argv = NULL;

int service_register(int argc, char *argv[])
{
    SERVICE_TABLE_ENTRYA table[] = {
        {SERVICE_NAME, service_main},
        {NULL, NULL}
    };

    // The dispatcher blocks the original main, so its argv stays alive.
    // ServiceMain receives a different argument list from the SCM.
    service_argc = argc;
    service_argv = argv;
    return StartServiceCtrlDispatcherA(table);
}

void WINAPI service_main(DWORD argc __attribute__((unused)),
                         LPSTR *argv __attribute__((unused)))
{
    // Initialize service status structure
    ServiceStatus.dwServiceType = SERVICE_WIN32_OWN_PROCESS; 
    ServiceStatus.dwCurrentState = SERVICE_RUNNING;
    ServiceStatus.dwControlsAccepted = SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN;
    ServiceStatus.dwWin32ExitCode = 0;
    ServiceStatus.dwServiceSpecificExitCode = 0;
    ServiceStatus.dwCheckPoint = 0;
    ServiceStatus.dwWaitHint = 0;

    // Register the service control handler function
    hStatus = RegisterServiceCtrlHandlerA(
        SERVICE_NAME,
        service_controlhandler);
    if (hStatus == (SERVICE_STATUS_HANDLE)0)
    {
        // Registering Control Handler failed
        return;
    }

    // Update service status to running
    SetServiceStatus(hStatus, &ServiceStatus);

    // Calling main with saved argc & argv
    ServiceStatus.dwWin32ExitCode = (DWORD)main(service_argc, service_argv);
    ServiceStatus.dwCurrentState  = SERVICE_STOPPED;
    ServiceStatus.dwWaitHint      = 0;
    SetServiceStatus(hStatus, &ServiceStatus);
    return;
}

// Control handler function
void WINAPI service_controlhandler(DWORD request)
{
    switch(request)
    {
        case SERVICE_CONTROL_STOP:
        case SERVICE_CONTROL_SHUTDOWN:
            // Report the pending stop first: service_main() may report
            // SERVICE_STOPPED as soon as request_stop() is called, and a
            // late SERVICE_STOP_PENDING would overwrite it.
            ServiceStatus.dwCurrentState  = SERVICE_STOP_PENDING;
            ServiceStatus.dwWaitHint      = 5000;
            SetServiceStatus(hStatus, &ServiceStatus);
            // Ask the packet loop to stop. main() closes the WinDivert
            // handles itself, and service_main() reports SERVICE_STOPPED
            // once main() has returned. Closing the handles from this
            // thread raced with WinDivertSend on the main thread.
            request_stop();
            return;
        default:
            break;
    }
    // Report current status
    SetServiceStatus(hStatus, &ServiceStatus);
    return;
}
