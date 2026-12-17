#include "taskbarprogresshelper.h"
#ifdef Q_OS_WIN
taskBarProgressHelper::taskBarProgressHelper(QWidget *window) {
    hwnd = reinterpret_cast<HWND>(window->winId());
    CoInitialize(nullptr);
    HRESULT hr = CoCreateInstance(CLSID_TaskbarList, nullptr,CLSCTX_INPROC_SERVER,IID_ITaskbarList3,(void**)&taskbar);

    if (SUCCEEDED(hr)){
        taskbar->HrInit();
    }
}

void taskBarProgressHelper::setProgressValue(int value, int maximum){
    if(taskbar){
        taskbar->SetProgressValue(hwnd,value,maximum);
    }
}

void taskBarProgressHelper::setProgressState(TBPFLAG state){
    if(taskbar){
        taskbar->SetProgressState(hwnd,state);
    }
}

taskBarProgressHelper::~taskBarProgressHelper() {
    if (taskbar) { taskbar->Release(); taskbar = nullptr; }
    CoUninitialize();
}
#endif
