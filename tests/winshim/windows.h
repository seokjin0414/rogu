// 개발용 가짜 windows.h: check_windows.cpp 가 rogu.cpp 의 Windows 분기를 Mac 에서 컴파일·실행하려고 쓴다.
// rogu.cpp 가 부르는 함수만, 콘솔 상태를 변수로 흉내 낸다. 실제 Windows API 의 동작을 보증하지는 않는다
#pragma once
#include <cstddef>
typedef void* HANDLE;
typedef unsigned long DWORD;
typedef unsigned int UINT;
typedef int BOOL;
typedef unsigned char BYTE;
typedef short SHORT;
#define WINAPI
#define TRUE 1
#define FALSE 0
#define CP_UTF8 65001
#define STD_OUTPUT_HANDLE ((DWORD)-11)
typedef BOOL (*PHANDLER_ROUTINE)(DWORD);
struct SMALL_RECT { SHORT Left, Top, Right, Bottom; };
struct CONSOLE_SCREEN_BUFFER_INFO { SMALL_RECT srWindow; };

namespace winshim {
inline UINT& outputCP() { static UINT v = 949; return v; }       // 한국어 Windows 콘솔 기본값
inline UINT& inputCP() { static UINT v = 949; return v; }
inline DWORD& outMode() { static DWORD v = 0x3; return v; }
inline PHANDLER_ROUTINE& ctrlHandler() { static PHANDLER_ROUTINE v = nullptr; return v; }
inline int& cols() { static int v = 80; return v; }
inline int& rows() { static int v = 24; return v; }
}

inline HANDLE GetStdHandle(DWORD) { return (HANDLE)1; }
inline BOOL GetConsoleMode(HANDLE, DWORD* mode) { *mode = winshim::outMode(); return TRUE; }
inline BOOL SetConsoleMode(HANDLE, DWORD mode) { winshim::outMode() = mode; return TRUE; }
inline UINT GetConsoleOutputCP() { return winshim::outputCP(); }
inline BOOL SetConsoleOutputCP(UINT cp) { winshim::outputCP() = cp; return TRUE; }
inline UINT GetConsoleCP() { return winshim::inputCP(); }
inline BOOL SetConsoleCtrlHandler(PHANDLER_ROUTINE h, BOOL add) { if (add) winshim::ctrlHandler() = h; return TRUE; }
inline BOOL WriteFile(HANDLE, const void*, DWORD n, DWORD* written, void*) { *written = n; return TRUE; }
// CP949 의 2바이트 글자 첫 바이트는 0x81~0xFE
inline BOOL IsDBCSLeadByteEx(UINT cp, BYTE b) { return cp == 949 && b >= 0x81 && b <= 0xFE; }
inline BOOL GetConsoleScreenBufferInfo(HANDLE, CONSOLE_SCREEN_BUFFER_INFO* info)
{
    info->srWindow.Left = 0;
    info->srWindow.Top = 0;
    info->srWindow.Right = (SHORT)(winshim::cols() - 1);
    info->srWindow.Bottom = (SHORT)(winshim::rows() - 1);
    return TRUE;
}
