// =====================================================================
//  ROGU - 텍스트 기반 턴제 던전 로그라이크
//  B1~B4 무작위 던전을 내려가 B5 의 그림자 군주를 처치하면 클리어
// =====================================================================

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

#ifdef _WIN32
#ifndef NOMINMAX            // (MinGW 표준 라이브러리는 이미 정의해 둠)
#define NOMINMAX            // windows.h 의 min/max 매크로가 std::min/max 를 가리지 않게
#endif
#include <windows.h>
#include <conio.h>
#else
#include <cerrno>
#include <csignal>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

using namespace std;

// =====================================================================
//  1. 콘솔 입출력
//  엔터 없이 키 하나를 바로 읽는 기능은 표준 C++ 에 없어 OS 마다 다르게 구현한다.
//  화면 제어(지우기·커서 이동·색)는 ANSI 이스케이프 코드로 Mac·Windows 공통.
// =====================================================================

// readKey() 가 방향키를 돌려줄 때 쓰는 값 (일반 문자 코드 0~255 와 겹치지 않게)
const int KEY_UP = 1000;
const int KEY_DOWN = 1001;
const int KEY_LEFT = 1002;
const int KEY_RIGHT = 1003;

// ANSI 색 코드. 모두 0(초기화)으로 시작해 글자색과 바탕색을 함께 정한다: 바탕을 검정(40)으로 직접 칠해야
// 흰 바탕 터미널에서도 흰 벽이 보이고, 앞 칸의 빨간 바탕·굵은 글씨가 다음 칸으로 번지지 않는다
const char* const COLOR_BASE = "\x1b[0;37;40m";    // 기본: 검은 바탕에 밝은 회색 글자 (Windows 콘솔 기본색)
const char* const COLOR_GRAY = "\x1b[0;90;40m";    // 기억만 남은 칸
const char* const COLOR_LIGHT = "\x1b[0;37;40m";   // 보이는 바닥
const char* const COLOR_WHITE = "\x1b[0;97;40m";   // 보이는 벽
const char* const COLOR_RED = "\x1b[0;91;40m";     // 몬스터, 낮은 HP
const char* const COLOR_GREEN = "\x1b[0;92;40m";   // 계단, 높은 HP
const char* const COLOR_YELLOW = "\x1b[0;93;40m";  // 아이템, 중간 HP
const char* const COLOR_MAGENTA = "\x1b[0;95;40m"; // 정수
const char* const COLOR_CYAN = "\x1b[0;96;40m";    // 플레이어
const char* const COLOR_ALERT = "\x1b[0;97;41m";   // 추적자 (빨간 바탕 흰 글자)
const char* const COLOR_BOSS = "\x1b[0;1;95;40m";  // 보스 (굵은 보라)
const char* const COLOR_TERMINAL = "\x1b[0m";      // 터미널 원래 색 (게임을 끝낼 때)

#ifdef _WIN32
// 프로그램 시작 전 콘솔 설정 (끝날 때 되돌림). 코드 페이지는 콘솔 창의 설정이라 되돌리지 않으면
// 같은 cmd 창에서 다음에 실행하는 프로그램의 한글이 깨진다
static UINT g_savedOutputCP = 0;
static DWORD g_savedOutMode = 0;
static bool g_haveOutMode = false;

void restoreWindowsConsole()
{
    if (g_savedOutputCP != 0)
        SetConsoleOutputCP(g_savedOutputCP);
    if (g_haveOutMode)
        SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), g_savedOutMode);
}

// Ctrl+C·Ctrl+Break 로 강제 종료될 때도 커서·색·콘솔 설정을 되돌린다 (Windows 가 별도 스레드에서 부름)
BOOL WINAPI onConsoleBreak(DWORD)
{
    const char reset[] = "\x1b[0m\x1b[?25h\n";
    DWORD written = 0;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), reset, sizeof(reset) - 1, &written, NULL);
    restoreWindowsConsole();
    return FALSE;                       // 기본 처리(프로그램 종료)는 그대로
}
#else
static termios g_savedTerm;     // 프로그램 시작 전 터미널 설정 (끝날 때 되돌림)
static bool g_rawMode = false;

// Ctrl+C 로 강제 종료돼도 터미널을 원래대로 돌려놓는다
// 시그널 처리 중에는 cout 대신 write 만 안전하다
void onInterrupt(int)
{
    tcsetattr(STDIN_FILENO, TCSANOW, &g_savedTerm);
    const char reset[] = "\x1b[0m\x1b[?25h\n";
    ssize_t written = write(STDOUT_FILENO, reset, sizeof(reset) - 1);
    (void)written;
    _exit(1);
}
#endif

// 콘솔을 게임용으로 설정: 키 즉시 입력, 입력 글자 숨김, 커서 숨김
void initConsole()
{
#ifdef _WIN32
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    g_haveOutMode = GetConsoleMode(out, &g_savedOutMode) != 0;
    if (g_haveOutMode)
        SetConsoleMode(out, g_savedOutMode | 0x0004);  // ENABLE_VIRTUAL_TERMINAL_PROCESSING: ANSI 코드 해석
    // 한글 리터럴이 UTF-8 로 컴파일됐으면(/utf-8) 콘솔도 UTF-8(65001)로, CP949 로 컴파일됐으면 CP949 로 맞춘다
    g_savedOutputCP = GetConsoleOutputCP();
    const char* probe = "가";
    SetConsoleOutputCP((unsigned char)probe[0] == 0xEA ? CP_UTF8 : 949);
    SetConsoleCtrlHandler(onConsoleBreak, TRUE);
#else
    if (isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &g_savedTerm) == 0) {
        termios raw = g_savedTerm;
        raw.c_lflag &= ~(ICANON | ECHO);    // 엔터 없이 한 글자씩, 누른 글자 화면에 안 찍음
        // Ctrl+Z·Ctrl+\ 가 게임을 멈추거나 죽이면 터미널이 게임용 설정 그대로 남으므로 키보드 시그널을 끈다.
        // Ctrl+C 는 readKey 가 글자(3)로 받아 SIGINT 로 바꿔 onInterrupt 를 탄다
        raw.c_lflag &= ~ISIG;
        raw.c_cc[VMIN] = 1;                 // 최소 1글자 올 때까지 대기
        raw.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &raw);
        g_rawMode = true;
        signal(SIGINT, onInterrupt);
        signal(SIGTERM, onInterrupt);       // kill 로 끝낼 때도 되돌림
    }
#endif
    cout << COLOR_BASE << "\x1b[2J\x1b[?25l" << flush;   // 화면 전체를 검은 바탕으로 지우기, 커서 숨기기
}

// 콘솔 설정을 프로그램 시작 전 상태로 되돌린다
void restoreConsole()
{
    cout << COLOR_TERMINAL << "\x1b[?25h" << flush;   // 터미널 원래 색으로, 커서 보이기
#ifdef _WIN32
    restoreWindowsConsole();
#else
    if (g_rawMode) {
        tcsetattr(STDIN_FILENO, TCSANOW, &g_savedTerm);
        g_rawMode = false;
    }
#endif
}

#ifndef _WIN32
// 표준 입력에서 바이트 하나를 읽는다. waitMs 가 0 이상이면 그 시간(밀리초) 안에 안 오면 -1, 입력이 끝나도 -1.
// getchar 는 뒤따르는 바이트를 미리 버퍼에 담아 버려 "더 온 바이트가 있는지"를 poll 로 알 수 없으므로 read 로 직접 읽는다
// 시그널에 끊긴 호출(EINTR, 예: kill -STOP 뒤 다시 이어짐)은 입력이 끝난 것이 아니므로 다시 시도한다
int readByte(int waitMs)
{
    if (waitMs >= 0) {
        pollfd fd{STDIN_FILENO, POLLIN, 0};
        int ready;
        while ((ready = poll(&fd, 1, waitMs)) < 0 && errno == EINTR) {}
        if (ready <= 0)
            return -1;
    }
    unsigned char b = 0;
    ssize_t n;
    while ((n = read(STDIN_FILENO, &b, 1)) < 0 && errno == EINTR) {}
    if (n != 1)
        return -1;
    return b;
}
#endif

// 키 하나를 읽어 소문자 또는 KEY_* 값으로 돌려준다 (ESC 는 27, 못 알아본 키는 0)
int readKey()
{
#ifdef _WIN32
    int c = _getch();
    if (c == 0 || c == 224) {               // 방향키는 (0 또는 224, 코드) 두 번에 나눠 들어옴
        switch (_getch()) {
        case 72: return KEY_UP;
        case 80: return KEY_DOWN;
        case 75: return KEY_LEFT;
        case 77: return KEY_RIGHT;
        }
        return 0;
    }
    // 한글 입력 상태에서 누른 글자는 2바이트(CP949)로 들어온다. 둘째 바이트가 영문자(예: 쟞 = A0 61 → 'a')일 수
    // 있으므로 첫 바이트를 보면 둘째 바이트까지 읽어 버린다
    if (c >= 0x80 && IsDBCSLeadByteEx(GetConsoleCP(), (BYTE)c)) {
        _getch();
        return 0;
    }
#else
    int c = readByte(-1);
    if (c < 0) {                            // 입력이 끝나면(파이프 입력 등) 바로 종료
        restoreConsole();
        exit(0);
    }
    if (c == 3)                             // Ctrl+C (키보드 시그널을 꺼 두어 글자로 들어옴)
        raise(SIGINT);
    if (c == 27) {
        // 방향키는 ESC [ A~D 세 바이트가 한꺼번에 온다. 0.05초 안에 뒤따르는 바이트가 없으면 ESC 키 하나만 누른 것
        int next = readByte(50);
        if (next < 0)
            return 27;
        if (next != '[' && next != 'O')     // Alt+글자 등은 무시
            return 0;
        int code = readByte(50);
        while (code >= 0 && !(code >= 0x40 && code <= 0x7e))   // PageUp(ESC [ 5 ~) 처럼 긴 키는 끝 글자까지 읽어 버린다
            code = readByte(50);
        switch (code) {
        case 'A': return KEY_UP;
        case 'B': return KEY_DOWN;
        case 'C': return KEY_RIGHT;
        case 'D': return KEY_LEFT;
        }
        return 0;
    }
#endif
    return tolower(c);
}

// 쌓여 있는 키 입력을 버린다.
// 이동 키를 누르고 있는 중에 갑자기 뜬 화면(게임 결과·슬롯 교체)이 그 키로 바로 넘어가 버리지 않게 할 때 쓴다
void flushInput()
{
#ifdef _WIN32
    while (_kbhit())
        _getch();
#else
    if (g_rawMode)
        tcflush(STDIN_FILENO, TCIFLUSH);
#endif
}

// 게임 화면이 들어가는 최소 창 크기 (지도 56칸 + 상태창 → 79칸, 지도 20줄 + 메시지 3줄 → 23줄)
const int SCREEN_COLS = 80;
const int SCREEN_ROWS = 24;

// 콘솔 창의 가로·세로 칸 수 (알 수 없으면 0)
void consoleSize(int& cols, int& rows)
{
    cols = 0;
    rows = 0;
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
        cols = info.srWindow.Right - info.srWindow.Left + 1;
        rows = info.srWindow.Bottom - info.srWindow.Top + 1;
    }
#else
    winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0) {
        cols = ws.ws_col;
        rows = ws.ws_row;
    }
#endif
}

// 메뉴 화면: 화면을 지우고 줄들을 출력한 뒤 키 하나를 받아 돌려준다
int showScreen(const vector<string>& lines, int (*input)())
{
    string screen = string(COLOR_BASE) + "\x1b[2J\x1b[H";
    for (const string& line : lines)
        screen += line + "\n";
    cout << screen << flush;
    int key = input();
    cout << COLOR_BASE << "\x1b[2J" << flush;   // 다음 화면을 그리기 전에 메뉴 글자 지우기
    return key;
}

// =====================================================================
//  2. 기본 타입
// =====================================================================

const int MAP_W = 56;       // 지도 가로 칸 수
const int MAP_H = 20;       // 지도 세로 칸 수
const int LOG_LINES = 3;    // 화면 아래 메시지 줄 수
const int LAST_DEPTH = 5;   // 보스가 있는 마지막 층 (B5)
const int BASE_SIGHT = 6;   // 기본 시야 반경

// 지도 위 좌표. 연산자 오버로딩으로 좌표 비교·이동을 짧게 쓴다
struct Pos {
    int x;
    int y;

    bool operator==(const Pos& other) const { return x == other.x && y == other.y; }
    bool operator!=(const Pos& other) const { return !(*this == other); }
    Pos operator+(const Pos& other) const { return Pos{x + other.x, y + other.y}; }
};

// 상하좌우 네 방향
const Pos DIRS[4] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};

// 지도 칸 종류
enum class Tile { Wall, Floor, Stairs };

// 몬스터에게서 흡수할 수 있는 능력 (None = 흡수할 능력 없음)
enum class AbilityType { None, NightVision, Regen, Agility, Throw, Strength };

// 흡수한 능력 한 칸: 종류와 단계(1 또는 2)
struct Ability {
    AbilityType type;
    int level;
};

const int MAX_ABILITY_LEVEL = 2;
const int ESSENCE_DROP_PERCENT = 35;    // 몬스터가 정수를 떨어뜨릴 확률
const int THROW_RANGE = 5;              // 투척 사거리
const int STALKER_WARNING = 30;         // 추적자 등장 몇 턴 전에 경고할지
const int STALKER_MIN_DIST = 10;        // 추적자는 플레이어에게서 적어도 이만큼(걸음) 떨어져 나타남

string abilityName(AbilityType type)
{
    switch (type) {
    case AbilityType::NightVision: return "야간 시야";
    case AbilityType::Regen:       return "재생";
    case AbilityType::Agility:     return "민첩";
    case AbilityType::Throw:       return "투척";
    case AbilityType::Strength:    return "괴력";
    case AbilityType::None:        break;
    }
    return "-";
}

// 게임 한 판의 결과 (기록 파일에 저장)
struct GameResult {
    bool cleared;       // 보스 처치
    bool quit;          // 중간에 그만둠 (기록 안 함)
    int depth;
    int turn;
    int gold;
    int level;
    unsigned seed;
};

// 도움말 화면 (시작 메뉴와 게임 중 ? 키에서 함께 사용).
// 80×24 창에 들어가도록 한 줄은 79칸(한글 2칸) 안, 전체 23줄 안으로 쓴다
vector<string> helpLines()
{
    return {
        "== 도움말 ==",
        "",
        " 목표: B1~B4 를 지나 B5 의 그림자 군주(B)를 쓰러뜨리세요.",
        "",
        " [조작] WASD/방향키 이동, 몬스터 쪽으로 이동하면 공격",
        "        > 계단 내려가기  I 가방  F 투척  . 대기  ? 도움말  Q 그만두기",
        "        한글 입력 상태에서는 글자 키가 듣지 않습니다. 영문으로 바꿔 주세요.",
        " [기호] @ 나  # 벽  > 계단  $ 금화  ! 포션  ? 두루마리  ) 무기  [ 방어구",
        "        * 정수  b 박쥐  s 슬라임  g 고블린  a 해골 궁수  O 오우거",
        "        W 추적자  B 그림자 군주",
        " [정수] 몬스터를 처치하면 35% 확률로 정수(*)가 떨어집니다.",
        "        (쓰러진 칸에 아이템이 있으면 안 떨어짐) 밟으면 그 능력을 흡수합니다.",
        "        박쥐=야간 시야  슬라임=재생  고블린=민첩  해골 궁수=투척  오우거=괴력",
        "        같은 능력을 또 흡수하면 2단계로 강화됩니다.",
        "        슬롯은 3칸이고, 꽉 차면 교체할 칸을 고릅니다.",
        " [추적자] 한 층에 오래 머물면(B1 230턴, 층마다 10턴씩 짧아짐, B5 는 없음)",
        "        쓰러뜨릴 수 없는 추적자(W)가 나타납니다. 계단으로 내려가야 벗어납니다.",
        " [상점] 계단을 내려갈 때마다 들릅니다.",
        "        포션·훈련·정수 주머니(슬롯 4칸)를 팝니다.",
        "",
        " 아무 키나 누르면 돌아갑니다.",
    };
}

// 바닥에 놓이는 아이템 종류
enum class ItemType { Gold, Potion, TeleportScroll, MapScroll, Weapon, Armor, Essence };

// 바닥의 아이템. value 는 금화면 개수, 무기·방어구면 등급(공격·방어 보너스).
// ability 는 정수일 때만 쓴다 (흡수할 능력)
struct Item {
    ItemType type;
    Pos pos;
    int value;
    AbilityType ability;
};

const int BAG_SIZE = 8;         // 가방에 넣을 수 있는 포션·두루마리 수
const int POTION_HEAL = 15;     // 포션 회복량
const int MAX_GRADE = 6;        // 장비 최고 등급

// 등급별 장비 이름 (0 = 장비 없음)
const char* const WEAPON_NAMES[MAX_GRADE + 1] = {"맨주먹", "단검", "숏소드", "롱소드", "전투 도끼", "룬 검", "흑철 대검"};
const char* const ARMOR_NAMES[MAX_GRADE + 1] = {"누더기", "가죽 갑옷", "사슬 갑옷", "비늘 갑옷", "판금 갑옷", "룬 갑옷", "흑철 갑옷"};

// 가방에 들어가는 아이템 이름
string bagItemName(ItemType type)
{
    switch (type) {
    case ItemType::Potion:         return "회복 포션";
    case ItemType::TeleportScroll: return "순간이동 두루마리";
    case ItemType::MapScroll:      return "지도 두루마리";
    default:                       return "?";
    }
}

// 방: 왼쪽 위 (x, y) 부터 가로 w 칸, 세로 h 칸의 바닥
struct Room {
    int x;
    int y;
    int w;
    int h;

    Pos center() const { return Pos{x + w / 2, y + h / 2}; }

    // 두 방이 겹치거나 사이에 벽 한 칸 없이 맞닿으면 true
    bool intersects(const Room& other) const
    {
        return x <= other.x + other.w && x + w >= other.x &&
               y <= other.y + other.h && y + h >= other.y;
    }
};

// 칸마다 어떤 지점까지의 최단 걸음 수 (갈 수 없으면 -1)
typedef vector<vector<int>> DistMap;

// lo 이상 hi 이하 정수 난수.
// mt19937 은 어느 컴파일러에서나 같은 수열을 내므로 같은 시드·같은 키 입력이면 Mac·Windows 에서 같은 게임이 된다.
// (uniform_int_distribution 은 표준 라이브러리 구현마다 결과가 달라 쓰지 않음)
int randInt(mt19937& rng, int lo, int hi)
{
    return lo + (int)(rng() % (unsigned)(hi - lo + 1));
}

// =====================================================================
//  3. 던전 (지도)
// =====================================================================

class Dungeon {
public:
    Dungeon()
    {
        fillWalls();
        clearVision();
    }

    // 무작위 던전 생성
    // 1) 무작위 크기·위치의 방을 놓아 보고, 기존 방과 겹치면 버린다 (최대 ROOM_ATTEMPTS 번 시도)
    // 2) 새 방은 바로 앞에 놓은 방과 L자 통로로 잇는다 → 방 0-1-2-... 이 사슬로 이어져 모든 방이 연결된다
    // 방이 MIN_ROOMS 개보다 적게 놓이면 처음부터 다시 만든다
    void generate(mt19937& rng)
    {
        do {
            fillWalls();
            clearVision();
            rooms.clear();
            for (int attempt = 0; attempt < ROOM_ATTEMPTS && (int)rooms.size() < MAX_ROOMS; attempt++) {
                Room room;
                room.w = randInt(rng, 5, 12);
                room.h = randInt(rng, 3, 6);
                room.x = randInt(rng, 1, MAP_W - room.w - 1);     // 바깥 테두리 한 칸은 항상 벽
                room.y = randInt(rng, 1, MAP_H - room.h - 1);

                bool overlap = false;
                for (const Room& other : rooms) {
                    if (room.intersects(other)) {
                        overlap = true;
                        break;
                    }
                }
                if (overlap)
                    continue;

                carveRoom(room);
                if (!rooms.empty())
                    carveCorridor(rng, rooms.back().center(), room.center());
                rooms.push_back(room);
            }
        } while ((int)rooms.size() < MIN_ROOMS);
    }

    // BFS(너비 우선 탐색)로 from 에서 걸어서 갈 수 있는 모든 칸까지의 최단 걸음 수를 구한다.
    // 큐에서 꺼낸 칸의 상하좌우 중 처음 닿는 칸에 (현재 거리 + 1) 을 적는다.
    // 가까운 칸부터 차례로 꺼내므로 처음 적힌 값이 곧 최단 거리다
    DistMap distanceMap(Pos from) const
    {
        DistMap dist(MAP_H, vector<int>(MAP_W, -1));
        queue<Pos> q;
        dist[from.y][from.x] = 0;
        q.push(from);
        while (!q.empty()) {
            Pos cur = q.front();
            q.pop();
            for (const Pos& d : DIRS) {
                Pos next = cur + d;
                if (!isWalkable(next) || dist[next.y][next.x] != -1)
                    continue;
                dist[next.y][next.x] = dist[cur.y][cur.x] + 1;
                q.push(next);
            }
        }
        return dist;
    }

    // from 에서 걸어서 가장 먼 방의 번호 (계단·보스 위치를 정할 때 사용)
    int farthestRoom(Pos from) const
    {
        DistMap dist = distanceMap(from);
        int best = 0;
        for (int i = 1; i < (int)rooms.size(); i++) {
            Pos c = rooms[i].center();
            Pos bestCenter = rooms[best].center();
            if (dist[c.y][c.x] > dist[bestCenter.y][bestCenter.x])
                best = i;
        }
        return best;
    }

    // 시야 계산: from 에서 반경 radius 안의 칸마다 시선(직선)이 벽에 막히지 않는지 검사한다.
    // 보이는 칸은 visible, 한 번이라도 본 칸은 seen 에 기록한다 (seen 은 회색 기억으로 그림)
    void updateFov(Pos from, int radius)
    {
        for (int y = 0; y < MAP_H; y++)
            for (int x = 0; x < MAP_W; x++)
                visible[y][x] = false;
        for (int y = from.y - radius; y <= from.y + radius; y++) {
            for (int x = from.x - radius; x <= from.x + radius; x++) {
                Pos p{x, y};
                int dx = x - from.x;
                int dy = y - from.y;
                if (!inBounds(p) || dx * dx + dy * dy > radius * radius)  // 원 밖은 제외
                    continue;
                if (hasLineOfSight(from, p)) {
                    visible[y][x] = true;
                    seen[y][x] = true;
                }
            }
        }
    }

    // a 에서 b 까지 Bresenham 직선 알고리즘으로 격자 칸을 차례로 밟아 가며,
    // 중간(a·b 제외)에 벽이 있으면 시선이 막힌 것으로 본다.
    // err 는 이상적인 직선과 현재 칸의 어긋남을 정수로 누적한 값으로, 이 값에 따라 x 또는 y(또는 둘 다)로 한 칸 나아간다
    bool hasLineOfSight(Pos a, Pos b) const
    {
        int dx = abs(b.x - a.x);
        int dy = -abs(b.y - a.y);
        int sx = (a.x < b.x) ? 1 : -1;
        int sy = (a.y < b.y) ? 1 : -1;
        int err = dx + dy;
        Pos cur = a;
        while (cur != b) {
            if (cur != a && at(cur) == Tile::Wall)
                return false;
            int e2 = 2 * err;
            if (e2 >= dy) {
                err += dy;
                cur.x += sx;
            }
            if (e2 <= dx) {
                err += dx;
                cur.y += sy;
            }
        }
        return true;
    }

    // 지도 두루마리: 바닥과 바닥에 붙은 벽을 모두 본 칸으로 만든다
    void revealAll()
    {
        for (int y = 0; y < MAP_H; y++) {
            for (int x = 0; x < MAP_W; x++) {
                if (tiles[y][x] != Tile::Wall) {
                    for (int ny = max(0, y - 1); ny <= min(MAP_H - 1, y + 1); ny++)
                        for (int nx = max(0, x - 1); nx <= min(MAP_W - 1, x + 1); nx++)
                            seen[ny][nx] = true;
                }
            }
        }
    }

    bool isVisible(Pos p) const { return visible[p.y][p.x]; }
    bool isSeen(Pos p) const { return seen[p.y][p.x]; }

    bool inBounds(Pos p) const { return p.x >= 0 && p.x < MAP_W && p.y >= 0 && p.y < MAP_H; }

    Tile at(Pos p) const { return tiles[p.y][p.x]; }

    void setTile(Pos p, Tile t) { tiles[p.y][p.x] = t; }

    // 걸어 들어갈 수 있는 칸인가 (지도 밖·벽은 불가)
    bool isWalkable(Pos p) const { return inBounds(p) && at(p) != Tile::Wall; }

    const vector<Room>& getRooms() const { return rooms; }

private:
    static const int MIN_ROOMS = 5;
    static const int MAX_ROOMS = 9;
    static const int ROOM_ATTEMPTS = 100;

    Tile tiles[MAP_H][MAP_W];
    bool seen[MAP_H][MAP_W];        // 한 번이라도 본 칸
    bool visible[MAP_H][MAP_W];     // 지금 보이는 칸
    vector<Room> rooms;

    void fillWalls()
    {
        for (int y = 0; y < MAP_H; y++)
            for (int x = 0; x < MAP_W; x++)
                tiles[y][x] = Tile::Wall;
    }

    void clearVision()
    {
        for (int y = 0; y < MAP_H; y++) {
            for (int x = 0; x < MAP_W; x++) {
                seen[y][x] = false;
                visible[y][x] = false;
            }
        }
    }

    void carveRoom(const Room& room)
    {
        for (int y = room.y; y < room.y + room.h; y++)
            for (int x = room.x; x < room.x + room.w; x++)
                tiles[y][x] = Tile::Floor;
    }

    // a 에서 b 까지 L자 통로. 가로 먼저 갈지 세로 먼저 갈지는 무작위
    void carveCorridor(mt19937& rng, Pos a, Pos b)
    {
        if (randInt(rng, 0, 1) == 0) {
            carveHorizontal(a.x, b.x, a.y);
            carveVertical(a.y, b.y, b.x);
        } else {
            carveVertical(a.y, b.y, a.x);
            carveHorizontal(a.x, b.x, b.y);
        }
    }

    void carveHorizontal(int x1, int x2, int y)
    {
        for (int x = min(x1, x2); x <= max(x1, x2); x++)
            tiles[y][x] = Tile::Floor;
    }

    void carveVertical(int y1, int y2, int x)
    {
        for (int y = min(y1, y2); y <= max(y1, y2); y++)
            tiles[y][x] = Tile::Floor;
    }
};

// =====================================================================
//  4. 캐릭터 (상속 구조)
//     Entity ─┬─ Player
//             └─ Monster (추상 클래스) ─┬─ Bat · Slime · Goblin · Archer · Ogre
//                                       ├─ Stalker    (무적, takeDamage 재정의)
//                                       └─ ShadowLord (B5 보스)
// =====================================================================

class Game;     // Monster::act 가 Game 을 쓰므로 미리 이름만 선언

// 플레이어와 몬스터의 공통 부분: 위치·체력·공격·방어
class Entity {
public:
    Pos pos{0, 0};

    Entity(const string& entityName, char entitySymbol, const char* entityColor, int hpValue, int attackValue,
           int defenseValue)
        : name(entityName), symbol(entitySymbol), color(entityColor), hp(hpValue), maxHp(hpValue),
          attack(attackValue), defense(defenseValue)
    {
    }

    // 자식 클래스 객체를 부모 포인터로 지울 때 자식 소멸자도 불리도록 virtual
    virtual ~Entity() {}

    const string& getName() const { return name; }
    char getSymbol() const { return symbol; }
    const char* getColor() const { return color; }
    int getHp() const { return hp; }
    int getMaxHp() const { return maxHp; }
    bool isDead() const { return hp <= 0; }

    // 공격력·방어력·회피율은 자식 클래스가 장비·능력에 따라 다르게 계산할 수 있게 virtual
    virtual int getAttack() const { return attack; }
    virtual int getDefense() const { return defense; }
    virtual int dodgeChance() const { return 0; }       // 퍼센트

    // 피해를 받고, 실제로 들어간 피해량을 돌려준다 (무적인 몬스터는 재정의해서 0)
    virtual int takeDamage(int amount)
    {
        hp = max(0, hp - amount);
        return amount;
    }

    void heal(int amount) { hp = min(maxHp, hp + amount); }

protected:
    string name;
    char symbol;
    const char* color;
    int hp;
    int maxHp;
    int attack;
    int defense;
};

// 플레이어: 레벨·경험치·금화·장비·상점 훈련·가방
class Player : public Entity {
public:
    int level = 1;
    int exp = 0;
    int gold = 0;
    int weaponGrade = 0;        // 무기 등급 = 공격 보너스
    int armorGrade = 0;         // 방어구 등급 = 방어 보너스
    int trainedAttack = 0;      // 상점 무기 훈련 횟수 = 공격 보너스
    int trainedDefense = 0;     // 상점 방어 훈련 횟수 = 방어 보너스
    int slotCount = 3;          // 능력 슬롯 수 (상점 정수 주머니로 4칸)
    vector<ItemType> bag;       // 포션·두루마리
    vector<Ability> abilities;  // 흡수한 능력 (최대 slotCount 개)
    int throwCooldown = 0;      // 다시 던질 수 있을 때까지 남은 턴

    // 정수를 흡수한 결과
    enum class AbsorbResult { Learned, Upgraded, AlreadyMax, SlotsFull };

    Player() : Entity("당신", '@', COLOR_CYAN, 20, 3, 1) {}

    // 기본 능력치에 장비·훈련·능력 보너스를 더한다 (Entity 의 virtual 함수 재정의)
    int getAttack() const override
    {
        int strength[] = {0, 3, 5};             // 괴력 단계별 공격 보너스
        return attack + weaponGrade + trainedAttack + strength[abilityLevel(AbilityType::Strength)];
    }
    int getDefense() const override { return defense + armorGrade + trainedDefense; }
    int dodgeChance() const override
    {
        int agility[] = {0, 20, 35};            // 민첩 단계별 회피율(%)
        return agility[abilityLevel(AbilityType::Agility)];
    }
    int sightRadius() const { return BASE_SIGHT + 2 * abilityLevel(AbilityType::NightVision); }
    int regenInterval() const                   // 몇 턴마다 HP +1 (0 = 재생 없음)
    {
        int interval[] = {0, 8, 5};
        return interval[abilityLevel(AbilityType::Regen)];
    }
    int throwCooldownMax() const                // 투척 후 다시 던질 때까지 턴
    {
        int cooldown[] = {0, 4, 2};
        return cooldown[abilityLevel(AbilityType::Throw)];
    }

    // 그 능력의 단계 (없으면 0)
    int abilityLevel(AbilityType type) const
    {
        for (const Ability& a : abilities)
            if (a.type == type)
                return a.level;
        return 0;
    }

    // 정수 흡수: 이미 있으면 2단계로 강화, 없으면 빈 슬롯에 1단계로. 슬롯이 꽉 차면 SlotsFull
    AbsorbResult absorb(AbilityType type)
    {
        for (Ability& a : abilities) {
            if (a.type == type) {
                if (a.level >= MAX_ABILITY_LEVEL)
                    return AbsorbResult::AlreadyMax;
                a.level++;
                return AbsorbResult::Upgraded;
            }
        }
        if ((int)abilities.size() >= slotCount)
            return AbsorbResult::SlotsFull;
        abilities.push_back(Ability{type, 1});
        return AbsorbResult::Learned;
    }

    // slot 번째 능력을 새 능력(1단계)으로 바꾼다
    void replaceAbility(int slot, AbilityType type) { abilities[slot] = Ability{type, 1}; }

    // 다음 레벨까지 필요한 경험치
    int expToNext() const { return level * 10; }

    // 경험치를 얻고, 오른 레벨 수를 돌려준다.
    // 레벨이 오를 때마다 최대 HP +5 (전부 회복), 공격 +1, 짝수 레벨이면 방어 +1
    int gainExp(int amount)
    {
        exp += amount;
        int levelsGained = 0;
        while (exp >= expToNext()) {
            exp -= expToNext();
            level++;
            maxHp += 5;
            hp = maxHp;
            attack += 1;
            if (level % 2 == 0)
                defense += 1;
            levelsGained++;
        }
        return levelsGained;
    }
};

// 몬스터 공통 부분. 행동(act)은 종류마다 다르므로 순수 가상 함수로 두고 자식 클래스가 구현한다
class Monster : public Entity {
public:
    bool awake = false;     // 플레이어를 발견했는가 (발견 전에는 제자리에서 잠듦)

    Monster(const string& monsterName, char monsterSymbol, int hpValue, int attackValue, int defenseValue,
            int expValue, AbilityType abilityType)
        : Entity(monsterName, monsterSymbol, COLOR_RED, hpValue, attackValue, defenseValue),
          expReward(expValue), ability(abilityType)
    {
    }

    int getExpReward() const { return expReward; }
    AbilityType getAbility() const { return ability; }

    // 깊은 층에 나오는 몬스터 강화: 한 층 내려갈 때마다 HP +25%, 공격 +1 (B1 은 그대로).
    // 플레이어 방어력이 장비·훈련으로 빨리 오르므로 몬스터 공격도 함께 올려 전투 긴장을 유지한다
    void scaleToDepth(int depth)
    {
        hp += hp * (depth - 1) / 4;
        maxHp = hp;
        attack += depth - 1;
    }

    // 한 턴 동안의 행동
    virtual void act(Game& game) = 0;

protected:
    int turnCount = 0;      // 깨어난 뒤 행동한 횟수 (느린 몬스터가 2턴에 한 번 움직일 때 사용)
    int expReward;
    AbilityType ability;
};

// 박쥐: 절반은 무작위로 날고 절반은 추적
class Bat : public Monster {
public:
    Bat() : Monster("박쥐", 'b', 4, 2, 0, 2, AbilityType::NightVision) {}
    void act(Game& game) override;
};

// 슬라임: 느려서 2턴에 한 번 움직임
class Slime : public Monster {
public:
    Slime() : Monster("슬라임", 's', 8, 2, 1, 3, AbilityType::Regen) {}
    void act(Game& game) override;
};

// 고블린: 추적하다가 HP 가 30% 이하로 떨어지면 도망
class Goblin : public Monster {
public:
    Goblin() : Monster("고블린", 'g', 10, 4, 1, 5, AbilityType::Agility) {}
    void act(Game& game) override;
};

// 해골 궁수: 같은 가로·세로줄 5칸 안에 들어오면 화살을 쏨
class Archer : public Monster {
public:
    Archer() : Monster("해골 궁수", 'a', 8, 3, 0, 6, AbilityType::Throw) {}
    void act(Game& game) override;
};

// 오우거: 느리지만(2턴에 한 번) 강함
class Ogre : public Monster {
public:
    Ogre() : Monster("오우거", 'O', 25, 7, 2, 12, AbilityType::Strength) {}
    void act(Game& game) override;
};

// 추적자: 한 층에 너무 오래 머물면 나타난다. 쓰러뜨릴 수 없고, 다른 몬스터는 밀치고 지나오며, 닿으면 최대 HP 의 절반 피해
class Stalker : public Monster {
public:
    Stalker() : Monster("추적자", 'W', 999, 0, 0, 0, AbilityType::None)
    {
        awake = true;
        color = COLOR_ALERT;
    }
    int takeDamage(int) override { return 0; }      // 무적: 피해를 받지 않는다
    void act(Game& game) override;
};

// 그림자 군주 (B5 보스): 4턴마다 박쥐 2마리 소환, HP 가 절반 이하가 되면 분노해 한 턴에 두 번 행동
class ShadowLord : public Monster {
public:
    ShadowLord() : Monster("그림자 군주", 'B', 80, 12, 3, 50, AbilityType::None) { color = COLOR_BOSS; }
    void act(Game& game) override;

private:
    bool enraged = false;
};

// =====================================================================
//  5. 게임 진행
// =====================================================================

class Game {
public:
    // 같은 seed 면 같은 난수 수열 → 같은 첫 층. 다음 층은 싸움·이동과 같은 난수를 쓰므로 같은 키를 눌렀을 때만 같다.
    // keyInput 은 키를 읽는 함수(함수 포인터). 보통은 readKey, 자동 검사 때는 다른 함수로 바꿔 끼운다
    explicit Game(unsigned gameSeed, int (*keyInput)() = readKey)
        : rng(gameSeed), seed(gameSeed), input(keyInput)
    {
        newFloor();
        log("ROGU 에 오신 것을 환영합니다. 계단(>)을 찾아 내려가세요.");
    }

    // 게임 루프: 시야 계산 → 화면 → 키 입력 → 플레이어 행동 → (턴을 썼으면) 턴 마무리.
    // 끝나면 결과(클리어·사망·포기와 기록)를 돌려준다
    GameResult run()
    {
        while (running) {
            dungeon.updateFov(player.pos, player.sightRadius());
            render();
            if (handlePlayerTurn(input()))
                endTurn();
        }
        GameResult result{cleared, quit, depth, turn, player.gold, player.level, seed};
        if (!quit)
            showEnding();
        return result;
    }

    // ----- 아래는 몬스터의 act() 가 쓰는 함수들 -----

    Player& getPlayer() { return player; }

    // 보스의 소환: 보스 옆 빈칸에 깨어 있는 박쥐를 count 마리까지 (살아 있는 박쥐가 6마리 이상이면 안 함).
    // 몬스터 목록을 도는 중이므로 바로 넣지 않고 summoned 에 모았다가 몬스터 차례가 끝난 뒤 합친다
    void summonBats(const Monster& boss, int count)
    {
        int bats = 0;
        for (const unique_ptr<Monster>& m : monsters)
            if (!m->isDead() && dynamic_cast<const Bat*>(m.get()) != nullptr)
                bats++;
        int made = 0;
        for (const Pos& d : DIRS) {
            Pos p = boss.pos + d;
            if (made >= count || bats + made >= 6)
                break;
            if (!isFree(p) || summonedAt(p))
                continue;
            unique_ptr<Monster> bat(new Bat());
            bat->scaleToDepth(depth);
            bat->pos = p;
            bat->awake = true;
            summoned.push_back(std::move(bat));
            made++;
        }
        if (made > 0)
            log("그림자 군주가 박쥐 " + to_string(made) + " 마리를 불러냈다!");
    }

    // 메시지 한 줄 추가. LOG_LINES 개를 넘으면 가장 오래된 것부터 버린다
    void log(const string& msg)
    {
        messages.push_back(msg);
        while ((int)messages.size() > LOG_LINES)
            messages.pop_front();
    }

    int randomInt(int lo, int hi) { return randInt(rng, lo, hi); }

    // 상하좌우로 플레이어와 붙어 있는가
    bool isNextToPlayer(const Monster& m) const
    {
        return abs(m.pos.x - player.pos.x) + abs(m.pos.y - player.pos.y) == 1;
    }

    // 추적: 붙어 있으면 공격, 아니면 플레이어까지 거리가 줄어드는 칸으로 한 걸음
    void chase(Monster& m)
    {
        if (isNextToPlayer(m))
            attack(m, player);
        else
            stepByDistance(m, true);
    }

    // 도망: 거리가 늘어나는 칸으로 한 걸음. 막다른 곳이라 못 가면 붙어 있을 때만 반격
    void flee(Monster& m)
    {
        if (!stepByDistance(m, false) && isNextToPlayer(m))
            attack(m, player);
    }

    // 무작위로 한 칸 (막혀 있으면 제자리)
    void wander(Monster& m)
    {
        Pos next = m.pos + DIRS[randomInt(0, 3)];
        if (isFree(next))
            m.pos = next;
    }

    // 원거리 공격 가능: 같은 가로줄 또는 세로줄, range 칸 이내, 사이에 벽 없음
    bool canShoot(const Monster& m, int range) const
    {
        bool aligned = m.pos.x == player.pos.x || m.pos.y == player.pos.y;
        int dist = abs(m.pos.x - player.pos.x) + abs(m.pos.y - player.pos.y);
        return aligned && dist <= range && dungeon.hasLineOfSight(m.pos, player.pos);
    }

    void monsterAttack(Monster& m) { attack(m, player); }

    // 추적자 전용 한 걸음: 거리가 줄어드는 칸으로 가되, 그 칸에 다른 몬스터가 있으면 자리를 맞바꿔 밀고 지나간다.
    // 통로에 잠든 몬스터가 있어도 막히지 않게 하려는 것 (플레이어 칸으로는 들어가지 않는다)
    void pushThrough(Monster& m)
    {
        Pos best = m.pos;
        int bestDist = playerDist[m.pos.y][m.pos.x];
        int start = randomInt(0, 3);
        for (int i = 0; i < 4; i++) {
            Pos next = m.pos + DIRS[(start + i) % 4];
            if (!dungeon.isWalkable(next) || next == player.pos || summonedAt(next))
                continue;
            int d = playerDist[next.y][next.x];
            if (d >= 0 && d < bestDist) {
                best = next;
                bestDist = d;
            }
        }
        if (best == m.pos)
            return;
        Monster* other = monsterAt(best);
        if (other != nullptr)
            other->pos = m.pos;
        m.pos = best;
    }

    // 추적자의 일격: 방어·회피를 무시하고 최대 HP 의 절반
    void stalkerStrike()
    {
        int damage = player.getMaxHp() / 2;
        player.takeDamage(damage);
        log("추적자의 일격! " + to_string(damage) + " 피해.");
    }

private:
    mt19937 rng;                // 게임 전체가 함께 쓰는 난수 생성기
    unsigned seed;
    int (*input)();             // 키 입력 함수
    Dungeon dungeon;
    Player player;
    vector<unique_ptr<Monster>> monsters;   // 종류가 달라도 Monster 포인터로 함께 보관 (다형성)
    vector<Item> items;         // 이번 층 바닥의 아이템
    DistMap playerDist;         // 이번 턴 플레이어까지의 거리 지도 (몬스터 이동용)
    deque<string> messages;     // 최근 메시지 (앞이 오래된 것)
    int depth = 0;              // 현재 층 (1 = B1)
    int turn = 0;               // 게임 전체 턴
    int floorTurn = 0;          // 이번 층에 머문 턴 (층 체류 제한)
    bool running = true;
    bool cleared = false;       // 보스를 쓰러뜨렸는가
    bool quit = false;          // Q 로 그만뒀는가
    vector<unique_ptr<Monster>> summoned;   // 이번 몬스터 차례에 소환돼 아직 목록에 안 넣은 몬스터

    bool summonedAt(Pos p) const
    {
        for (const unique_ptr<Monster>& m : summoned)
            if (m->pos == p)
                return true;
        return false;
    }

    // 다음 층을 만든다: 던전 생성 → 첫 방에 플레이어 → 가장 먼 방에 계단 (마지막 층은 계단 없음) → 몬스터
    void newFloor()
    {
        depth++;
        floorTurn = 0;
        monsters.clear();
        items.clear();
        dungeon.generate(rng);
        player.pos = dungeon.getRooms()[0].center();
        Pos farthest = dungeon.getRooms()[dungeon.farthestRoom(player.pos)].center();
        if (depth < LAST_DEPTH) {
            dungeon.setTile(farthest, Tile::Stairs);
        } else {                                    // 마지막 층: 계단 대신 가장 먼 방에 보스
            unique_ptr<Monster> boss(new ShadowLord());
            boss->pos = farthest;
            monsters.push_back(std::move(boss));
        }
        spawnMonsters();
        spawnItems();
    }

    // 층마다: 금화 4무더기(무더기당 층×3 ~ 층×7), 포션 2개, 두루마리 1개, 장비 1개(층 ~ 층+1 등급)
    void spawnItems()
    {
        for (int i = 0; i < 4; i++)
            placeItem(ItemType::Gold, randomInt(depth * 3, depth * 7));
        for (int i = 0; i < 2; i++)
            placeItem(ItemType::Potion, 0);
        placeItem(randomInt(0, 1) == 0 ? ItemType::TeleportScroll : ItemType::MapScroll, 0);
        // C++ 은 함수 인자를 어느 쪽부터 계산할지 정하지 않아 컴파일러마다 다를 수 있다.
        // 인자 두 곳에서 난수를 뽑으면 같은 시드라도 컴파일러에 따라 장비가 달라질 수 있으므로 한 줄씩 순서를 정해 뽑는다
        ItemType gear = randomInt(0, 1) == 0 ? ItemType::Weapon : ItemType::Armor;
        int grade = min(MAX_GRADE, depth + randomInt(0, 1));
        placeItem(gear, grade);
    }

    void placeItem(ItemType type, int value)
    {
        Pos p = randomFreeFloor();
        if (p.x >= 0)
            items.push_back(Item{type, p, value, AbilityType::None});
    }

    // p 에 있는 아이템의 번호 (없으면 -1)
    int itemAt(Pos p) const
    {
        for (int i = 0; i < (int)items.size(); i++)
            if (items[i].pos == p)
                return i;
        return -1;
    }

    // 층마다 (5 + 층 × 2) 마리, 보스 층은 6마리
    void spawnMonsters()
    {
        int count = (depth < LAST_DEPTH) ? 5 + depth * 2 : 6;
        for (int i = 0; i < count; i++) {
            Pos p = randomFreeFloor();
            if (p.x < 0)
                break;
            unique_ptr<Monster> m = makeRandomMonster();
            m->scaleToDepth(depth);
            m->pos = p;
            monsters.push_back(std::move(m));
        }
    }

    // 층이 깊을수록 강한 종류가 섞인다: B1 박쥐·슬라임, B2 +고블린, B3 +해골 궁수, B4~ +오우거
    unique_ptr<Monster> makeRandomMonster()
    {
        int kinds = min(depth + 1, 5);
        switch (randomInt(0, kinds - 1)) {
        case 0: return unique_ptr<Monster>(new Bat());
        case 1: return unique_ptr<Monster>(new Slime());
        case 2: return unique_ptr<Monster>(new Goblin());
        case 3: return unique_ptr<Monster>(new Archer());
        default: return unique_ptr<Monster>(new Ogre());
        }
    }

    // 몬스터·아이템을 놓을 빈 바닥 하나를 무작위로 고른다.
    // 시작 방 주변·계단·아이템 칸은 피한다. 후보 칸을 모두 모은 뒤 하나를 뽑으므로 무한 반복이 없다. 후보가 없으면 (-1, -1)
    Pos randomFreeFloor()
    {
        const Room& start = dungeon.getRooms()[0];
        vector<Pos> candidates;
        for (int y = 0; y < MAP_H; y++) {
            for (int x = 0; x < MAP_W; x++) {
                Pos p{x, y};
                if (dungeon.at(p) != Tile::Floor || !isFree(p) || itemAt(p) >= 0)
                    continue;
                bool nearStart = x >= start.x - 1 && x <= start.x + start.w && y >= start.y - 1 &&
                                 y <= start.y + start.h;
                if (!nearStart)
                    candidates.push_back(p);
            }
        }
        if (candidates.empty())
            return Pos{-1, -1};
        return candidates[randomInt(0, (int)candidates.size() - 1)];
    }

    // p 에 살아 있는 몬스터가 있으면 그 포인터, 없으면 nullptr
    Monster* monsterAt(Pos p) const
    {
        for (const unique_ptr<Monster>& m : monsters)
            if (!m->isDead() && m->pos == p)
                return m.get();
        return nullptr;
    }

    // 걸어 들어갈 수 있고 플레이어·몬스터가 없는 칸
    bool isFree(Pos p) const
    {
        return dungeon.isWalkable(p) && p != player.pos && monsterAt(p) == nullptr && !summonedAt(p);
    }

    // 키 하나를 처리한다. 턴을 소모하는 행동이면 true
    bool handlePlayerTurn(int key)
    {
        switch (key) {
        case 'w': case KEY_UP:    return tryMove(Pos{0, -1});
        case 's': case KEY_DOWN:  return tryMove(Pos{0, 1});
        case 'a': case KEY_LEFT:  return tryMove(Pos{-1, 0});
        case 'd': case KEY_RIGHT: return tryMove(Pos{1, 0});
        case '.': case ' ':
            log("잠시 숨을 고른다.");
            return true;
        case '>':
            return descend();
        case 'i':
            return openBag();
        case 'f':
            return throwAttack();
        case '?': case 'h':
            showMenu(helpLines());
            return false;
        case 'q':
            log("정말 그만둘까요? Y = 그만두기, 다른 키 = 계속");
            render();
            if (input() == 'y') {
                quit = true;
                running = false;
            } else {
                log("계속한다.");
            }
            return false;
        }
        return false;
    }

    // 게임이 끝났을 때 결과 화면 (클리어 또는 사망)
    void showEnding()
    {
        render();
        vector<string> lines;
        if (cleared) {
            lines = {"== 클리어! ==", "", " 그림자 군주가 쓰러지고 던전에 빛이 들어왔다."};
        } else {
            lines = {"== 게임 오버 ==", "", " B" + to_string(depth) + " 층에서 쓰러졌다..."};
        }
        lines.push_back("");
        lines.push_back(" 레벨 " + to_string(player.level) + "   턴 " + to_string(turn) + "   금화 " +
                        to_string(player.gold) + "   시드 " + to_string(seed));
        lines.push_back(" 능력: " + abilitySummary());
        lines.push_back("");
        lines.push_back(" 엔터를 누르면 기록을 저장하고 넘어갑니다.");
        // 이동 키를 누르던 중에 끝나도 결과 화면이 바로 닫히지 않게, 쌓인 키를 버리고 엔터만 받는다
        flushInput();
        int key = 0;
        while (key != '\n' && key != '\r')
            key = showMenu(lines);
    }

    string abilitySummary() const
    {
        if (player.abilities.empty())
            return "없음";
        string text;
        for (const Ability& a : player.abilities)
            text += abilityName(a.type) + " Lv" + to_string(a.level) + "  ";
        return text;
    }

    int showMenu(const vector<string>& lines) { return showScreen(lines, input); }

    // 발밑의 아이템 줍기
    void pickUpItem()
    {
        int index = itemAt(player.pos);
        if (index < 0)
            return;
        Item item = items[index];
        switch (item.type) {
        case ItemType::Gold:
            player.gold += item.value;
            log("금화 " + to_string(item.value) + "개를 주웠다.");
            break;
        case ItemType::Potion:
        case ItemType::TeleportScroll:
        case ItemType::MapScroll:
            if ((int)player.bag.size() >= BAG_SIZE) {
                log("가방이 가득 차서 " + bagItemName(item.type) + "을(를) 두고 간다.");
                return;                 // 바닥에 그대로 남김
            }
            player.bag.push_back(item.type);
            log(bagItemName(item.type) + " 획득. (I 키로 사용)");
            break;
        case ItemType::Weapon:
            equip(player.weaponGrade, item.value, WEAPON_NAMES);
            break;
        case ItemType::Armor:
            equip(player.armorGrade, item.value, ARMOR_NAMES);
            break;
        case ItemType::Essence:
            items.erase(items.begin() + index);     // 슬롯 선택 메뉴가 뜨기 전에 바닥에서 치운다
            absorbEssence(item.ability);
            return;
        }
        items.erase(items.begin() + index);
    }

    // 장비: 지금 것보다 좋으면 장착, 아니면 등급 × 5 금화로 바꾼다.
    // current 는 참조라서 player.weaponGrade 나 player.armorGrade 를 직접 바꾼다
    void equip(int& current, int grade, const char* const names[])
    {
        string name = string(names[grade]) + " +" + to_string(grade);
        if (grade > current) {
            current = grade;
            log(name + " 장착!");
        } else {
            player.gold += grade * 5;
            log(name + "은(는) 지금 장비보다 낫지 않아 금화 " + to_string(grade * 5) + "개로 바꿨다.");
        }
    }

    // 가방 열기: 번호를 고르면 그 아이템을 쓴다 (쓰면 턴 소모)
    bool openBag()
    {
        if (player.bag.empty()) {
            log("가방이 비어 있다.");
            return false;
        }
        vector<string> lines = {"== 가방 ==  (" + to_string(player.bag.size()) + "/" + to_string(BAG_SIZE) + ")", ""};
        for (int i = 0; i < (int)player.bag.size(); i++)
            lines.push_back("  " + to_string(i + 1) + ". " + bagItemName(player.bag[i]));
        lines.push_back("");
        lines.push_back("사용할 번호를 누르세요. (다른 키 = 닫기)");
        int key = showMenu(lines);
        int index = key - '1';
        if (index < 0 || index >= (int)player.bag.size())
            return false;
        ItemType type = player.bag[index];
        player.bag.erase(player.bag.begin() + index);
        useItem(type);
        return true;
    }

    void useItem(ItemType type)
    {
        switch (type) {
        case ItemType::Potion:
            player.heal(POTION_HEAL);
            log("회복 포션을 마셨다. HP " + to_string(player.getHp()) + "/" + to_string(player.getMaxHp()));
            break;
        case ItemType::TeleportScroll: {
            Pos p = randomFreeFloor();
            if (p.x >= 0)
                player.pos = p;
            log("순간이동! 낯선 곳으로 옮겨졌다.");
            break;
        }
        case ItemType::MapScroll:
            dungeon.revealAll();
            log("이 층의 지도가 머릿속에 그려진다.");
            break;
        default:
            break;
        }
    }

    // 상점 (계단을 내려갈 때마다): 0 이나 Q 를 누를 때까지 여러 개를 살 수 있다
    void shop()
    {
        string notice = "계단 중간의 상인이 말을 건다.";
        while (true) {
            int attackPrice = 15 + 5 * player.trainedAttack;        // 살 때마다 5G 씩 비싸짐
            int defensePrice = 15 + 5 * player.trainedDefense;
            vector<string> lines = {
                "== 상점 ==   금화 " + to_string(player.gold) + "G",
                "",
                "  1. 회복 포션 (HP " + to_string(POTION_HEAL) + " 회복)   10G   (가방 " +
                    to_string(player.bag.size()) + "/" + to_string(BAG_SIZE) + ")",
                "  2. 무기 훈련 (공격 +1)        " + to_string(attackPrice) + "G",
                "  3. 방어 훈련 (방어 +1)        " + to_string(defensePrice) + "G",
                player.slotCount < 4 ? "  4. 정수 주머니 (능력 슬롯 4칸)  40G" : "  4. 정수 주머니  (품절)",
                "  0. 나가기",
                "",
                notice,
            };
            int key = showMenu(lines);
            if (key == '0' || key == 'q' || key == 27)
                return;

            int price = 0;
            string blocked;             // 살 수 없는 이유 (비어 있으면 살 수 있음)
            switch (key) {
            case '1':
                price = 10;
                if ((int)player.bag.size() >= BAG_SIZE)
                    blocked = "가방이 가득 찼다.";
                break;
            case '2': price = attackPrice; break;
            case '3': price = defensePrice; break;
            case '4':
                price = 40;
                if (player.slotCount >= 4)
                    blocked = "이미 산 물건이다.";
                break;
            default:
                continue;               // 메뉴에 없는 키
            }
            if (blocked.empty() && player.gold < price)
                blocked = "금화가 부족하다.";
            if (!blocked.empty()) {
                notice = blocked;
                continue;
            }

            player.gold -= price;
            switch (key) {
            case '1': player.bag.push_back(ItemType::Potion); notice = "회복 포션을 샀다."; break;
            case '2': player.trainedAttack++; notice = "무기 훈련 완료. 공격 +1"; break;
            case '3': player.trainedDefense++; notice = "방어 훈련 완료. 방어 +1"; break;
            case '4': player.slotCount = 4; notice = "능력 슬롯이 4칸이 되었다."; break;
            }
        }
    }

    // dir 방향으로 한 칸: 몬스터가 있으면 공격, 벽이면 멈춤(턴 안 씀), 아니면 이동
    bool tryMove(Pos dir)
    {
        Pos next = player.pos + dir;
        Monster* target = monsterAt(next);
        if (target != nullptr) {
            target->awake = true;
            attack(player, *target);
            return true;
        }
        if (!dungeon.isWalkable(next)) {
            log("벽에 막혔다.");
            return false;
        }
        player.pos = next;
        pickUpItem();
        if (dungeon.at(player.pos) == Tile::Stairs)
            log("아래로 내려가는 계단이다. > 키로 내려간다.");
        return true;
    }

    // 계단 위에서 > 키: 상점에 들른 뒤 한 층 내려간다
    bool descend()
    {
        if (dungeon.at(player.pos) != Tile::Stairs) {
            log("여기에는 내려갈 계단이 없다.");
            return false;
        }
        shop();
        newFloor();
        floorTurn = -1;     // 계단을 내려간 이 턴은 새 층의 체류 시간에 넣지 않는다 (이 턴의 endTurn 이 0 으로 만든다)
        log("B" + to_string(depth) + " 층으로 내려왔다.");
        return true;
    }

    // 전투: 회피 판정 → 피해 = max(1, 공격 − 방어) + 0~1 → 10% 확률 치명타(2배)
    void attack(Entity& attacker, Entity& defender)
    {
        bool byPlayer = (&attacker == &player);
        if (randomInt(1, 100) <= defender.dodgeChance()) {
            log(byPlayer ? defender.getName() + "이(가) 공격을 피했다." : attacker.getName() + "의 공격을 피했다!");
            return;
        }
        int damage = max(1, attacker.getAttack() - defender.getDefense()) + randomInt(0, 1);
        bool critical = randomInt(1, 100) <= 10;
        if (critical)
            damage *= 2;
        int dealt = defender.takeDamage(damage);
        string prefix = critical ? "치명타! " : "";
        if (byPlayer) {
            if (dealt == 0)
                log(defender.getName() + "에게는 공격이 통하지 않는다!");
            else
                log(prefix + defender.getName() + "에게 " + to_string(dealt) + " 피해.");
            if (defender.isDead())
                onMonsterKilled(static_cast<Monster&>(defender));   // 플레이어가 때리는 쪽은 항상 몬스터
        } else {
            log(prefix + attacker.getName() + "의 공격, " + to_string(dealt) + " 피해.");
        }
    }

    // 몬스터 처치: 경험치·레벨업, 35% 확률로 그 몬스터의 정수를 떨어뜨림
    void onMonsterKilled(Monster& m)
    {
        if (dynamic_cast<ShadowLord*>(&m) != nullptr) {    // 보스를 쓰러뜨리면 클리어
            log("그림자 군주를 쓰러뜨렸다!");
            cleared = true;
            running = false;
            return;
        }
        log(m.getName() + " 처치! 경험치 +" + to_string(m.getExpReward()));
        if (player.gainExp(m.getExpReward()) > 0)
            log("레벨 업! Lv " + to_string(player.level) + ", HP 를 모두 회복했다.");
        if (m.getAbility() != AbilityType::None && itemAt(m.pos) < 0 &&
            randomInt(1, 100) <= ESSENCE_DROP_PERCENT) {
            items.push_back(Item{ItemType::Essence, m.pos, 0, m.getAbility()});
            log(m.getName() + "의 정수(*)가 떨어졌다! 밟으면 " + abilityName(m.getAbility()) + " 흡수.");
        }
    }

    // 정수 흡수 (발밑의 정수를 밟았을 때)
    void absorbEssence(AbilityType type)
    {
        string name = abilityName(type);
        switch (player.absorb(type)) {
        case Player::AbsorbResult::Learned:
            log(name + " 능력을 흡수했다!");
            break;
        case Player::AbsorbResult::Upgraded:
            log(name + " 능력이 2단계로 강화되었다!");
            break;
        case Player::AbsorbResult::AlreadyMax:
            log(name + " 능력은 이미 최대 단계다. 정수가 흩어졌다.");
            break;
        case Player::AbsorbResult::SlotsFull:
            chooseSlotToReplace(type);
            break;
        }
    }

    // 슬롯이 가득 찼을 때: 바꿀 칸을 고르거나 새 능력을 버린다
    void chooseSlotToReplace(AbilityType type)
    {
        vector<string> lines = {"== 능력 슬롯이 가득 찼다 ==", "", "새 능력: " + abilityName(type), ""};
        for (int i = 0; i < (int)player.abilities.size(); i++) {
            const Ability& a = player.abilities[i];
            lines.push_back("  " + to_string(i + 1) + ". " + abilityName(a.type) + " Lv" + to_string(a.level) +
                            "을(를) 버리고 교체");
        }
        lines.push_back("  0. 새 능력을 버린다");
        // 정수를 밟는 순간 갑자기 뜨는 화면이라, 누르고 있던 이동 키로 능력을 잃지 않게
        // 쌓인 키를 버리고 메뉴에 있는 번호(또는 ESC)만 받는다
        flushInput();
        int slot = -1;                      // -1 = 새 능력을 버림
        while (true) {
            int key = showMenu(lines);
            if (key == '0' || key == 27)
                break;
            if (key >= '1' && key < '1' + (int)player.abilities.size()) {
                slot = key - '1';
                break;
            }
        }
        if (slot >= 0) {
            string old = abilityName(player.abilities[slot].type);
            player.replaceAbility(slot, type);
            log(old + "을(를) 버리고 " + abilityName(type) + " 능력을 흡수했다!");
        } else {
            log("정수를 흘려보냈다.");
        }
    }

    // F 키: 투척 능력으로 한 방향 5칸 안의 첫 몬스터를 공격. 벽에 닿으면 멈춘다
    bool throwAttack()
    {
        if (player.abilityLevel(AbilityType::Throw) == 0) {
            log("투척 능력이 없다. (해골 궁수의 정수로 얻을 수 있다)");
            return false;
        }
        if (player.throwCooldown > 0) {
            log("아직 던질 수 없다. (" + to_string(player.throwCooldown) + "턴 남음)");
            return false;
        }
        log("던질 방향을 고르세요. (WASD/방향키, 다른 키 = 취소)");
        render();
        Pos dir{0, 0};
        switch (input()) {
        case 'w': case KEY_UP:    dir = Pos{0, -1}; break;
        case 's': case KEY_DOWN:  dir = Pos{0, 1}; break;
        case 'a': case KEY_LEFT:  dir = Pos{-1, 0}; break;
        case 'd': case KEY_RIGHT: dir = Pos{1, 0}; break;
        default:
            log("투척을 취소했다.");
            return false;
        }
        player.throwCooldown = player.throwCooldownMax();
        Pos p = player.pos;
        for (int step = 0; step < THROW_RANGE; step++) {
            p = p + dir;
            if (!dungeon.isWalkable(p))
                break;
            Monster* target = monsterAt(p);
            if (target != nullptr) {
                target->awake = true;
                log("단검을 던졌다!");
                attack(player, *target);
                return true;
            }
        }
        log("던진 단검이 허공을 갈랐다.");
        return true;
    }

    // 플레이어가 턴을 쓴 뒤: 능력 효과 → 죽은 몬스터 정리 → 시야 갱신 → 몬스터 행동 → 사망 확인
    void endTurn()
    {
        turn++;
        floorTurn++;
        if (cleared)                    // 보스를 쓰러뜨린 턴에는 더 진행하지 않는다
            return;
        if (player.throwCooldown > 0)
            player.throwCooldown--;
        int regen = player.regenInterval();
        if (regen > 0 && turn % regen == 0)
            player.heal(1);
        removeDeadMonsters();
        checkFloorTimer();
        dungeon.updateFov(player.pos, player.sightRadius());
        monstersTurn();
        if (player.isDead()) {
            log("당신은 쓰러졌다...");
            running = false;
        }
    }

    // 이번 층의 체류 제한 턴: B1 230 에서 층마다 10 씩 짧아진다. 마지막 층(보스)은 제한 없음(0).
    // 봇 측정으로 정함: 계단을 처음 보는 턴 90% 가 B1 214·B4 217 이하, 층 전체 탐험은 절반이 233 넘게 걸림
    // → 계단은 대개 찾을 수 있지만 전부 둘러보기는 빠듯하다
    int floorLimit() const
    {
        if (depth >= LAST_DEPTH)
            return 0;
        return 230 - (depth - 1) * 10;
    }

    // 층 체류 제한: 제한 30턴 전에 경고, 제한 턴에 추적자 등장
    void checkFloorTimer()
    {
        int limit = floorLimit();
        if (limit == 0)
            return;
        if (floorTurn == limit - STALKER_WARNING)
            log("어둠 속에서 무언가 깨어났다... " + to_string(STALKER_WARNING) + "턴 안에 계단을 찾아라!");
        if (floorTurn == limit)
            spawnStalker();
    }

    // 추적자는 이 층에 들어온 시작 방에서 나타나 뒤쫓아 온다 (계단은 가장 먼 방이라 앞길을 막지 않음).
    // 시작 방 안에서 플레이어와 걸어서 가장 먼 빈칸을 고르고, 그 칸이 STALKER_MIN_DIST 보다 가까우면
    // (플레이어가 시작 방 근처에 있으면) 층 전체에서 가장 먼 빈칸을 쓴다. 거리는 BFS 거리 지도로 잰다
    void spawnStalker()
    {
        DistMap dist = dungeon.distanceMap(player.pos);
        const Room& start = dungeon.getRooms()[0];
        Pos best = farthestFreeCell(dist, start.x, start.y, start.x + start.w - 1, start.y + start.h - 1);
        if (best.x < 0 || dist[best.y][best.x] < STALKER_MIN_DIST)
            best = farthestFreeCell(dist, 0, 0, MAP_W - 1, MAP_H - 1);
        if (best.x < 0)
            return;
        unique_ptr<Monster> stalker(new Stalker());
        stalker->pos = best;
        monsters.push_back(std::move(stalker));
        log("추적자(W)가 나타났다! 쓰러뜨릴 수 없다. 계단으로 도망쳐라!");
    }

    // (x1,y1)~(x2,y2) 사각형 안에서 dist 가 가장 큰 빈칸 (없으면 -1,-1)
    Pos farthestFreeCell(const DistMap& dist, int x1, int y1, int x2, int y2) const
    {
        Pos best{-1, -1};
        int bestDist = -1;
        for (int y = y1; y <= y2; y++) {
            for (int x = x1; x <= x2; x++) {
                Pos p{x, y};
                if (dist[y][x] > bestDist && isFree(p)) {
                    best = p;
                    bestDist = dist[y][x];
                }
            }
        }
        return best;
    }

    bool stalkerPresent() const
    {
        for (const unique_ptr<Monster>& m : monsters)
            if (dynamic_cast<const Stalker*>(m.get()) != nullptr)  // 실제 객체가 Stalker 인지 실행 중에 확인
                return true;
        return false;
    }

    // 모든 몬스터 한 번씩 행동.
    // 거리 지도는 플레이어 위치에서 BFS 를 한 번만 돌려 만들고 모든 몬스터가 같이 쓴다
    void monstersTurn()
    {
        playerDist = dungeon.distanceMap(player.pos);
        for (size_t i = 0; i < monsters.size(); i++) {
            Monster& m = *monsters[i];
            if (m.isDead())
                continue;
            if (!m.awake) {                         // 잠든 몬스터는 플레이어 눈에 띄면 깨어난다
                if (dungeon.isVisible(m.pos)) {
                    m.awake = true;
                    log(m.getName() + " 발견!");
                }
                continue;
            }
            m.act(*this);                           // 다형성: 실제 종류(박쥐·고블린…)의 act 가 불린다
            if (player.isDead())
                break;
        }
        for (unique_ptr<Monster>& m : summoned)    // 이번 차례에 소환된 몬스터를 목록에 합친다
            monsters.push_back(std::move(m));
        summoned.clear();
    }

    // 죽은 몬스터를 목록에서 지운다 (remove_if 로 뒤로 모은 뒤 erase)
    void removeDeadMonsters()
    {
        monsters.erase(remove_if(monsters.begin(), monsters.end(),
                                 [](const unique_ptr<Monster>& m) { return m->isDead(); }),
                       monsters.end());
    }

    // 거리 지도를 보고 한 걸음: toward 면 거리가 줄어드는 칸, 아니면 늘어나는 칸.
    // 네 방향을 보는 순서를 무작위로 시작해 늘 같은 방향으로 쏠리지 않게 한다. 움직였으면 true
    bool stepByDistance(Monster& m, bool toward)
    {
        Pos best = m.pos;
        int bestDist = playerDist[m.pos.y][m.pos.x];
        int start = randomInt(0, 3);
        for (int i = 0; i < 4; i++) {
            Pos next = m.pos + DIRS[(start + i) % 4];
            if (!isFree(next))
                continue;
            int d = playerDist[next.y][next.x];
            if (d < 0)
                continue;
            if (toward ? d < bestDist : d > bestDist) {
                best = next;
                bestDist = d;
            }
        }
        if (best == m.pos)
            return false;
        m.pos = best;
        return true;
    }

    // 아이템 기호와 색
    static char itemSymbol(ItemType type)
    {
        switch (type) {
        case ItemType::Gold:           return '$';
        case ItemType::Potion:         return '!';
        case ItemType::TeleportScroll: return '?';
        case ItemType::MapScroll:      return '?';
        case ItemType::Weapon:         return ')';
        case ItemType::Armor:          return '[';
        case ItemType::Essence:        return '*';
        }
        return '*';
    }

    // 지도 칸 하나를 색과 함께 문자열로.
    // 본 적 없는 칸은 빈칸, 본 적만 있는 칸은 회색, 지금 보이는 칸만 제 색으로.
    // 몬스터는 보일 때만, 아이템은 본 적 있으면 그린다
    string tileText(Pos p) const
    {
        if (p == player.pos)
            return string(player.getColor()) + player.getSymbol();
        if (!dungeon.isSeen(p))
            return string(COLOR_BASE) + " ";    // 빈칸도 색을 정해야 앞 칸(추적자 빨간 바탕)의 색이 번지지 않는다
        bool visible = dungeon.isVisible(p);
        if (visible) {
            Monster* m = monsterAt(p);
            if (m != nullptr)
                return string(m->getColor()) + m->getSymbol();
        }
        int item = itemAt(p);
        if (item >= 0) {
            const char* color = items[item].type == ItemType::Essence ? COLOR_MAGENTA : COLOR_YELLOW;
            return string(visible ? color : COLOR_GRAY) + itemSymbol(items[item].type);
        }
        char ch = '.';
        const char* color = COLOR_LIGHT;
        switch (dungeon.at(p)) {
        case Tile::Wall:   ch = '#'; color = COLOR_WHITE; break;
        case Tile::Floor:  ch = '.'; color = COLOR_LIGHT; break;
        case Tile::Stairs: ch = '>'; color = COLOR_GREEN; break;
        }
        if (!visible)
            color = COLOR_GRAY;
        return string(color) + ch;
    }

    // HP 막대: [#####---] 비율에 따라 초록·노랑·빨강
    string hpBar() const
    {
        const int width = 8;
        int filled = player.getHp() * width / player.getMaxHp();
        const char* color = COLOR_GREEN;
        if (player.getHp() * 3 <= player.getMaxHp())
            color = COLOR_RED;
        else if (player.getHp() * 3 <= player.getMaxHp() * 2)
            color = COLOR_YELLOW;
        return "[" + string(color) + string(filled, '#') + COLOR_GRAY + string(width - filled, '-') +
               COLOR_BASE + "]";
    }

    // 지도 오른쪽 상태창의 각 줄 (지도 줄 수만큼).
    // 지도 56칸 + 여백 2칸 + 상태창 21칸 = 79칸이라 80칸 창에 들어간다. 그래서 한 줄을 21칸(한글은 2칸) 안으로 쓴다
    vector<string> sidePanel() const
    {
        vector<string> lines(MAP_H);
        lines[0] = "== ROGU ==   B" + to_string(depth);
        lines[1] = "HP " + to_string(player.getHp()) + "/" + to_string(player.getMaxHp()) + " " + hpBar();
        lines[2] = "Lv " + to_string(player.level) + "  경험치 " + to_string(player.exp) + "/" +
                   to_string(player.expToNext());
        lines[3] = "공격 " + to_string(player.getAttack()) + "  방어 " + to_string(player.getDefense());
        lines[4] = "금화 " + to_string(player.gold) + "  가방 " + to_string(player.bag.size()) + "/" +
                   to_string(BAG_SIZE);
        lines[5] = "무기 " + string(WEAPON_NAMES[player.weaponGrade]) + " +" + to_string(player.weaponGrade);
        lines[6] = "방어구 " + string(ARMOR_NAMES[player.armorGrade]) + " +" + to_string(player.armorGrade);
        lines[8] = "[능력 " + to_string(player.abilities.size()) + "/" + to_string(player.slotCount) + "]";
        for (int i = 0; i < player.slotCount; i++) {
            string text = " " + to_string(i + 1) + ". ";
            if (i < (int)player.abilities.size()) {
                const Ability& a = player.abilities[i];
                text += string(COLOR_MAGENTA) + abilityName(a.type) + " Lv" + to_string(a.level) + COLOR_BASE;
                if (a.type == AbilityType::Throw)
                    text += player.throwCooldown > 0 ? " (" + to_string(player.throwCooldown) + "턴)" : " (준비)";
            } else {
                text += "-";
            }
            lines[9 + i] = text;
        }
        if (stalkerPresent())
            lines[13] = string(COLOR_ALERT) + "추적자 출현! 도망쳐!" + COLOR_BASE;
        else if (floorLimit() > 0)
            lines[13] = "추적자까지 " + to_string(max(0, floorLimit() - floorTurn)) + "턴";
        lines[14] = "턴 " + to_string(turn);
        lines[15] = "시드 " + to_string(seed);
        lines[16] = "WASD/방향키 이동";
        lines[17] = "> 계단    I 가방";
        lines[18] = "F 투척    . 대기";
        lines[19] = "? 도움말  Q 종료";
        return lines;
    }

    // 한 화면(프레임)을 문자열 하나로 만든 뒤 한 번에 출력한다.
    // 화면을 지우지 않고 커서만 맨 위로 옮겨 덮어쓰므로 깜빡이지 않는다
    void render() const
    {
        string frame = "\x1b[H";                        // 커서를 화면 맨 위 왼쪽으로
        vector<string> panel = sidePanel();
        for (int y = 0; y < MAP_H; y++) {
            for (int x = 0; x < MAP_W; x++)
                frame += tileText(Pos{x, y});
            frame += COLOR_BASE;
            frame += "  " + panel[y] + "\x1b[K\n";      // \x1b[K: 줄 끝까지 지워 이전 글자 제거
        }
        for (int i = 0; i < LOG_LINES; i++) {
            if (i < (int)messages.size())
                frame += messages[i];
            frame += "\x1b[K\n";
        }
        cout << frame << flush;
    }
};

// =====================================================================
//  6. 몬스터별 행동 (Game 의 함수를 쓰므로 Game 정의 뒤에 둔다)
// =====================================================================

void Bat::act(Game& game)
{
    if (game.randomInt(1, 2) == 1)
        game.wander(*this);
    else
        game.chase(*this);
}

void Slime::act(Game& game)
{
    turnCount++;
    if (turnCount % 2 == 0)
        game.chase(*this);
}

void Goblin::act(Game& game)
{
    if (getHp() * 10 <= getMaxHp() * 3)
        game.flee(*this);
    else
        game.chase(*this);
}

void Archer::act(Game& game)
{
    if (!game.isNextToPlayer(*this) && game.canShoot(*this, 5)) {
        game.log("해골 궁수가 활을 쏜다!");
        game.monsterAttack(*this);
    } else {
        game.chase(*this);
    }
}

void Ogre::act(Game& game)
{
    turnCount++;
    if (turnCount % 2 == 0)
        game.chase(*this);
}

void ShadowLord::act(Game& game)
{
    turnCount++;
    if (turnCount % 4 == 0)
        game.summonBats(*this, 2);
    if (!enraged && getHp() * 2 <= getMaxHp()) {
        enraged = true;
        game.log("그림자 군주가 분노했다! 이제 한 턴에 두 번 움직인다.");
    }
    game.chase(*this);
    if (enraged && !game.getPlayer().isDead())
        game.chase(*this);
}

void Stalker::act(Game& game)
{
    if (game.isNextToPlayer(*this))
        game.stalkerStrike();
    else
        game.pushThrough(*this);    // 길을 막은 몬스터와는 자리를 맞바꿔 지나간다
}

// =====================================================================
//  7. 기록과 시작 메뉴
// =====================================================================

const char* const RECORD_FILE = "rogu_records.txt";

// 기록 한 줄을 파일 끝에 덧붙인다: 결과(CLEAR/DEAD) 층 턴 금화 레벨 시드
void saveRecord(const GameResult& r, const string& path = RECORD_FILE)
{
    ofstream out(path.c_str(), ios::app);
    if (!out)
        return;                         // 저장할 수 없는 폴더여도 게임은 계속한다
    out << (r.cleared ? "CLEAR" : "DEAD") << ' ' << r.depth << ' ' << r.turn << ' ' << r.gold << ' '
        << r.level << ' ' << r.seed << '\n';
}

// 기록 파일을 한 줄씩 읽는다. 형식이 틀린 줄은 건너뛴다
vector<GameResult> loadRecords(const string& path = RECORD_FILE)
{
    vector<GameResult> records;
    ifstream in(path.c_str());
    string line;
    while (getline(in, line)) {
        istringstream fields(line);
        string result;
        GameResult r{};
        if (!(fields >> result >> r.depth >> r.turn >> r.gold >> r.level >> r.seed))
            continue;
        if (result != "CLEAR" && result != "DEAD")
            continue;
        r.cleared = (result == "CLEAR");
        records.push_back(r);
    }
    return records;
}

// 순위: 클리어가 먼저, 그다음 깊이 내려간 순, 금화 많은 순, 턴 적은 순
void sortRecords(vector<GameResult>& records)
{
    sort(records.begin(), records.end(), [](const GameResult& a, const GameResult& b) {
        if (a.cleared != b.cleared)
            return a.cleared;
        if (a.depth != b.depth)
            return a.depth > b.depth;
        if (a.gold != b.gold)
            return a.gold > b.gold;
        return a.turn < b.turn;
    });
}

void showRecords()
{
    vector<GameResult> records = loadRecords();
    sortRecords(records);
    vector<string> lines = {"== 기록 (상위 5개) ==", "", " 순위  결과     층   레벨   금화     턴   시드"};
    if (records.empty())
        lines.push_back(" 아직 기록이 없습니다.");
    for (int i = 0; i < (int)records.size() && i < 5; i++) {
        const GameResult& r = records[i];
        ostringstream row;
        row << setw(4) << i + 1 << ".  " << (r.cleared ? "클리어" : "사망  ") << "   B" << r.depth << setw(6)
            << r.level << setw(7) << r.gold << setw(7) << r.turn << "   " << r.seed;
        lines.push_back(row.str());
    }
    lines.push_back("");
    lines.push_back(" 아무 키나 누르면 돌아갑니다.");
    showScreen(lines, readKey);
}

// 시드 입력: 숫자만 받고 엔터로 끝낸다. 비워 두면 현재 시각
unsigned askSeed()
{
    string digits;
    while (true) {
        cout << COLOR_BASE << "\x1b[2J\x1b[H== 새 게임 ==\n\n 시드를 입력하세요. (같은 시드 = 같은 첫 층, 엔터만 누르면 무작위)\n\n > "
             << digits << flush;
        int key = readKey();
        if (key == '\n' || key == '\r')
            break;
        if ((key == 127 || key == 8) && !digits.empty())       // 백스페이스 (Mac 127, Windows 8)
            digits.erase(digits.size() - 1);
        else if (key >= '0' && key <= '9' && digits.size() < 9)
            digits += (char)key;
    }
    cout << COLOR_BASE << "\x1b[2J" << flush;
    return digits.empty() ? (unsigned)time(nullptr) : (unsigned)strtoul(digits.c_str(), nullptr, 10);
}

// 한 판 진행하고, 그만두지 않았으면 기록을 저장한다
void playGame(unsigned seed)
{
    Game game(seed);
    GameResult result = game.run();
    if (!result.quit)
        saveRecord(result);
}

void mainMenu()
{
    const vector<string> lines = {
        "",
        "   ####    ###    ####   #   #",
        "   #   #  #   #  #       #   #",
        "   ####   #   #  #  ##   #   #",
        "   #  #   #   #  #   #   #   #",
        "   #   #   ###    ###     ###",
        "",
        "   턴제 던전 로그라이크",
        "",
        "   1. 새 게임",
        "   2. 기록 보기",
        "   3. 도움말",
        "   4. 종료",
        "",
        "   (한글 입력 상태에서는 글자 키가 듣지 않습니다. 영문으로 바꿔 주세요)",
    };
    while (true) {
        // 창이 게임 화면보다 작으면 줄이 넘쳐 화면이 깨지므로 메뉴에서 미리 알린다 (창 크기는 그때그때 다시 잰다)
        vector<string> screen = lines;
        int cols = 0;
        int rows = 0;
        consoleSize(cols, rows);
        if (cols > 0 && rows > 0 && (cols < SCREEN_COLS || rows < SCREEN_ROWS))
            screen.push_back("   ! 창이 작습니다 (" + to_string(cols) + "x" + to_string(rows) + "). " +
                             to_string(SCREEN_COLS) + "x" + to_string(SCREEN_ROWS) + " 이상으로 키워 주세요.");
        switch (showScreen(screen, readKey)) {
        case '1': playGame(askSeed()); break;
        case '2': showRecords(); break;
        case '3': showScreen(helpLines(), readKey); break;
        case '4': case 'q': return;
        }
    }
}

// =====================================================================
//  8. 시작
// =====================================================================

// 실행 인자로 시드를 주면(예: ./rogu 1234) 메뉴 없이 바로 그 시드로 한 판 (개발·시연용)
int main(int argc, char* argv[])
{
    initConsole();
    if (argc > 1)
        playGame((unsigned)strtoul(argv[1], nullptr, 10));
    else
        mainMenu();
    // 터미널 원래 색으로 지워 검은 바탕을 남기지 않는다. 콘솔 설정을 되돌리기 전에 찍어야 한글·ANSI 코드가 안 깨진다
    cout << COLOR_TERMINAL << "\x1b[2J\x1b[H게임을 종료합니다.\n";
    restoreConsole();
    return 0;
}
