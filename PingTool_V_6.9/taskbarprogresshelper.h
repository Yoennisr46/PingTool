#ifndef TASKBARPROGRESSHELPER_H
#define TASKBARPROGRESSHELPER_H
#pragma once
#include <QWidget>
#ifdef Q_OS_WIN
#include <shobjidl.h>
#include <windows.h>
#endif


class taskBarProgressHelper
{
#ifdef Q_OS_WIN
public:
    taskBarProgressHelper(QWidget *wi);
    ~taskBarProgressHelper();
    void setProgressValue(int value, int maximum);
    void setProgressState(TBPFLAG state);
private:
    HWND hwnd;
    ITaskbarList3* taskbar = nullptr;
#endif
};

#endif // TASKBARPROGRESSHELPER_H
