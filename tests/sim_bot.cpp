// 개발용 검사
// 1) 퍼징: 무작위 키로 여러 판을 돌리며 게임 상태가 늘 올바른지(겹침·범위·HP 등) 확인한다
// 2) 봇: 단순한 규칙으로 끝까지 플레이해 클리어율·사망 층·레벨을 모아 밸런스를 가늠한다
// 사용: ./sim_bot [봇 판 수]   (기본 200)
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <queue>
#include <random>
#include <sstream>
#include <string>
#include <vector>
#include <cerrno>
#include <csignal>
#include <termios.h>
#include <unistd.h>

#ifndef ROGU_SRC
#define ROGU_SRC "../rogu.cpp"
#endif
#define private public
#define protected public
#define main rogu_main
#include ROGU_SRC
#undef main
#undef private
#undef protected

// ---------------- 메뉴 응답 (Game 의 input 함수로 끼운다) ----------------

enum class Ctx { None, Shop, Bag, Throw };
static Game* G = nullptr;
static Ctx ctx = Ctx::None;
static int bagChoice = 0;
static int throwKey = 0;
static bool fuzzMode = false;
static mt19937 fuzzRng(12345);

int randomFuzzKey()
{
    static const char keys[] = "wasdwasdwasd>if.0123456789qyn?h xe";
    int r = (int)(fuzzRng() % (sizeof(keys) - 1 + 4));
    if (r >= (int)sizeof(keys) - 1)
        return KEY_UP + (r - ((int)sizeof(keys) - 1));
    return keys[r];
}

int potionCount(const Player& p) { return (int)count(p.bag.begin(), p.bag.end(), ItemType::Potion); }

int menuResponder()
{
    if (fuzzMode)
        return randomFuzzKey();
    Player& p = G->player;
    switch (ctx) {
    case Ctx::Shop: {
        int atkPrice = 15 + 5 * p.trainedAttack;
        int defPrice = 15 + 5 * p.trainedDefense;
        bool bagRoom = (int)p.bag.size() < BAG_SIZE;
        if (potionCount(p) < 2 && p.gold >= 10 && bagRoom)
            return '1';
        if (p.gold >= atkPrice && p.trainedAttack <= p.trainedDefense)
            return '2';
        if (p.gold >= defPrice)
            return '3';
        if (p.gold >= atkPrice)
            return '2';
        if (potionCount(p) < 4 && p.gold >= 10 && bagRoom)
            return '1';
        ctx = Ctx::None;
        return '0';
    }
    case Ctx::Bag:
        ctx = Ctx::None;
        return '1' + bagChoice;
    case Ctx::Throw:
        ctx = Ctx::None;
        return throwKey;
    default:
        return '0';                     // 슬롯 교체 메뉴(새 능력 버림) 등
    }
}

// ---------------- 봇 ----------------

const char DIR_KEYS[4] = {'w', 's', 'a', 'd'};     // DIRS 순서

bool isStalker(const Monster* m) { return dynamic_cast<const Stalker*>(m) != nullptr; }

// 플레이어에서 BFS: isGoal 을 만족하는 가장 가까운 칸으로 가는 첫 걸음 방향 (없으면 -1).
// 본 적 있는 걸을 수 있는 칸만 지나가고, 몬스터 칸은 목표일 때만 들어간다
template <typename GoalFn>
int firstStepTo(Game& g, GoalFn isGoal)
{
    Pos start = g.player.pos;
    vector<vector<int>> firstDir(MAP_H, vector<int>(MAP_W, -2));
    queue<Pos> q;
    firstDir[start.y][start.x] = -1;
    q.push(start);
    while (!q.empty()) {
        Pos cur = q.front();
        q.pop();
        if (cur != start && isGoal(cur))
            return firstDir[cur.y][cur.x];
        for (int i = 0; i < 4; i++) {
            Pos n = cur + DIRS[i];
            if (!g.dungeon.isWalkable(n) || !g.dungeon.isSeen(n) || firstDir[n.y][n.x] != -2)
                continue;
            Monster* m = g.monsterAt(n);
            if (m != nullptr && isStalker(m) && !isGoal(n))
                continue;                   // 다른 몬스터는 길을 막지 않는다 (부딪히면 공격)
            firstDir[n.y][n.x] = (cur == start) ? i : firstDir[cur.y][cur.x];
            q.push(n);
        }
    }
    return -1;
}

bool isFrontier(Game& g, Pos p)
{
    if (!g.dungeon.isWalkable(p))
        return false;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            Pos n{p.x + dx, p.y + dy};
            if (g.dungeon.inBounds(n) && !g.dungeon.isSeen(n))
                return true;
        }
    return false;
}

int decide(Game& g)
{
    Player& p = g.player;
    // 1. HP 40% 미만이면 포션
    if (p.getHp() * 10 < p.getMaxHp() * 4) {
        for (int i = 0; i < (int)p.bag.size(); i++) {
            if (p.bag[i] == ItemType::Potion) {
                bagChoice = i;
                ctx = Ctx::Bag;
                return 'i';
            }
        }
    }
    bool stairsKnown = false;
    for (int y = 0; y < MAP_H && !stairsKnown; y++)
        for (int x = 0; x < MAP_W && !stairsKnown; x++)
            stairsKnown = g.dungeon.isSeen(Pos{x, y}) && g.dungeon.at(Pos{x, y}) == Tile::Stairs;
    bool flee = g.stalkerPresent() || (g.floorLimit() > 0 && g.floorTurn > g.floorLimit() - 25) ||
                (stairsKnown && g.floorLimit() > 0 && g.floorTurn > g.floorLimit() * 6 / 10);
    // 2. 붙어 있는 몬스터 공격 (추적자는 피함)
    {
        for (int i = 0; i < 4; i++) {
            Monster* m = g.monsterAt(p.pos + DIRS[i]);
            if (m != nullptr && !isStalker(m))
                return DIR_KEYS[i];
        }
    }
    // 3. 투척
    if (p.abilityLevel(AbilityType::Throw) > 0 && p.throwCooldown == 0) {
        for (int i = 0; i < 4; i++) {
            Pos c = p.pos;
            for (int s = 0; s < THROW_RANGE; s++) {
                c = c + DIRS[i];
                if (!g.dungeon.isWalkable(c))
                    break;
                Monster* m = g.monsterAt(c);
                if (m != nullptr) {
                    if (!isStalker(m) && g.dungeon.isVisible(c)) {
                        throwKey = DIR_KEYS[i];
                        ctx = Ctx::Throw;
                        return 'f';
                    }
                    break;
                }
            }
        }
    }
    // 4. 어디로 갈지
    bool onStairs = g.dungeon.at(p.pos) == Tile::Stairs;
    auto isStairs = [&](Pos c) { return g.dungeon.at(c) == Tile::Stairs; };
    auto isItem = [&](Pos c) {             // 주울 수 없는 아이템(가방이 가득 찼을 때 포션·두루마리)은 목표에서 뺀다
        int idx = g.itemAt(c);
        if (idx < 0 || !g.dungeon.isSeen(c) || c == p.pos)
            return false;
        ItemType t = g.items[idx].type;
        bool bagItem = t == ItemType::Potion || t == ItemType::TeleportScroll || t == ItemType::MapScroll;
        return !(bagItem && (int)p.bag.size() >= BAG_SIZE);
    };
    auto isFront = [&](Pos c) { return isFrontier(g, c); };
    auto isEnemy = [&](Pos c) {
        Monster* m = g.monsterAt(c);
        if (m == nullptr || isStalker(m))
            return false;
        // 도망치는 고블린(HP 30% 이하)은 같은 속도라 쫓아가도 잡히지 않는다 → 목표에서 뺀다 (붙어 있으면 위 2번에서 공격).
        // 12-08 이전 봇은 이걸 끝까지 쫓다가 추적자를 만나 B2 층의 46% 에서 추적자가 나왔음
        if (dynamic_cast<Goblin*>(m) != nullptr && m->getHp() * 10 <= m->getMaxHp() * 3)
            return false;
        // 보이거나 이미 깨어 있는 몬스터 (보였다 안 보였다 하며 목표가 바뀌어 제자리걸음하는 것 방지)
        return g.dungeon.isVisible(c) || m->awake;
    };

    int dir = -1;
    if (flee) {
        if (onStairs) {
            ctx = Ctx::Shop;
            return '>';
        }
        dir = firstStepTo(g, isStairs);
        if (dir < 0)
            dir = firstStepTo(g, isFront);
    } else {
        dir = firstStepTo(g, isEnemy);
        if (dir < 0)
            dir = firstStepTo(g, isItem);
        if (dir < 0)
            dir = firstStepTo(g, isFront);
        if (dir < 0) {
            if (onStairs) {
                ctx = Ctx::Shop;
                return '>';
            }
            dir = firstStepTo(g, isStairs);
        }
    }
    return dir >= 0 ? DIR_KEYS[dir] : '.';
}

// ---------------- 상태 검사 (퍼징) ----------------

string checkState(Game& g)
{
    Player& p = g.player;
    if (p.getHp() < 0 || p.getHp() > p.getMaxHp())
        return "HP 범위 밖";
    if (!g.dungeon.isWalkable(p.pos))
        return "플레이어가 벽 안";
    if ((int)p.bag.size() > BAG_SIZE)
        return "가방 초과";
    if ((int)p.abilities.size() > p.slotCount)
        return "능력 슬롯 초과";
    for (const Ability& a : p.abilities)
        if (a.level < 1 || a.level > MAX_ABILITY_LEVEL)
            return "능력 단계 범위 밖";
    for (size_t i = 0; i < g.monsters.size(); i++) {
        const Monster& m = *g.monsters[i];
        if (m.isDead())
            continue;
        if (!g.dungeon.isWalkable(m.pos))
            return m.getName() + " 가 벽 안";
        if (m.pos == p.pos)
            return m.getName() + " 가 플레이어와 같은 칸";
        for (size_t j = i + 1; j < g.monsters.size(); j++)
            if (!g.monsters[j]->isDead() && g.monsters[j]->pos == m.pos)
                return "몬스터 두 마리가 같은 칸";
    }
    for (const Item& it : g.items)
        if (!g.dungeon.isWalkable(it.pos))
            return "아이템이 벽 안";
    if (!g.summoned.empty())
        return "소환 대기열이 비워지지 않음";
    return "";
}

// ---------------- 실행 ----------------

struct Outcome {
    bool cleared;
    int depth;
    int turn;
    int level;
    int abilities;
    string killer;
};

string lastAttacker(const Game& g)
{
    for (int i = (int)g.messages.size() - 1; i >= 0; i--) {
        const string& m = g.messages[i];
        size_t pos = m.find("의 공격");
        if (pos == string::npos)
            pos = m.find("의 일격");
        if (pos != string::npos) {
            string name = m.substr(0, pos);
            size_t bang = name.rfind("! ");
            return bang == string::npos ? name : name.substr(bang + 2);
        }
    }
    return "?";
}

Outcome playBot(unsigned seed)
{
    fuzzMode = false;
    ctx = Ctx::None;
    Game g(seed, menuResponder);
    G = &g;
    int idle = 0;
    while (g.running && g.turn < 6000) {
        g.dungeon.updateFov(g.player.pos, g.player.sightRadius());
        int key = (idle >= 3) ? '.' : decide(g);
        if (g.handlePlayerTurn(key)) {
            g.endTurn();
            idle = 0;
        } else {
            idle++;
            ctx = Ctx::None;
        }
    }
    return Outcome{g.cleared, g.depth, g.turn, g.player.level, (int)g.player.abilities.size(),
                   g.player.isDead() ? lastAttacker(g) : (g.cleared ? "" : "시간 초과")};
}

int fuzz(unsigned seed, int keys)
{
    fuzzMode = true;
    Game g(seed, menuResponder);
    G = &g;
    g.player.hp = g.player.maxHp = 400;     // 오래 살아남아 여러 층·메뉴를 거치게
    for (int i = 0; i < keys && g.running; i++) {
        g.dungeon.updateFov(g.player.pos, g.player.sightRadius());
        int key = randomFuzzKey();
        if (fuzzRng() % 3 == 0) {          // 무작위로 걷기만 하면 아이템에 거의 안 닿아 가방·두루마리를 못 거침 → 가끔 아이템 쪽으로
            int dir = firstStepTo(g, [&](Pos c) { return g.itemAt(c) >= 0; });
            if (dir >= 0)
                key = DIR_KEYS[dir];
        }
        if (g.handlePlayerTurn(key))
            g.endTurn();
        if (g.dungeon.at(g.player.pos) == Tile::Stairs && fuzzRng() % 3 == 0 && g.handlePlayerTurn('>'))
            g.endTurn();
        string bad = checkState(g);
        if (!bad.empty()) {
            cerr << "[퍼징 실패] seed " << seed << " 키 " << i << ": " << bad << "\n";
            return 1;
        }
    }
    return 0;
}

#ifndef SIM_NO_MAIN     // 다른 추적용 프로그램이 이 파일을 포함할 때는 main 을 빼도록
int main(int argc, char* argv[])
{
    int games = (argc > 1) ? atoi(argv[1]) : 200;
    streambuf* original = cout.rdbuf();
    cout.rdbuf(nullptr);                    // 게임 화면 출력 버리기

    int fuzzFail = 0;
    for (unsigned seed = 1; seed <= 60; seed++)
        fuzzFail += fuzz(seed, 4000);

    int clears = 0;
    map<int, int> deathDepth;
    map<string, int> killers;
    long long turnSum = 0, levelSum = 0, abilitySum = 0;
    for (int i = 1; i <= games; i++) {
        Outcome o = playBot((unsigned)i);
        if (o.cleared)
            clears++;
        else {
            deathDepth[o.depth]++;
            killers[o.killer]++;
        }
        turnSum += o.turn;
        levelSum += o.level;
        abilitySum += o.abilities;
    }

    cout.rdbuf(original);
    cout.clear();
    cout << "퍼징 60판 x 4000키: 실패 " << fuzzFail << "\n";
    cout << "봇 " << games << "판: 클리어 " << clears << " (" << clears * 100 / max(1, games) << "%)"
         << ", 평균 턴 " << turnSum / max(1, games) << ", 평균 최종 레벨 " << fixed << setprecision(1)
         << (double)levelSum / max(1, games) << ", 평균 능력 수 " << (double)abilitySum / max(1, games) << "\n";
    cout << "사망 층:";
    for (const auto& kv : deathDepth)
        cout << " B" << kv.first << "=" << kv.second;
    cout << "\n사망 원인:";
    for (const auto& kv : killers)
        cout << " " << kv.first << "=" << kv.second;
    cout << "\n";
    cout << "봇·퍼징 검사, 실패 " << fuzzFail << "\n";
    return fuzzFail == 0 ? 0 : 1;
}
#endif
