// 개발용 검사: rogu.cpp 의 던전 생성을 여러 시드로 돌려 규칙을 확인한다
// 빌드·실행: clang++ -std=c++14 -Wall -Wextra -pedantic -o check_dungeon tests/check_dungeon.cpp && ./check_dungeon
#ifndef ROGU_SRC
#define ROGU_SRC "../rogu.cpp"
#endif
#define main rogu_main
#include ROGU_SRC
#undef main

#include <sstream>

// 실패 이유를 돌려준다 (문제없으면 빈 문자열)
string checkSeed(unsigned seed)
{
    mt19937 rng(seed);
    Dungeon d;
    d.generate(rng);
    const vector<Room>& rooms = d.getRooms();

    if ((int)rooms.size() < 5)
        return "방이 5개보다 적음";

    // 바깥 테두리는 모두 벽
    for (int x = 0; x < MAP_W; x++)
        if (d.at(Pos{x, 0}) != Tile::Wall || d.at(Pos{x, MAP_H - 1}) != Tile::Wall)
            return "위·아래 테두리에 바닥";
    for (int y = 0; y < MAP_H; y++)
        if (d.at(Pos{0, y}) != Tile::Wall || d.at(Pos{MAP_W - 1, y}) != Tile::Wall)
            return "왼쪽·오른쪽 테두리에 바닥";

    // 방끼리 겹치거나 맞닿지 않음
    for (size_t i = 0; i < rooms.size(); i++)
        for (size_t j = i + 1; j < rooms.size(); j++)
            if (rooms[i].intersects(rooms[j]))
                return "방 " + to_string(i) + "·" + to_string(j) + " 겹침";

    // 모든 바닥 칸이 첫 방에서 걸어서 도달 가능
    Pos start = rooms[0].center();
    DistMap dist = d.distanceMap(start);
    for (int y = 0; y < MAP_H; y++)
        for (int x = 0; x < MAP_W; x++)
            if (d.isWalkable(Pos{x, y}) && dist[y][x] < 0)
                return "도달 불가 바닥 (" + to_string(x) + "," + to_string(y) + ")";

    // 가장 먼 방은 시작 방이 아니고, 다른 어느 방 중심보다도 멀다
    int far = d.farthestRoom(start);
    if (far == 0)
        return "가장 먼 방이 시작 방";
    Pos fc = rooms[far].center();
    for (const Room& r : rooms) {
        Pos c = r.center();
        if (dist[c.y][c.x] > dist[fc.y][fc.x])
            return "farthestRoom 보다 먼 방이 있음";
    }

    // 같은 시드면 같은 지도
    mt19937 rng2(seed);
    Dungeon d2;
    d2.generate(rng2);
    for (int y = 0; y < MAP_H; y++)
        for (int x = 0; x < MAP_W; x++)
            if (d.at(Pos{x, y}) != d2.at(Pos{x, y}))
                return "같은 시드인데 지도가 다름";

    return "";
}

// 시야: 방 안에서는 반경 안 방 칸이 모두 보이고, 반경 밖은 안 보임
string checkFovInRooms(unsigned seed)
{
    mt19937 rng(seed);
    Dungeon d;
    d.generate(rng);
    for (const Room& r : d.getRooms()) {
        Pos eye = r.center();
        d.updateFov(eye, BASE_SIGHT);
        if (!d.isVisible(eye))
            return "자기 칸이 안 보임";
        for (int y = 0; y < MAP_H; y++) {
            for (int x = 0; x < MAP_W; x++) {
                int dx = x - eye.x, dy = y - eye.y;
                bool inRadius = dx * dx + dy * dy <= BASE_SIGHT * BASE_SIGHT;
                bool inRoom = x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
                if (d.isVisible(Pos{x, y}) && !inRadius)
                    return "반경 밖 칸이 보임";
                if (inRoom && inRadius && !d.isVisible(Pos{x, y}))
                    return "같은 방 반경 안 칸이 안 보임 (" + to_string(x) + "," + to_string(y) + ")";
            }
        }
    }
    return "";
}

// 시야: 손으로 만든 지도에서 벽 너머는 안 보이고, 한 번 본 칸은 기억된다
string checkFovWall()
{
    Dungeon d;                                  // 처음엔 전부 벽
    for (int x = 1; x <= 20; x++)
        d.setTile(Pos{x, 5}, Tile::Floor);      // 가로 복도
    d.setTile(Pos{10, 7}, Tile::Floor);         // 벽 한 줄(y=6) 너머 바닥
    d.updateFov(Pos{5, 5}, BASE_SIGHT);
    if (d.isVisible(Pos{10, 7}))
        return "벽 너머 칸이 보임";
    if (!d.isVisible(Pos{6, 6}))
        return "바로 옆 벽이 안 보임";
    if (!d.isVisible(Pos{11, 5}))
        return "복도 6칸 앞이 안 보임";
    d.updateFov(Pos{18, 5}, BASE_SIGHT);
    if (d.isVisible(Pos{5, 5}))
        return "13칸 떨어진 칸이 보임";
    if (!d.isSeen(Pos{5, 5}))
        return "전에 본 칸을 잊음";
    return "";
}

int main()
{
    const unsigned SEEDS = 3000;
    int failures = 0;
    for (unsigned seed = 1; seed <= SEEDS; seed++) {
        string reason = checkSeed(seed);
        if (reason.empty() && seed <= 300)
            reason = checkFovInRooms(seed);
        if (!reason.empty()) {
            if (failures < 5)
                cerr << "seed " << seed << ": " << reason << "\n";
            failures++;
        }
    }
    string wall = checkFovWall();
    if (!wall.empty()) {
        cerr << "시야(벽): " << wall << "\n";
        failures++;
    }
    cout << "시드 " << SEEDS << "개 + 시야 검사, 실패 " << failures << "\n";
    return failures == 0 ? 0 : 1;
}
