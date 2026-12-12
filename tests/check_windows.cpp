// 개발용 검사: rogu.cpp 의 Windows 분기(_WIN32)를 Mac 에서 가짜 windows.h·conio.h(tests/winshim)로
// 컴파일해 키 입력(방향키·한글 2바이트)과 콘솔 설정 되돌리기를 확인한다.
// 가짜 헤더는 rogu.cpp 가 부르는 API 의 문서상 동작만 흉내 내므로, 실제 Windows 실행을 대신하지는 않는다.
// 빌드: clang++ -std=c++14 -Itests/winshim tests/check_windows.cpp
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <queue>
#include <random>
#include <sstream>
#include <string>
#include <vector>

// 표준 헤더를 먼저 넣은 뒤에 _WIN32 를 켜야 표준 라이브러리는 Mac 용 그대로 쓰고 rogu.cpp 만 Windows 분기를 탄다
#ifndef _WIN32
#define _WIN32 1
#endif
#ifndef ROGU_SRC
#define ROGU_SRC "../rogu.cpp"
#endif
#define main rogu_main
#include ROGU_SRC
#undef main

static int failures = 0;

#define CHECK(cond, msg)                                       \
    do {                                                       \
        if (!(cond)) {                                         \
            cerr << "[실패] " << msg << " (" #cond ")\n";      \
            failures++;                                        \
        }                                                      \
    } while (0)

void feed(std::initializer_list<int> bytes)
{
    winshim::keys().clear();
    winshim::starved() = false;
    for (int b : bytes)
        winshim::keys().push_back(b);
}

// 방향키는 (0 또는 224, 스캔 코드) 두 바이트, 글자는 소문자로
void testArrowsAndLetters()
{
    feed({224, 72, 224, 80, 0, 75, 224, 77, 'W', 13, 27, 8});
    CHECK(readKey() == KEY_UP, "224 72 = 위");
    CHECK(readKey() == KEY_DOWN, "224 80 = 아래");
    CHECK(readKey() == KEY_LEFT, "0 75 = 왼쪽 (숫자 패드)");
    CHECK(readKey() == KEY_RIGHT, "224 77 = 오른쪽");
    CHECK(readKey() == 'w', "대문자 W 는 w");
    CHECK(readKey() == 13, "엔터 = 13 (askSeed·결과 화면이 받음)");
    CHECK(readKey() == 27, "ESC = 27");
    CHECK(readKey() == 8, "백스페이스 = 8 (askSeed 가 지움으로 받음)");
    CHECK(!winshim::starved(), "넣은 바이트만큼만 읽음");
}

// 한글 입력 상태의 글자(CP949 2바이트)는 어떤 키로도 읽히지 않고, 뒤 키를 먹지도 않는다.
// CP949 2바이트 글자 전체: 첫 바이트 0x81~0xC6 은 둘째 바이트 0x41~0x5A·0x61~0x7A·0x81~0xFE, 0xC7~0xFE 는 0xA1~0xFE
void testHangulBytes()
{
    int bad = 0, total = 0;
    string firstBad;
    for (int lead = 0x81; lead <= 0xFE; lead++) {
        for (int trail = 0x41; trail <= 0xFE; trail++) {
            bool valid = lead <= 0xC6 ? ((trail >= 0x41 && trail <= 0x5A) || (trail >= 0x61 && trail <= 0x7A) ||
                                         trail >= 0x81)
                                      : trail >= 0xA1;
            if (!valid)
                continue;
            total++;
            feed({lead, trail, 'x'});
            int k1 = readKey();
            int k2 = readKey();
            if (k1 != 0 || k2 != 'x' || winshim::starved()) {
                if (bad++ == 0) {
                    ostringstream s;
                    s << hex << uppercase << lead << ' ' << trail << " -> " << dec << k1 << ", " << k2;
                    firstBad = s.str();
                }
            }
        }
    }
    CHECK(bad == 0, "CP949 2바이트 글자 " << total << "개 중 " << bad << "개가 키로 읽히거나 뒤 키를 먹음 (첫 사례 "
                                         << firstBad << ")");
}

// 시작할 때 바꾼 코드 페이지·콘솔 모드를 끝날 때(정상 종료·Ctrl+C) 되돌린다
void testConsoleRestore()
{
    winshim::outputCP() = 949;
    winshim::outMode() = 0x3;
    initConsole();
    // clang 은 한글 리터럴을 UTF-8 로 컴파일하므로 /utf-8 로 빌드한 경우와 같다
    CHECK(winshim::outputCP() == CP_UTF8, "UTF-8 빌드는 콘솔 출력을 65001 로");
    CHECK((winshim::outMode() & 0x0004) != 0, "ANSI 코드 해석(VT) 켬");
    CHECK(winshim::ctrlHandler() != nullptr, "Ctrl+C 처리 함수 등록");
    restoreConsole();
    CHECK(winshim::outputCP() == 949, "정상 종료 뒤 코드 페이지가 원래(949)로");
    CHECK(winshim::outMode() == 0x3, "정상 종료 뒤 콘솔 모드가 원래대로");

    winshim::outputCP() = 437;           // 영문 Windows 등 다른 기본값에서도 그대로 되돌리는지
    initConsole();
    CHECK(winshim::outputCP() == CP_UTF8, "437 에서 시작해도 65001 로");
    BOOL passOn = winshim::ctrlHandler() ? winshim::ctrlHandler()(0) : TRUE;
    CHECK(passOn == FALSE, "Ctrl+C 처리 함수는 종료를 막지 않음(FALSE)");
    CHECK(winshim::outputCP() == 437 && winshim::outMode() == 0x3, "Ctrl+C 때도 코드 페이지·콘솔 모드를 되돌림");
}

void testFlushAndSize()
{
    feed({'d', 'd', 'd'});
    flushInput();
    CHECK(winshim::keys().empty(), "flushInput 이 쌓인 키를 모두 버림");
    int cols = 0, rows = 0;
    winshim::cols() = 100;
    winshim::rows() = 30;
    consoleSize(cols, rows);
    CHECK(cols == 100 && rows == 30, "창 크기 = srWindow 의 가로·세로");
}

int main()
{
    streambuf* original = cout.rdbuf();
    cout.rdbuf(nullptr);
    testArrowsAndLetters();
    testHangulBytes();
    testConsoleRestore();
    testFlushAndSize();
    cout.rdbuf(original);
    cout.clear();
    cout << "Windows 분기 검사(가짜 windows.h), 실패 " << failures << "\n";
    return failures == 0 ? 0 : 1;
}
