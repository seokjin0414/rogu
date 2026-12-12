// 개발용 검사: 게임 규칙(레벨업·전투·몬스터 이동)을 직접 호출해 확인한다.
// private 멤버를 보려고 표준 헤더를 먼저 넣은 뒤 private/protected 를 public 으로 바꿔 rogu.cpp 를 포함한다
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <iostream>
#include <memory>
#include <queue>
#include <random>
#include <set>
#include <string>
#include <vector>
#include <cerrno>
#include <cstring>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <util.h>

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

static int failures = 0;

#define CHECK(cond, msg)                                       \
    do {                                                       \
        if (!(cond)) {                                         \
            cerr << "[실패] " << msg << " (" #cond ")\n";      \
            failures++;                                        \
        }                                                      \
    } while (0)

int quitKey() { return 'q'; }

// 거리 dist 인 빈 바닥 칸 하나 (없으면 -1,-1)
Pos cellAtDistance(Game& g, int dist, bool needFartherNeighbor)
{
    for (int y = 0; y < MAP_H; y++) {
        for (int x = 0; x < MAP_W; x++) {
            Pos p{x, y};
            if (g.playerDist[y][x] != dist || !g.isFree(p))
                continue;
            if (!needFartherNeighbor)
                return p;
            for (const Pos& d : DIRS) {
                Pos n = p + d;
                if (g.isFree(n) && g.playerDist[n.y][n.x] == dist + 1)
                    return p;
            }
        }
    }
    return Pos{-1, -1};
}

void testLevelUp()
{
    Player p;
    CHECK(p.gainExp(9) == 0 && p.level == 1, "경험치 9 로는 레벨 유지");
    CHECK(p.gainExp(1) == 1 && p.level == 2 && p.exp == 0, "경험치 10 이면 Lv2");
    CHECK(p.getMaxHp() == 25 && p.getHp() == 25, "Lv2 최대 HP 25, 전부 회복");
    CHECK(p.getAttack() == 4 && p.getDefense() == 2, "Lv2 공격 4, 방어 2 (짝수 레벨 방어 +1)");
    CHECK(p.gainExp(25) == 1 && p.level == 3 && p.exp == 5, "Lv2 에서 25 얻으면 Lv3, 남은 경험치 5");
    CHECK(p.getDefense() == 2, "Lv3(홀수) 은 방어 그대로");
    CHECK(p.gainExp(100) == 2 && p.level == 5, "한 번에 여러 레벨 (30+40=70, 남은 30)");
}

void testDamage()
{
    Game g(1, quitKey);
    set<int> seen;
    int crits = 0;
    const int N = 4000;
    for (int i = 0; i < N; i++) {
        Slime s;                        // 방어 1, HP 8
        s.hp = 100;
        g.attack(g.player, s);          // 플레이어 공격 3 → 기본 2, +0~1, 치명타 2배
        int dealt = 100 - s.hp;
        seen.insert(dealt);
        if (dealt >= 4)
            crits++;
    }
    CHECK(seen == set<int>({2, 3, 4, 6}), "공격 3 vs 방어 1 피해는 2·3·4·6 만");
    CHECK(crits > N * 5 / 100 && crits < N * 15 / 100, "치명타 약 10%");

    set<int> low;
    for (int i = 0; i < 1000; i++) {
        Slime s;
        s.hp = 100;
        s.defense = 50;                 // 방어가 공격보다 훨씬 높아도
        g.attack(g.player, s);
        low.insert(100 - s.hp);
    }
    CHECK(*low.begin() == 1, "최소 피해 1");
}

void testKillGivesExp()
{
    Game g(1, quitKey);
    Goblin gob;
    gob.hp = 1;
    g.attack(g.player, gob);
    CHECK(gob.isDead() && g.player.exp == 5, "고블린 처치 시 경험치 5");
}

void testChaseAndFlee()
{
    int checked = 0;
    for (unsigned seed = 1; seed <= 200; seed++) {
        Game g(seed, quitKey);
        g.monsters.clear();
        g.playerDist = g.dungeon.distanceMap(g.player.pos);
        Pos p = cellAtDistance(g, 5, false);
        if (p.x < 0)
            continue;
        Goblin* gob = new Goblin();
        gob->pos = p;
        gob->awake = true;
        g.monsters.push_back(unique_ptr<Monster>(gob));
        g.chase(*gob);
        CHECK(g.playerDist[gob->pos.y][gob->pos.x] == 4, "추적하면 거리 5 → 4 (seed " << seed << ")");

        Pos q = cellAtDistance(g, 3, true);
        if (q.x >= 0) {
            gob->pos = q;
            g.flee(*gob);
            CHECK(g.playerDist[gob->pos.y][gob->pos.x] == 4, "도망치면 거리 3 → 4 (seed " << seed << ")");
        }
        checked++;
    }
    CHECK(checked > 150, "추적 검사한 시드 수 " << checked);
}

void testMonsterWakesWithoutMoving()
{
    Game g(3, quitKey);
    g.monsters.clear();
    Goblin* s = new Goblin();          // 매 턴 움직이는 종류로 검사 (슬라임은 첫 행동이 원래 쉼)
    s->pos = g.player.pos + Pos{2, 0};
    if (!g.dungeon.isWalkable(s->pos))
        s->pos = g.player.pos + Pos{-2, 0};
    g.monsters.push_back(unique_ptr<Monster>(s));
    g.dungeon.updateFov(g.player.pos, g.player.sightRadius());
    Pos before = s->pos;
    g.monstersTurn();
    CHECK(s->awake, "보이는 몬스터는 깨어남");
    CHECK(s->pos == before, "깨어난 턴에는 움직이지 않음");
}

void testPlayerDeathEndsGame()
{
    Game g(5, quitKey);
    g.monsters.clear();
    Ogre* o = new Ogre();
    o->pos = g.player.pos + Pos{1, 0};
    if (!g.dungeon.isWalkable(o->pos))
        o->pos = g.player.pos + Pos{-1, 0};
    o->awake = true;
    g.monsters.push_back(unique_ptr<Monster>(o));
    for (int i = 0; i < 200 && g.running; i++)
        g.endTurn();                    // 플레이어는 가만히, 오우거가 2턴에 한 번 공격
    CHECK(g.player.isDead() && !g.running, "HP 0 이면 게임 종료");
}

// 정해 둔 키를 차례로 돌려주는 입력 함수 (다 쓰면 'q')
static deque<int> scripted;
int scriptedKey()
{
    if (scripted.empty())
        return 'q';
    int k = scripted.front();
    scripted.pop_front();
    return k;
}

// 플레이어 옆 걸을 수 있는 방향 하나 (몬스터·아이템이 없도록 비운 뒤 사용)
Pos openDirection(Game& g)
{
    for (const Pos& d : DIRS)
        if (g.dungeon.at(g.player.pos + d) == Tile::Floor)
            return d;
    return Pos{0, 0};
}

void testItems()
{
    Game g(11, scriptedKey);
    g.monsters.clear();
    g.items.clear();
    Pos d = openDirection(g);
    CHECK(d != Pos({0, 0}), "시작 위치 옆에 바닥이 있음");

    g.items.push_back(Item{ItemType::Gold, g.player.pos + d, 7, AbilityType::None});
    g.tryMove(d);
    CHECK(g.player.gold == 7 && g.items.empty(), "금화 7 줍기");

    g.player.bag.assign(BAG_SIZE, ItemType::Potion);
    g.tryMove(Pos{-d.x, -d.y});
    g.items.push_back(Item{ItemType::Potion, g.player.pos + d, 0, AbilityType::None});
    g.tryMove(d);
    CHECK((int)g.player.bag.size() == BAG_SIZE && g.items.size() == 1, "가방이 가득 차면 바닥에 남음");
    g.player.bag.clear();
    g.items.clear();

    int baseAttack = g.player.getAttack();
    g.tryMove(Pos{-d.x, -d.y});
    g.items.push_back(Item{ItemType::Weapon, g.player.pos + d, 3, AbilityType::None});
    g.tryMove(d);
    CHECK(g.player.weaponGrade == 3 && g.player.getAttack() == baseAttack + 3, "더 좋은 무기는 장착, 공격 +3");
    g.tryMove(Pos{-d.x, -d.y});
    g.items.push_back(Item{ItemType::Weapon, g.player.pos + d, 2, AbilityType::None});
    g.tryMove(d);
    CHECK(g.player.weaponGrade == 3 && g.player.gold == 7 + 10, "약한 무기는 등급 × 5 금화로");

    g.player.bag = {ItemType::Potion};
    g.player.hp = 3;
    scripted = {'x'};
    CHECK(!g.openBag() && g.player.bag.size() == 1, "가방에서 다른 키는 취소, 턴 안 씀");
    scripted = {'1'};
    CHECK(g.openBag() && g.player.bag.empty() && g.player.getHp() == 3 + POTION_HEAL, "포션 사용 HP +15, 턴 씀");
    g.player.bag = {ItemType::Potion};
    scripted = {'1'};
    g.openBag();
    CHECK(g.player.getHp() == g.player.getMaxHp(), "포션 회복은 최대 HP 를 넘지 않음");
}

void testShop()
{
    Game g(12, scriptedKey);
    g.player.gold = 100;
    g.player.bag.clear();
    scripted = {'2', '2', '3', '4', '4', '1', '2', '9', '0'};
    g.shop();
    CHECK(g.player.trainedAttack == 2, "무기 훈련 2번 (15G, 20G)");
    CHECK(g.player.trainedDefense == 1, "방어 훈련 1번 (15G)");
    CHECK(g.player.slotCount == 4, "정수 주머니로 슬롯 4칸 (40G), 두 번째는 막힘");
    CHECK(g.player.bag.size() == 1, "포션 1개 (10G)");
    CHECK(g.player.gold == 0, "100G 를 모두 씀, 금화 부족이면 못 삼");
    CHECK(scripted.empty(), "0 을 누를 때까지 상점에 머묾");

    g.player.gold = 50;
    g.player.bag.assign(BAG_SIZE, ItemType::Potion);
    scripted = {'1', '0'};
    g.shop();
    CHECK(g.player.gold == 50 && (int)g.player.bag.size() == BAG_SIZE, "가방이 가득 차면 포션을 못 사고 금화도 그대로");
}

// 계단을 내려간 턴은 새 층의 체류 시간에 들어가지 않는다: B2 도착 직후 남은 턴 220, 220번째 행동에 추적자 등장
void testFloorTimerAfterDescend()
{
    Game g(21, scriptedKey);
    g.monsters.clear();
    for (int y = 0; y < MAP_H; y++)
        for (int x = 0; x < MAP_W; x++)
            if (g.dungeon.at(Pos{x, y}) == Tile::Stairs)
                g.player.pos = Pos{x, y};
    scripted = {'0'};                           // 상점은 바로 나감
    CHECK(g.handlePlayerTurn('>'), "계단에서 > 는 턴을 씀");
    g.endTurn();
    CHECK(g.depth == 2 && g.floorLimit() - g.floorTurn == 220, "B2 도착 직후 추적자까지 220턴 (남은 턴 "
                                                                   << g.floorLimit() - g.floorTurn << ")");
    g.monsters.clear();
    g.player.hp = g.player.maxHp = 1000;
    auto stalkerCount = [&]() {
        int n = 0;
        for (const auto& m : g.monsters)
            n += dynamic_cast<const Stalker*>(m.get()) != nullptr;
        return n;
    };
    for (int i = 0; i < 219; i++) {
        g.handlePlayerTurn('.');
        g.endTurn();
    }
    CHECK(stalkerCount() == 0, "219번째 행동까지는 추적자 없음");
    g.handlePlayerTurn('.');
    g.endTurn();
    CHECK(stalkerCount() == 1, "220번째 행동에 추적자 등장");
}

// 두루마리: 순간이동은 시작 방 밖의 빈 바닥으로 옮기고, 지도는 층의 모든 바닥·계단을 본 칸으로 만든다. 둘 다 턴을 쓴다
void testScrolls()
{
    for (unsigned seed = 1; seed <= 100; seed++) {
        Game g(seed, scriptedKey);
        g.player.bag = {ItemType::TeleportScroll};
        Pos before = g.player.pos;
        scripted = {'1'};
        bool used = g.openBag();
        Pos p = g.player.pos;
        const Room& start = g.dungeon.getRooms()[0];
        bool nearStart = p.x >= start.x - 1 && p.x <= start.x + start.w && p.y >= start.y - 1 && p.y <= start.y + start.h;
        CHECK(used && g.player.bag.empty(), "순간이동 두루마리를 쓰면 턴을 쓰고 가방에서 빠짐 (seed " << seed << ")");
        CHECK(p != before && g.dungeon.at(p) == Tile::Floor && !nearStart && g.monsterAt(p) == nullptr && g.itemAt(p) < 0,
              "순간이동은 시작 방 밖의 빈 바닥으로 (seed " << seed << ")");
    }
    for (unsigned seed = 1; seed <= 100; seed++) {
        Game g(seed, scriptedKey);
        g.player.bag = {ItemType::Potion, ItemType::MapScroll};
        scripted = {'2'};
        bool used = g.openBag();
        int unseen = 0;
        for (int y = 0; y < MAP_H; y++)
            for (int x = 0; x < MAP_W; x++)
                if (g.dungeon.isWalkable(Pos{x, y}) && !g.dungeon.isSeen(Pos{x, y}))
                    unseen++;
        CHECK(used && g.player.bag.size() == 1 && g.player.bag[0] == ItemType::Potion,
              "지도 두루마리(2번)를 쓰면 그것만 빠짐 (seed " << seed << ")");
        CHECK(unseen == 0, "지도 두루마리를 쓰면 걸을 수 있는 칸을 모두 봄, 못 본 칸 " << unseen << " (seed " << seed << ")");
    }
}

void testSpawnedItems()
{
    for (unsigned seed = 1; seed <= 300; seed++) {
        Game g(seed, quitKey);
        CHECK(g.items.size() == 8, "층마다 아이템 8개 (seed " << seed << ")");
        set<pair<int, int>> cells;
        const Room& start = g.dungeon.getRooms()[0];
        for (const Item& it : g.items) {
            CHECK(g.dungeon.at(it.pos) == Tile::Floor, "아이템은 바닥에만 (seed " << seed << ")");
            CHECK(cells.insert({it.pos.x, it.pos.y}).second, "아이템끼리 겹치지 않음 (seed " << seed << ")");
            bool inStart = it.pos.x >= start.x && it.pos.x < start.x + start.w && it.pos.y >= start.y &&
                           it.pos.y < start.y + start.h;
            CHECK(!inStart, "시작 방에는 아이템 없음 (seed " << seed << ")");
            CHECK(g.monsterAt(it.pos) == nullptr, "몬스터와 같은 칸에 놓이지 않음 (seed " << seed << ")");
        }
    }
}

void testDescendVisitsShop()
{
    Game g(13, scriptedKey);
    g.monsters.clear();
    g.dungeon.setTile(g.player.pos, Tile::Stairs);
    scripted = {'0'};
    CHECK(g.descend() && g.depth == 2 && scripted.empty(), "계단에서 > 누르면 상점(0 으로 나감) 뒤 B2");
}

void testAbsorb()
{
    typedef Player::AbsorbResult R;
    Player p;
    CHECK(p.absorb(AbilityType::NightVision) == R::Learned && p.sightRadius() == BASE_SIGHT + 2, "야간 시야 1단계 +2");
    CHECK(p.absorb(AbilityType::NightVision) == R::Upgraded && p.sightRadius() == BASE_SIGHT + 4, "중복 흡수는 2단계 +4");
    CHECK(p.absorb(AbilityType::NightVision) == R::AlreadyMax && p.abilities.size() == 1, "3번째는 최대 단계, 칸 그대로");
    int baseAttack = p.getAttack();
    CHECK(p.absorb(AbilityType::Strength) == R::Learned && p.getAttack() == baseAttack + 3, "괴력 1단계 공격 +3");
    CHECK(p.absorb(AbilityType::Agility) == R::Learned && p.dodgeChance() == 20, "민첩 1단계 회피 20%");
    CHECK(p.absorb(AbilityType::Regen) == R::SlotsFull && p.abilities.size() == 3, "슬롯 3칸이 차면 SlotsFull");
    p.slotCount = 4;
    CHECK(p.absorb(AbilityType::Regen) == R::Learned && p.regenInterval() == 8, "슬롯 4칸이면 4번째 흡수, 재생 8턴");
    CHECK(p.absorb(AbilityType::Strength) == R::Upgraded && p.getAttack() == baseAttack + 5, "괴력 2단계 공격 +5");
    CHECK(p.absorb(AbilityType::Agility) == R::Upgraded && p.dodgeChance() == 35, "민첩 2단계 회피 35%");
}

void testReplaceSlot()
{
    Game g(21, scriptedKey);
    g.player.abilities = {Ability{AbilityType::NightVision, 2}, Ability{AbilityType::Regen, 1},
                          Ability{AbilityType::Agility, 1}};
    scripted = {'0'};
    g.absorbEssence(AbilityType::Strength);
    CHECK(g.player.abilityLevel(AbilityType::Strength) == 0 && g.player.abilities.size() == 3, "0 이면 새 능력 버림");
    scripted = {'2'};
    g.absorbEssence(AbilityType::Strength);
    CHECK(g.player.abilities[1].type == AbilityType::Strength && g.player.abilities[1].level == 1 &&
              g.player.abilityLevel(AbilityType::Regen) == 0 && g.player.abilities[0].level == 2,
          "2 를 고르면 2번 칸만 괴력 1단계로 교체");
}

void testEssenceDropAndPickup()
{
    Game g(22, scriptedKey);
    g.monsters.clear();
    g.items.clear();
    Pos d = openDirection(g);
    Pos spot = g.player.pos + d;
    int drops = 0;
    const int N = 3000;
    for (int i = 0; i < N; i++) {
        Bat bat;
        bat.pos = spot;
        bat.hp = 1;
        g.attack(g.player, bat);
        int idx = g.itemAt(spot);
        if (idx >= 0) {
            CHECK(g.items[idx].type == ItemType::Essence && g.items[idx].ability == AbilityType::NightVision,
                  "박쥐 정수는 야간 시야");
            drops++;
            g.items.clear();
        }
    }
    CHECK(drops > N * 30 / 100 && drops < N * 40 / 100, "정수 드롭 약 35% (" << drops << "/" << N << ")");

    g.items.push_back(Item{ItemType::Essence, spot, 0, AbilityType::Regen});
    g.tryMove(d);
    CHECK(g.player.abilityLevel(AbilityType::Regen) == 1 && g.items.empty(), "정수를 밟으면 흡수되고 사라짐");
}

void testRegen()
{
    Game g(23, quitKey);
    g.monsters.clear();
    g.player.abilities = {Ability{AbilityType::Regen, 1}};
    g.player.hp = 5;
    g.turn = 0;
    for (int i = 0; i < 16; i++)
        g.endTurn();
    CHECK(g.player.getHp() == 7, "재생 1단계: 16턴에 HP +2");
    g.player.abilities[0].level = 2;
    g.turn = 0;
    for (int i = 0; i < 10; i++)
        g.endTurn();
    CHECK(g.player.getHp() == 9, "재생 2단계: 10턴에 HP +2");
}

void testThrow()
{
    Game g(24, scriptedKey);
    g.monsters.clear();
    g.items.clear();
    const char keys[4] = {'w', 's', 'a', 'd'};     // DIRS 순서와 같음
    int dirIndex = -1;
    for (int i = 0; i < 4 && dirIndex < 0; i++) {
        Pos far = g.player.pos + Pos{DIRS[i].x * 4, DIRS[i].y * 4};
        if (far.x >= 1 && far.x < MAP_W - 1 && far.y >= 1 && far.y < MAP_H - 1)
            dirIndex = i;
    }
    CHECK(dirIndex >= 0, "투척 검사용 방향 있음");
    Pos d = DIRS[dirIndex];
    for (int k = 1; k <= 3; k++)
        g.dungeon.setTile(g.player.pos + Pos{d.x * k, d.y * k}, Tile::Floor);
    Goblin* gob = new Goblin();
    gob->pos = g.player.pos + Pos{d.x * 3, d.y * 3};
    gob->hp = 100;
    g.monsters.push_back(unique_ptr<Monster>(gob));

    CHECK(!g.handlePlayerTurn('f'), "투척 능력이 없으면 턴 안 씀");
    g.player.abilities = {Ability{AbilityType::Throw, 1}};
    scripted = {keys[dirIndex]};
    CHECK(g.handlePlayerTurn('f') && gob->getHp() < 100 && gob->awake, "3칸 앞 고블린 명중");
    CHECK(g.player.throwCooldown == 4, "1단계 재사용 대기 4턴");
    CHECK(!g.handlePlayerTurn('f'), "대기 중에는 못 던짐");

    g.player.throwCooldown = 0;
    gob->hp = 100;
    g.dungeon.setTile(g.player.pos + Pos{d.x * 2, d.y * 2}, Tile::Wall);
    scripted = {keys[dirIndex]};
    CHECK(g.handlePlayerTurn('f') && gob->getHp() == 100, "벽 너머는 못 맞힘 (턴은 씀)");

    g.player.throwCooldown = 0;
    scripted = {'x'};
    CHECK(!g.handlePlayerTurn('f') && g.player.throwCooldown == 0, "방향 대신 다른 키는 취소, 대기 없음");
}

bool logHas(const Game& g, const string& part)
{
    for (const string& m : g.messages)
        if (m.find(part) != string::npos)
            return true;
    return false;
}

void testStalker()
{
    Game g(31, scriptedKey);
    CHECK(g.floorLimit() == 230, "B1 제한 230턴");
    g.depth = 4;
    CHECK(g.floorLimit() == 200, "B4 제한 200턴");
    g.depth = LAST_DEPTH;
    CHECK(g.floorLimit() == 0, "B5 는 제한 없음");
    g.depth = 1;

    g.monsters.clear();
    g.player.hp = 1000;                 // 검사 중 죽지 않게
    while (g.floorTurn < 230 - STALKER_WARNING - 1)
        g.endTurn();
    CHECK(!logHas(g, "깨어났다"), "경고 전에는 조용함");
    g.endTurn();
    CHECK(logHas(g, "깨어났다"), "200턴에 경고");
    while (g.floorTurn < 229)
        g.endTurn();
    CHECK(!g.stalkerPresent(), "229턴까지 추적자 없음");

    DistMap dist = g.dungeon.distanceMap(g.player.pos);
    int maxFree = -1;
    for (int y = 0; y < MAP_H; y++)
        for (int x = 0; x < MAP_W; x++)
            if (g.isFree(Pos{x, y}))
                maxFree = max(maxFree, dist[y][x]);
    g.floorTurn++;
    g.turn++;
    g.checkFloorTimer();
    CHECK(g.stalkerPresent() && g.monsters.size() == 1, "230턴에 추적자 1마리");
    if (g.monsters.empty())
        return;                         // 아래 검사는 추적자가 있어야 의미가 있다
    Monster& w = *g.monsters[0];
    CHECK(dist[w.pos.y][w.pos.x] == maxFree, "플레이어가 시작 방 근처면 층에서 가장 먼 빈칸에 등장");

    int before = dist[w.pos.y][w.pos.x];
    g.monstersTurn();
    CHECK(g.dungeon.distanceMap(g.player.pos)[w.pos.y][w.pos.x] == before - 1, "추적자는 매 턴 한 칸씩 다가옴");

    // 다가갈 수 있는 칸을 모두 잠든 슬라임으로 막아도 자리를 맞바꿔 지나온다
    {
        DistMap now = g.dungeon.distanceMap(g.player.pos);
        Pos from = w.pos;
        int fromDist = now[from.y][from.x];
        int blockers = 0;
        for (const Pos& d : DIRS) {
            Pos n = from + d;
            if (g.isFree(n) && now[n.y][n.x] == fromDist - 1) {
                unique_ptr<Monster> slime(new Slime());
                slime->pos = n;
                g.monsters.push_back(std::move(slime));
                blockers++;
            }
        }
        g.monstersTurn();
        bool swapped = false;
        for (const unique_ptr<Monster>& m : g.monsters)
            if (dynamic_cast<Slime*>(m.get()) != nullptr && m->pos == from)
                swapped = true;
        CHECK(blockers > 0 && now[w.pos.y][w.pos.x] == fromDist - 1 && swapped,
              "잠든 몬스터가 길을 막으면 추적자가 자리를 맞바꿔 한 칸 다가옴");
        bool overlap = false;
        for (size_t i = 0; i < g.monsters.size(); i++)
            for (size_t j = i + 1; j < g.monsters.size(); j++)
                if (g.monsters[i]->pos == g.monsters[j]->pos)
                    overlap = true;
        CHECK(!overlap, "자리를 맞바꾼 뒤에도 같은 칸에 두 마리가 없음");
        g.monsters.erase(remove_if(g.monsters.begin(), g.monsters.end(),
                                   [](const unique_ptr<Monster>& m) { return dynamic_cast<Slime*>(m.get()) != nullptr; }),
                         g.monsters.end());
    }

    int hp = w.getHp();
    g.attack(g.player, w);
    CHECK(w.getHp() == hp && logHas(g, "통하지 않는다"), "추적자는 피해를 받지 않음");

    g.player.hp = g.player.getMaxHp();
    w.pos = g.player.pos + openDirection(g);
    g.player.abilities = {Ability{AbilityType::Agility, 2}};   // 회피도 무시하는지
    g.monstersTurn();
    CHECK(g.player.getHp() == g.player.getMaxHp() - g.player.getMaxHp() / 2, "붙으면 최대 HP 절반 피해 (회피 무시)");

    g.dungeon.setTile(g.player.pos, Tile::Stairs);
    scripted = {'0'};
    g.descend();
    CHECK(!g.stalkerPresent(), "계단으로 내려가면 추적자에게서 벗어남");
    g.endTurn();
    CHECK(g.floorTurn == 0, "내려간 턴이 끝나면 새 층 체류 턴은 0 (내려간 턴은 새 층에 안 셈)");

    for (unsigned seed = 1; seed <= 100; seed++) {
        Game f(seed, quitKey);
        f.monsters.clear();
        const Room& start = f.dungeon.getRooms()[0];
        f.player.pos = f.dungeon.getRooms()[f.dungeon.farthestRoom(f.player.pos)].center();
        DistMap fd = f.dungeon.distanceMap(f.player.pos);
        int best = -1;
        for (int y = start.y; y < start.y + start.h; y++)
            for (int x = start.x; x < start.x + start.w; x++)
                if (f.isFree(Pos{x, y}))
                    best = max(best, fd[y][x]);
        f.spawnStalker();
        if (f.monsters.empty()) {
            CHECK(false, "추적자가 안 나옴 (seed " << seed << ")");
            continue;
        }
        Pos w2 = f.monsters[0]->pos;
        bool inStart = w2.x >= start.x && w2.x < start.x + start.w && w2.y >= start.y && w2.y < start.y + start.h;
        if (best >= STALKER_MIN_DIST)
            CHECK(inStart && fd[w2.y][w2.x] == best, "멀리 있으면 시작 방 안 가장 먼 칸에 등장 (seed " << seed << ")");
        CHECK(fd[w2.y][w2.x] >= STALKER_MIN_DIST, "추적자는 10걸음 이상 떨어져 등장 (seed " << seed << ")");
    }

    Game b5(32, quitKey);
    b5.depth = LAST_DEPTH;
    b5.monsters.clear();
    b5.player.hp = 100000;
    for (int i = 0; i < 400; i++)
        b5.endTurn();
    CHECK(!b5.stalkerPresent(), "B5 에서는 추적자가 나타나지 않음");
}

ShadowLord* findBoss(Game& g)
{
    for (unique_ptr<Monster>& m : g.monsters)
        if (ShadowLord* b = dynamic_cast<ShadowLord*>(m.get()))
            return b;
    return nullptr;
}

int countBats(Game& g)
{
    int n = 0;
    for (unique_ptr<Monster>& m : g.monsters)
        if (dynamic_cast<Bat*>(m.get()) != nullptr && !m->isDead())
            n++;
    return n;
}

void testBossFloor()
{
    for (unsigned seed = 1; seed <= 100; seed++) {
        Game g(seed, scriptedKey);
        g.depth = LAST_DEPTH - 1;
        g.newFloor();
        ShadowLord* boss = findBoss(g);
        CHECK(g.depth == LAST_DEPTH && boss != nullptr, "B5 에 보스 (seed " << seed << ")");
        if (boss == nullptr)
            continue;
        Pos far = g.dungeon.getRooms()[g.dungeon.farthestRoom(g.player.pos)].center();
        CHECK(boss->pos == far, "보스는 가장 먼 방 가운데 (seed " << seed << ")");
        CHECK(g.monsters.size() == 7, "B5 = 보스 + 6마리 (seed " << seed << ")");
        int stairs = 0;
        for (int y = 0; y < MAP_H; y++)
            for (int x = 0; x < MAP_W; x++)
                stairs += g.dungeon.at(Pos{x, y}) == Tile::Stairs;
        CHECK(stairs == 0, "B5 에는 계단 없음 (seed " << seed << ")");
    }
}

void testBossBehavior()
{
    Game g(41, scriptedKey);
    g.depth = LAST_DEPTH - 1;
    g.newFloor();
    ShadowLord* boss = findBoss(g);
    if (boss == nullptr) {
        CHECK(false, "보스 없음");
        return;
    }
    // 보스만 남기고, 플레이어와 멀리 떨어뜨려 둔다
    g.monsters.erase(remove_if(g.monsters.begin(), g.monsters.end(),
                               [](const unique_ptr<Monster>& m) { return dynamic_cast<ShadowLord*>(m.get()) == nullptr; }),
                     g.monsters.end());
    boss->awake = true;
    g.player.hp = 100000;
    for (int i = 0; i < 3; i++)
        g.monstersTurn();
    CHECK(countBats(g) == 0, "3번째 행동까지 소환 없음");
    g.monstersTurn();
    CHECK(countBats(g) == 2, "4번째 행동에 박쥐 2마리 소환");
    for (unique_ptr<Monster>& m : g.monsters) {
        if (dynamic_cast<Bat*>(m.get()) == nullptr)
            continue;
        CHECK(m->awake, "소환된 박쥐는 깨어 있음");
        int same = 0;
        for (unique_ptr<Monster>& o : g.monsters)
            same += (o->pos == m->pos);
        CHECK(same == 1 && m->pos != g.player.pos && g.dungeon.isWalkable(m->pos), "소환 위치는 겹치지 않는 바닥");
    }
    for (int i = 0; i < 40; i++)
        g.monstersTurn();
    CHECK(countBats(g) <= 6, "살아 있는 박쥐는 6마리까지 (" << countBats(g) << ")");

    // 분노: HP 절반 이하면 한 턴에 두 칸
    g.monsters.erase(remove_if(g.monsters.begin(), g.monsters.end(),
                               [](const unique_ptr<Monster>& m) { return dynamic_cast<ShadowLord*>(m.get()) == nullptr; }),
                     g.monsters.end());
    DistMap dist = g.dungeon.distanceMap(g.player.pos);
    Pos start{-1, -1};
    for (int y = 0; y < MAP_H && start.x < 0; y++)
        for (int x = 0; x < MAP_W && start.x < 0; x++)
            if (dist[y][x] == 8 && g.isFree(Pos{x, y}))
                start = Pos{x, y};
    CHECK(start.x >= 0, "거리 8 칸 있음");
    boss->pos = start;
    boss->hp = 30;
    boss->turnCount = 0;                // 이번 행동은 소환 차례가 아니게
    g.monstersTurn();
    CHECK(g.dungeon.distanceMap(g.player.pos)[boss->pos.y][boss->pos.x] == 6, "분노한 보스는 한 턴에 두 칸");
}

void testBossKillWins()
{
    Game g(42, scriptedKey);
    g.depth = LAST_DEPTH - 1;
    g.newFloor();
    g.monsters.clear();
    vector<Pos> open;                   // 플레이어 옆 바닥 방향 (보스 한 칸, 오우거 한 칸)
    for (const Pos& dir : DIRS)
        if (g.dungeon.at(g.player.pos + dir) == Tile::Floor)
            open.push_back(dir);
    CHECK(open.size() >= 2, "플레이어 옆에 바닥 두 칸");
    if (open.size() < 2)
        return;
    Pos d = open[0];
    ShadowLord* boss = new ShadowLord();
    boss->pos = g.player.pos + d;
    boss->hp = 1;
    g.monsters.push_back(unique_ptr<Monster>(boss));
    Ogre* ogre = new Ogre();
    ogre->pos = g.player.pos + open[1];
    ogre->awake = true;
    g.monsters.push_back(unique_ptr<Monster>(ogre));
    int hp = g.player.getHp();
    g.handlePlayerTurn(d.x == 1 ? 'd' : d.x == -1 ? 'a' : d.y == 1 ? 's' : 'w');
    g.endTurn();
    g.endTurn();
    CHECK(g.cleared && !g.running, "보스를 쓰러뜨리면 클리어");
    CHECK(g.player.getHp() == hp, "클리어한 뒤에는 몬스터가 행동하지 않음");
}

void testQuitConfirm()
{
    Game g(43, scriptedKey);
    scripted = {'n'};
    g.handlePlayerTurn('q');
    CHECK(g.running && !g.quit, "Q 뒤 다른 키면 계속");
    scripted = {'q', 'y'};
    GameResult r = g.run();
    CHECK(r.quit && !r.cleared, "Q, Y 면 그만둠 (기록 안 함)");
}

void testRecords()
{
    string path = string(getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp") + "/rogu_records_test.txt";
    remove(path.c_str());
    CHECK(loadRecords(path).empty(), "파일이 없으면 빈 기록");
    // {클리어, 그만둠, 층, 턴, 금화, 레벨, 시드}
    saveRecord(GameResult{false, false, 3, 300, 50, 4, 1}, path);
    saveRecord(GameResult{true, false, 5, 900, 120, 7, 2}, path);
    saveRecord(GameResult{false, false, 3, 250, 80, 4, 3}, path);
    saveRecord(GameResult{true, false, 5, 800, 120, 7, 4}, path);
    {
        ofstream out(path.c_str(), ios::app);
        out << "garbage line\nDEAD x y\n";
    }
    saveRecord(GameResult{false, false, 4, 100, 10, 5, 5}, path);
    saveRecord(GameResult{false, false, 5, 500, 300, 8, 6}, path);   // B5 에서 죽음: 금화가 많아도 클리어보다 뒤
    vector<GameResult> rs = loadRecords(path);
    CHECK(rs.size() == 6, "형식이 틀린 줄은 건너뛰고 6개 읽음");
    sortRecords(rs);
    vector<unsigned> order;
    for (const GameResult& r : rs)
        order.push_back(r.seed);
    CHECK(order == vector<unsigned>({4, 2, 6, 5, 3, 1}), "클리어 > 깊이 > 금화 > 턴 순서");
    remove(path.c_str());
}

// 정수 슬롯 교체 메뉴: 이동 키처럼 메뉴에 없는 키는 무시하고, 번호·0·ESC 만 받는다
void testReplaceSlotIgnoresStrayKeys()
{
    Game g(23, scriptedKey);
    g.player.abilities = {Ability{AbilityType::NightVision, 2}, Ability{AbilityType::Regen, 1},
                          Ability{AbilityType::Agility, 1}};
    scripted = {'d', 'd', KEY_RIGHT, '4', '9', '3'};
    g.absorbEssence(AbilityType::Strength);
    CHECK(scripted.empty() && g.player.abilities[2].type == AbilityType::Strength &&
              g.player.abilityLevel(AbilityType::Agility) == 0,
          "슬롯 메뉴는 d·방향키·없는 번호를 무시하고 3 에서 3번 칸 교체");
    scripted = {'w', 27, '1'};
    g.absorbEssence(AbilityType::Throw);
    CHECK(scripted.size() == 1 && g.player.abilityLevel(AbilityType::Throw) == 0 &&
              g.player.abilities[0].type == AbilityType::NightVision,
          "슬롯 메뉴에서 ESC 면 새 능력을 버림");
}

// 결과 화면은 엔터로만 닫힌다 (누르고 있던 이동 키로 바로 넘어가지 않게)
void testEndingNeedsEnter()
{
    Game g(44, scriptedKey);
    scripted = {'d', 'd', ' ', 'x', '\n', 'w'};
    g.showEnding();
    CHECK(scripted.size() == 1, "결과 화면은 엔터(\\n)까지 키를 받고 닫힘");
    scripted = {'a', '\r', 'w'};
    g.showEnding();
    CHECK(scripted.size() == 1, "Windows 엔터(\\r)로도 닫힘");
}

void testShopEscape()
{
    Game g(45, scriptedKey);
    g.player.gold = 100;
    scripted = {27, '1'};
    g.shop();
    CHECK(scripted.size() == 1 && g.player.gold == 100, "상점에서 ESC 면 아무것도 안 사고 나감");
}

// Mac 키 입력: 파이프를 표준 입력에 연결하고 바이트를 넣어 readKey 결과를 본다
void testReadKeySequences()
{
    int fds[2];
    if (pipe(fds) != 0) {
        CHECK(false, "파이프 생성");
        return;
    }
    int savedIn = dup(STDIN_FILENO);
    dup2(fds[0], STDIN_FILENO);
    auto feed = [&](const char* bytes, size_t n) {
        ssize_t w = write(fds[1], bytes, n);
        (void)w;
    };
    feed("\x1b[A", 3);
    CHECK(readKey() == KEY_UP, "ESC [ A = 위");
    feed("\x1bOD", 3);
    CHECK(readKey() == KEY_LEFT, "ESC O D = 왼쪽 (application 모드 방향키)");
    feed("\x1b", 1);
    CHECK(readKey() == 27, "ESC 하나만 누르면 0.05초 뒤 27 (다음 키를 기다리며 멈추지 않음)");
    feed("\x1b[5~w", 5);
    CHECK(readKey() == 0 && readKey() == 'w', "PageUp(ESC [ 5 ~) 은 끝까지 읽어 버리고 다음 키는 그대로");
    feed("\x1bxW", 3);
    CHECK(readKey() == 0 && readKey() == 'w', "Alt+x 는 무시, 대문자는 소문자로");
    feed("\xe3\x85\x88", 3);           // 한글 입력 상태의 ㅈ(w 자리)
    int a = readKey(), b = readKey(), c = readKey();
    CHECK(a != 'w' && b != 'w' && c != 'w' && a < KEY_UP && b < KEY_UP && c < KEY_UP,
          "한글 자모 바이트는 이동 키로 읽히지 않음");
    dup2(savedIn, STDIN_FILENO);
    close(savedIn);
    close(fds[0]);
    close(fds[1]);
}

// flushInput: raw 모드 터미널에 쌓인 키를 버린다 (가상 터미널로 확인)
void testFlushInput()
{
    int master = -1, slave = -1;
    if (openpty(&master, &slave, nullptr, nullptr, nullptr) != 0) {
        CHECK(false, "가상 터미널 생성");
        return;
    }
    int savedIn = dup(STDIN_FILENO);
    dup2(slave, STDIN_FILENO);
    termios t;
    tcgetattr(STDIN_FILENO, &t);
    t.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &t);
    ssize_t w = write(master, "dddd", 4);
    (void)w;
    pollfd p{STDIN_FILENO, POLLIN, 0};
    bool pendingBefore = poll(&p, 1, 200) > 0;
    bool savedRaw = g_rawMode;
    g_rawMode = true;
    flushInput();
    g_rawMode = savedRaw;
    bool pendingAfter = poll(&p, 1, 50) > 0;
    CHECK(pendingBefore && !pendingAfter, "flushInput 이 쌓인 키 4개를 버림");
    dup2(savedIn, STDIN_FILENO);
    close(savedIn);
    close(slave);
    close(master);
}

// 시그널에 끊긴 read(EINTR, 예: Ctrl+Z 뒤 fg)를 입력 끝으로 보고 게임을 끝내지 않는지.
// 자식 프로세스에서 SIGALRM(재시작 없음)으로 read 를 끊고, 그 뒤에 들어온 키를 받는지 본다
void testReadKeyRetriesAfterSignal()
{
    int in[2], res[2];
    if (pipe(in) != 0 || pipe(res) != 0) {
        CHECK(false, "파이프 생성");
        return;
    }
    pid_t pid = fork();
    if (pid == 0) {
        dup2(in[0], STDIN_FILENO);
        struct sigaction sa;
        memset(&sa, 0, sizeof sa);
        sa.sa_handler = [](int) {};
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = 0;                    // SA_RESTART 없음: read 가 EINTR 로 돌아온다
        sigaction(SIGALRM, &sa, nullptr);
        ualarm(50000, 0);
        int key = readKey();                // 고치기 전엔 여기서 exit(0) 으로 끝나 결과를 못 보냄
        ssize_t w = write(res[1], &key, sizeof key);
        (void)w;
        _exit(0);
    }
    close(res[1]);
    usleep(200000);                          // 알람(0.05초)이 read 를 끊은 뒤에 키를 넣는다
    ssize_t w = write(in[1], "w", 1);
    (void)w;
    int key = -1;
    pollfd p{res[0], POLLIN, 0};
    bool got = poll(&p, 1, 2000) > 0 && read(res[0], &key, sizeof key) == (ssize_t)sizeof key;
    kill(pid, SIGKILL);
    waitpid(pid, nullptr, 0);
    CHECK(got && key == 'w', "시그널에 끊긴 뒤에도 키를 기다려 'w' 를 받음");
    close(in[0]); close(in[1]); close(res[0]);
}

// raw 모드에서 Ctrl+Z·Ctrl+\ 는 글자로 들어와 무시되고, Ctrl+C 는 터미널을 되돌린 뒤 끝내는지 (가상 터미널, 자식 프로세스)
void testKeyboardSignals()
{
    int master = -1, slave = -1, res[2];
    if (openpty(&master, &slave, nullptr, nullptr, nullptr) != 0 || pipe(res) != 0) {
        CHECK(false, "가상 터미널·파이프 생성");
        return;
    }
    termios before;
    tcgetattr(master, &before);
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        ioctl(slave, TIOCSCTTY, 0);
        dup2(slave, STDIN_FILENO);
        dup2(slave, STDOUT_FILENO);
        initConsole();
        termios now;
        tcgetattr(STDIN_FILENO, &now);
        int isigOff = (now.c_lflag & ISIG) == 0 ? 1 : 0;
        ssize_t w = write(res[1], &isigOff, sizeof isigOff);
        while (true) {                      // 받은 키를 그대로 부모에게 알린다
            int key = readKey();
            w = write(res[1], &key, sizeof key);
            (void)w;
        }
    }
    close(res[1]);
    auto next = [&](int& v) {
        pollfd p{res[0], POLLIN, 0};
        return poll(&p, 1, 2000) > 0 && read(res[0], &v, sizeof v) == (ssize_t)sizeof v;
    };
    auto drainOutput = [&]() {              // 화면 출력이 가상 터미널 버퍼를 채우지 않게 비운다
        char buf[4096];
        pollfd p{master, POLLIN, 0};
        while (poll(&p, 1, 50) > 0 && read(master, buf, sizeof buf) > 0) {}
    };
    int isigOff = 0, k1 = -1, k2 = -1;
    CHECK(next(isigOff) && isigOff == 1, "게임 중에는 키보드 시그널(ISIG)이 꺼져 있음");
    ssize_t w = write(master, "\x1a\x1c", 2);
    (void)w;
    CHECK(next(k1) && next(k2) && k1 == 26 && k2 == 28, "Ctrl+Z·Ctrl+\\ 는 게임을 멈추지 않고 키(26·28)로 들어옴");
    drainOutput();
    w = write(master, "\x03", 1);
    int status = 0;
    pid_t done = 0;
    for (int i = 0; i < 100 && done == 0; i++) {
        drainOutput();
        done = waitpid(pid, &status, WNOHANG);
    }
    if (done == 0) {
        kill(pid, SIGKILL);
        waitpid(pid, &status, 0);
    }
    termios after;
    tcgetattr(master, &after);
    const tcflag_t keep = ICANON | ECHO | ISIG;
    CHECK(done == pid && WIFEXITED(status) && WEXITSTATUS(status) == 1, "Ctrl+C 로 끝남(종료 코드 1)");
    CHECK((after.c_lflag & keep) == (before.c_lflag & keep), "Ctrl+C 뒤 터미널 설정(ICANON·ECHO·ISIG)이 원래대로");
    close(res[0]); close(master); close(slave);
}

int main()
{
    streambuf* original = cout.rdbuf();
    cout.rdbuf(nullptr);                // 메뉴 화면 출력 버리기
    testBossFloor();
    testBossBehavior();
    testBossKillWins();
    testQuitConfirm();
    testRecords();
    testStalker();
    testAbsorb();
    testReplaceSlot();
    testReplaceSlotIgnoresStrayKeys();
    testEndingNeedsEnter();
    testShopEscape();
    testReadKeySequences();
    testFlushInput();
    testReadKeyRetriesAfterSignal();
    testKeyboardSignals();
    testEssenceDropAndPickup();
    testRegen();
    testThrow();
    testItems();
    testShop();
    testScrolls();
    testFloorTimerAfterDescend();
    testSpawnedItems();
    testDescendVisitsShop();
    testLevelUp();
    testDamage();
    testKillGivesExp();
    testChaseAndFlee();
    testMonsterWakesWithoutMoving();
    testPlayerDeathEndsGame();
    cout.rdbuf(original);
    cout.clear();
    cout << "게임 규칙 검사, 실패 " << failures << "\n";
    return failures == 0 ? 0 : 1;
}
