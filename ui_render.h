// ====================================================================
//  ui_render.h — GDI+ 绘制函数声明
// ====================================================================
#pragma once

#include <windows.h>
#include <gdiplus.h>
#include "app_state.h"

// 坐标计算（被 ui_window.cpp 和 ui_render.cpp 共用）
void recalcLayout(int w, int h);
Gdiplus::PointF playerPosF(int idx);

// 完整帧渲染
void drawFrame(HDC hdc, int w, int h);

// 工具栏自绘
void drawToolbar(HDC hdc, int w, int y);
int  hitTestToolbar(int mx, int my, int w, int toolbarY, int toolbarH);

// 无缓冲版（接受 Graphics&，用于统一缓冲区绘制）
void drawFrameGdi(Gdiplus::Graphics& g, int w, int h);
void drawToolbarGdi(Gdiplus::Graphics& g, int w, int th);
