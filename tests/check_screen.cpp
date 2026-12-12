// 개발용 검사
// 화면 크기 검사: 게임·메뉴 화면이 Mac 터미널 기본 크기 80×24 안에 들어가는가.
// cout 에 나가는 글자를 모두 모아 줄마다 표시 폭(한글 2칸)을 재고, 화면마다 줄 수를 센다.
// 퍼징·봇 플레이로 여러 상태를 거치고, 숫자가 가장 길어지는 상태와 시작 메뉴·기록·시드 입력도 따로 본다
#define SIM_NO_MAIN
#include "sim_bot.cpp"
#include <cstdio>
#include <set>

// 80칸 중 마지막 칸은 비운다: 80번째 칸까지 쓰면 커서가 줄 끝에 걸린 상태에서 \x1b[K 가 그 칸을 지우는 터미널이 있다
const int MAX_COLS = 79;
// 24줄 중 마지막 줄은 커서 자리: 줄바꿈이 23번을 넘으면 화면이 한 줄 밀려 올라간다
const int MAX_NEWLINES = 23;

// 표시 폭: ANSI 이스케이프는 0칸, 한글·전각은 2칸, 가운뎃점(·)은 CP949 콘솔에서 2칸이라 2칸으로 센다
int displayWidth(const string& s)
{
    int width = 0;
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = (unsigned char)s[i];
        if (c == 0x1b && i + 1 < s.size() && s[i + 1] == '[') {
            i += 2;
            while (i < s.size() && !((unsigned char)s[i] >= 0x40 && (unsigned char)s[i] <= 0x7e))
                i++;
            i++;
            continue;
        }
        unsigned cp = c;
        int len = 1;
        if (c >= 0xf0) { cp = c & 0x07; len = 4; }
        else if (c >= 0xe0) { cp = c & 0x0f; len = 3; }
        else if (c >= 0xc0) { cp = c & 0x1f; len = 2; }
        for (int k = 1; k < len && i + k < s.size(); k++)
            cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3f);
        i += len;
        if (cp < 0x20)
            continue;
        bool wide = (cp >= 0x1100 && cp <= 0x115f) || (cp >= 0x2e80 && cp <= 0xa4cf) ||
                    (cp >= 0xac00 && cp <= 0xd7a3) || (cp >= 0xf900 && cp <= 0xfaff) ||
                    (cp >= 0xfe30 && cp <= 0xfe4f) || (cp >= 0xff00 && cp <= 0xff60) ||
                    (cp >= 0xffe0 && cp <= 0xffe6) || cp == 0xb7;
        width += wide ? 2 : 1;
    }
    return width;
}

string stripAnsi(const string& s)
{
    string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == 0x1b && i + 1 < s.size() && s[i + 1] == '[') {
            i += 2;
            while (i < s.size() && !((unsigned char)s[i] >= 0x40 && (unsigned char)s[i] <= 0x7e))
                i++;
            continue;
        }
        out += s[i];
    }
    return out;
}

struct ScreenStats {
    int maxCols = 0;
    int maxNewlines = 0;
    set<string> wideLines;      // 폭을 넘은 줄 (중복 없이)
    set<string> tallScreens;    // 줄 수를 넘은 화면의 첫 줄
    set<string> titles;         // 지나간 화면 제목 ("== ... ==" 줄) — 검사가 그 화면을 실제로 거쳤는지 확인용
    long long lines = 0;
};

ScreenStats stats;

// out 을 \x1b[H(커서 맨 위)마다 새 화면, \n 마다 새 줄로 나눠 폭과 줄 수를 잰다
void analyze(const string& out)
{
    string line, firstLine;
    int newlines = 0;
    auto endLine = [&]() {
        int w = displayWidth(line);
        stats.maxCols = max(stats.maxCols, w);
        stats.lines++;
        if (w > MAX_COLS)
            stats.wideLines.insert("(" + to_string(w) + "칸) " + stripAnsi(line));
        string plain = stripAnsi(line);
        size_t title = plain.find("== ");
        if (title != string::npos && plain.find(" ==", title + 3) != string::npos)
            stats.titles.insert(plain.substr(title, plain.find(" ==", title + 3) + 3 - title));
        if (plain.find("추적자 출현") != string::npos)
            stats.titles.insert("추적자 출현");
        if (firstLine.empty())
            firstLine = plain;
        line.clear();
    };
    size_t i = 0;
    while (i < out.size()) {
        if (out.compare(i, 3, "\x1b[H") == 0) {
            endLine();
            newlines = 0;
            firstLine.clear();
            i += 3;
            continue;
        }
        if (out[i] == '\n') {
            endLine();
            newlines++;
            stats.maxNewlines = max(stats.maxNewlines, newlines);
            if (newlines > MAX_NEWLINES)
                stats.tallScreens.insert(firstLine);
            i++;
            continue;
        }
        line += out[i];
        i++;
    }
    endLine();
}

ostringstream captured;

// 결과 화면은 엔터로만 닫히므로 그때만 엔터를 주고, 나머지는 퍼징·봇 응답을 그대로 쓴다
static bool answerEnter = false;
int screenKey() { return answerEnter ? '\n' : menuResponder(); }

void showEndingWithEnter(Game& g)
{
    answerEnter = true;
    g.showEnding();
    answerEnter = false;
}

// 색 검사: 터미널이 쓰는 색 상태를 출력 전체에 걸쳐 따라가며
// ① 글자를 찍거나 지울(\x1b[2J·\x1b[K) 때 바탕이 늘 검정(40)인지 — 터미널 기본 바탕(흰색일 수 있음)이 드러나면 흰 벽이 안 보인다
// ② 빨간 바탕·굵은 글씨로 이어 찍힌 글자가 추적자(W)·보스(B)·추적자 경고 문구뿐인지 — 아니면 다음 칸으로 번진 것
struct ColorState {
    int bg = 49;            // 49 = 터미널 기본 바탕
    bool bold = false;
    string run;             // 빨간 바탕·굵은 글씨로 이어서 찍힌 글자
};
ColorState color;
set<string> colorErrors;
map<string, int> specialSeen;    // 검사가 추적자·보스·경고 문구를 실제로 거쳤는지

void endSpecialRun()
{
    const string& r = color.run;
    if (r == "W" || r == "B" || r == "추적자 출현! 도망쳐!")
        specialSeen[r]++;
    else if (!r.empty())
        colorErrors.insert("[색 번짐] 빨간 바탕·굵은 글씨로 찍힌 글자: \"" + r + "\"");
    color.run.clear();
}

void checkColors(const string& out)
{
    for (size_t i = 0; i < out.size(); i++) {
        unsigned char c = (unsigned char)out[i];
        if (c == 0x1b && i + 1 < out.size() && out[i + 1] == '[') {
            size_t end = i + 2;
            while (end < out.size() && !((unsigned char)out[end] >= 0x40 && (unsigned char)out[end] <= 0x7e))
                end++;
            if (end >= out.size())
                break;
            string params = out.substr(i + 2, end - i - 2);
            char cmd = out[end];
            if (cmd == 'm') {
                bool wasSpecial = color.bg == 41 || color.bold;
                stringstream ss(params);
                string p;
                while (getline(ss, p, ';')) {
                    int n = p.empty() ? 0 : atoi(p.c_str());
                    if (n == 0) { color.bg = 49; color.bold = false; }
                    else if (n == 1) color.bold = true;
                    else if (n == 22) color.bold = false;
                    else if ((n >= 40 && n <= 49) || (n >= 100 && n <= 107)) color.bg = n;
                }
                if (params.empty()) { color.bg = 49; color.bold = false; }
                if (wasSpecial)             // 색이 바뀌면 한 덩어리가 끝남 (같은 색을 다시 정해도 새 칸)
                    endSpecialRun();
            } else if ((cmd == 'J' || cmd == 'K') && color.bg != 40) {
                colorErrors.insert(string("[바탕색] 검은 바탕이 아닐 때 지움: \\x1b[") + params + cmd);
            } else if (cmd == 'H') {
                endSpecialRun();
            }
            i = end;
            continue;
        }
        if (c == '\n') {
            endSpecialRun();
            continue;
        }
        if (c < 0x20)
            continue;
        if ((c & 0xc0) != 0x80 && color.bg != 40 && color.bg != 41)
            colorErrors.insert("[바탕색] 검은 바탕이 아닌 글자 (바탕 " + to_string(color.bg) + "): " +
                               stripAnsi(out.substr(i, 60)));
        if (color.bg == 41 || color.bold)
            color.run += (char)c;
    }
}

void flushCaptured()
{
    checkColors(captured.str());
    analyze(captured.str());
    captured.str("");
    captured.clear();
}

// 실제 run() 처럼 매 턴 화면을 그리며 진행 (키는 퍼징 또는 봇)
void playWithRender(unsigned seed, bool fuzzing, int maxSteps)
{
    fuzzMode = fuzzing;
    ctx = Ctx::None;
    Game g(seed, screenKey);
    G = &g;
    if (fuzzing)
        g.player.hp = g.player.maxHp = 400;
    int idle = 0;
    for (int step = 0; step < maxSteps && g.running; step++) {
        g.dungeon.updateFov(g.player.pos, g.player.sightRadius());
        g.render();
        int key = fuzzing ? randomFuzzKey() : (idle >= 3 ? '.' : decide(g));
        if (g.handlePlayerTurn(key)) {
            g.endTurn();
            idle = 0;
        } else {
            idle++;
            ctx = Ctx::None;
        }
        if (fuzzing && g.dungeon.at(g.player.pos) == Tile::Stairs && fuzzRng() % 3 == 0) {
            ctx = Ctx::None;
            if (g.handlePlayerTurn('>'))
                g.endTurn();
        }
        flushCaptured();
    }
    if (!g.running && !g.quit) {
        showEndingWithEnter(g);
        flushCaptured();
    }
}

// 숫자·이름이 가장 길어지는 상태의 게임 화면과 메뉴
void extremeState()
{
    fuzzMode = true;
    Game g(4294967295u, screenKey);
    G = &g;
    Player& p = g.player;
    p.maxHp = 99;
    p.hp = 99;
    p.level = 20;
    p.exp = 199;
    p.gold = 99999;
    p.attack = 60;
    p.defense = 60;
    p.weaponGrade = MAX_GRADE;
    p.armorGrade = MAX_GRADE;
    p.trainedAttack = 30;
    p.trainedDefense = 30;
    p.slotCount = 4;
    p.abilities = {Ability{AbilityType::NightVision, 2}, Ability{AbilityType::Regen, 2},
                   Ability{AbilityType::Agility, 2}, Ability{AbilityType::Throw, 2}};
    p.throwCooldown = 4;
    for (int i = 0; i < BAG_SIZE; i++)
        p.bag.push_back(i % 2 ? ItemType::TeleportScroll : ItemType::MapScroll);
    g.turn = 99999;
    g.floorTurn = 0;
    g.render();
    g.spawnStalker();
    g.render();
    flushCaptured();

    // 길어질 수 있는 메시지들
    g.log("치명타! 그림자 군주에게 999 피해.");
    g.equip(p.weaponGrade, MAX_GRADE, WEAPON_NAMES);
    g.items.push_back(Item{ItemType::TeleportScroll, p.pos, 0, AbilityType::None});
    g.pickUpItem();
    g.render();
    p.exp = 0;                                      // 아래 처치로 레벨이 오르지 않게
    unique_ptr<Monster> archer(new Archer());
    archer->pos = p.pos;
    for (int i = 0; i < 40; i++) {
        g.items.clear();
        g.onMonsterKilled(*archer);
    }
    g.absorbEssence(AbilityType::Strength);         // 슬롯 4칸이 가득 → 교체 메뉴 (fuzz 키)
    g.absorbEssence(AbilityType::NightVision);
    g.render();
    g.openBag();
    g.shop();
    showEndingWithEnter(g);
    g.cleared = true;
    showEndingWithEnter(g);
    p.throwCooldown = 0;
    p.abilities[3] = Ability{AbilityType::Throw, 2};
    g.throwAttack();
    g.render();
    flushCaptured();
}

// 시작 메뉴·도움말·기록·시드 입력: readKey 가 표준 입력을 읽으므로 키를 파일로 넣는다
void menus(const string& dir)
{
    string records = dir + "/rogu_records.txt";
    {
        ofstream out(records.c_str());
        out << "CLEAR 5 99999 99999 99 4294967295\n";
        out << "DEAD 4 1234 567 12 1733630000\n";
        out << "DEAD 1 30 0 1 1\n";
    }
    string keys = dir + "/keys.txt";
    {
        ofstream out(keys.c_str());
        out << "3x2x1" << "123456789" << "\x7f" << "9\n" << "?x" << "qy" << "4";
    }
    if (chdir(dir.c_str()) != 0 || freopen(keys.c_str(), "r", stdin) == nullptr) {
        cerr << "메뉴 검사 준비 실패\n";
        exit(1);
    }
    mainMenu();
    flushCaptured();
}

int main()
{
    streambuf* original = cout.rdbuf(captured.rdbuf());

    for (unsigned seed = 1; seed <= 15; seed++)
        playWithRender(seed, true, 3000);
    for (unsigned seed = 1; seed <= 40; seed++)
        playWithRender(seed, false, 6000);
    extremeState();

    string dirTemplate = string(getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp") + "/rogu-screen-XXXXXX";
    vector<char> buf(dirTemplate.begin(), dirTemplate.end());
    buf.push_back('\0');
    const char* dir = mkdtemp(buf.data());
    if (dir == nullptr) {
        cout.rdbuf(original);
        cout << "임시 폴더를 만들 수 없음\n";
        return 1;
    }
    menus(dir);
    remove((string(dir) + "/rogu_records.txt").c_str());
    remove((string(dir) + "/keys.txt").c_str());
    rmdir(dir);

    cout.rdbuf(original);
    int failures = 0;
    for (const string& s : stats.wideLines) {
        if (failures < 40)
            cout << "[폭 초과] " << s << "\n";
        failures++;
    }
    for (const string& s : colorErrors) {
        cout << s << "\n";
        failures++;
    }
    for (const char* special : {"W", "B", "추적자 출현! 도망쳐!"}) {
        if (specialSeen[special] == 0) {
            cout << "[색 검사가 안 거친 글자] " << special << "\n";
            failures++;
        }
    }
    for (const string& s : stats.tallScreens) {
        cout << "[줄 수 초과] 첫 줄: " << s << "\n";
        failures++;
    }
    const char* required[] = {"== ROGU ==", "== 도움말 ==", "== 기록 (상위 5개) ==", "== 새 게임 ==", "== 상점 ==",
                              "== 가방 ==", "== 능력 슬롯이 가득 찼다 ==", "== 게임 오버 ==", "== 클리어! ==",
                              "추적자 출현"};
    for (const char* title : required) {
        if (stats.titles.count(title) == 0) {
            cout << "[안 거친 화면] " << title << "\n";
            failures++;
        }
    }
    cout << "줄 " << stats.lines << "개, 가장 넓은 줄 " << stats.maxCols << "칸, 화면당 줄바꿈 최대 "
         << stats.maxNewlines << "\n";
    cout << "색 검사: 추적자 " << specialSeen["W"] << "번·보스 " << specialSeen["B"] << "번·경고 문구 "
         << specialSeen["추적자 출현! 도망쳐!"] << "번 그림, 문제 " << colorErrors.size() << "종류\n";
    cout << "화면 크기 검사(" << MAX_COLS << "칸·줄바꿈 " << MAX_NEWLINES << "), 실패 " << failures << "\n";
    return failures == 0 ? 0 : 1;
}
