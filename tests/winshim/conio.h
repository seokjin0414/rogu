// 개발용 가짜 conio.h: _getch 는 테스트가 넣어 둔 바이트를 차례로 돌려준다
#pragma once
#include <deque>
namespace winshim {
inline std::deque<int>& keys() { static std::deque<int> q; return q; }
inline bool& starved() { static bool v = false; return v; }   // 넣어 둔 바이트보다 더 읽으려 함
}
inline int _getch()
{
    if (winshim::keys().empty()) {
        winshim::starved() = true;
        return 'z';
    }
    int c = winshim::keys().front();
    winshim::keys().pop_front();
    return c;
}
inline int _kbhit() { return winshim::keys().empty() ? 0 : 1; }
