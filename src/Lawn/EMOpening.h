#pragma once
#include "../ConstEnums.h"
#include <algorithm>
#include <array>
#include <random>
#include <vector>

namespace em {
struct Planting {
    int col,row;
    SeedType type;
};

// Opening layout starts with one awake Scaredy-shroom in the backline (col 0)
// on the middle lane (row 2) so a single Gold Magnet can symmetrically reach rows
// 0, 2, and 4 (with room in col 1 for a Stage-2 Repeater amplifier), plus 3..4
// sleeping Peashooters acting as Stage-1 redirectors.
inline std::vector<Planting> openingLayout(std::mt19937& rng,int& previous){
    auto pick=[&](int lo,int hi){return std::uniform_int_distribution<int>(lo,hi)(rng);};
    const int count=pick(4,5);
    int lane=2,src=0,relay,key;
    do {
        relay=pick(4,7);
        key=(lane*9+src)*9+relay;
    } while(key==previous);
    previous=key;

    std::vector<Planting> plants;
    plants.reserve(count);
    plants.push_back({src,lane,SEED_SCAREDYSHROOM});
    plants.push_back({relay,lane,SEED_PEASHOOTER});

    // One sleeping Peashooter redirector per side lane.
    std::array<int,4> rows{0,1,3,4};
    std::shuffle(rows.begin(),rows.end(),rng);
    for(int i=0;i<count-2;++i){
        int col;
        do {col=pick(2,6);} while(col==relay+2 || (rows[i]==lane-1&&col==relay));
        plants.push_back({col,rows[i],SEED_PEASHOOTER});
    }
    return plants;
}
}
