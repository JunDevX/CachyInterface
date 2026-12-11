#include <windows.h>

#include <objbase.h>
#include <objidl.h>
#include <gdiplus.h>

#include "core/App.h"

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\CachyInterface.SingleInstance");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND host = FindWindowW(L"CachyInterface.Host", nullptr)) {
            PostMessageW(host, RegisterWindowMessageW(L"CachyInterface.ShowSettings"), 0, 0);
        }
        CloseHandle(mutex);
        CoUninitialize();
        return 0;
    }

    Gdiplus::GdiplusStartupInput startupInput;
    ULONG_PTR gdiplusToken = 0;
    Gdiplus::GdiplusStartup(&gdiplusToken, &startupInput, nullptr);

    int exitCode = 0;
    {
        App& app = App::Instance();
        if (app.Initialize(instance)) {
            app.Run();
            app.Shutdown();
        } else {
            MessageBoxW(nullptr, L"CachyInterface could not start.", L"CachyInterface", MB_ICONERROR);
            exitCode = 1;
        }
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    if (mutex) {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
    }
    CoUninitialize();
    return exitCode;
}
