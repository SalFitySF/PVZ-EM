#pragma once
#include "../ConstEnums.h"
#include <algorithm>
#include <array>

namespace em {
constexpr int firstCard=200,secondCardDelay=500;
constexpr int magnetLifetime=4000,goldMagnetLifetime=5000,fieldWarnTicks=500;
constexpr int stage1Waves=15,stage2Waves=13,stage3Waves=12,endlessFlagWaves=12;
constexpr int totalOpeningWaves=stage1Waves+stage2Waves+stage3Waves;
constexpr int stageForFlag(int flag){return flag<=1?1:(flag==2?2:3);}
constexpr int stageForWave(int wave){
    if(wave<=stage1Waves)return 1;
    if(wave<=stage1Waves+stage2Waves)return 2;
    return 3;
}
constexpr int flagForWave(int wave){
    if(wave<=stage1Waves)return 1;
    if(wave<=stage1Waves+stage2Waves)return 2;
    if(wave<=totalOpeningWaves)return 3;
    return 4+(wave-totalOpeningWaves-1)/endlessFlagWaves;
}
constexpr int wavesInFlag(int flag){
    if(flag<=1)return stage1Waves;
    if(flag==2)return stage2Waves;
    return stage3Waves;
}
constexpr int localWaveFor(int wave){
    if(wave<=0)return 0;
    if(wave<=stage1Waves)return wave;
    if(wave<=stage1Waves+stage2Waves)return wave-stage1Waves;
    if(wave<=totalOpeningWaves)return wave-stage1Waves-stage2Waves;
    return (wave-totalOpeningWaves-1)%endlessFlagWaves+1;
}
// Card cadence tuned for 40s Magnet / 50s Gold Magnet lifetimes across the 40-wave 3-stage campaign.
constexpr int cardPeriodForStage(int stage,int flag=1,int cardsDealt=2){
    if(cardsDealt<2)return secondCardDelay;
    if(stage<=1)return 900;
    if(stage==2)return 650;
    return flag>=4?320:400;
}
// Conveyor belt scroll rate in quarter-steps per board tick (4 = 1.0x native).
constexpr int beltRateForStage(int stage){return stage<=1?4:(stage==2?6:8);}
constexpr int beltTicks(int steps,int stage=1){return steps*beltRateForStage(stage)/4;}
constexpr int plantAt=8,settle=24;
constexpr int firstSpawn=2400,restTime=1000,warningTime=400;
constexpr int maxWaveSize=50;
struct Entry { ZombieType type; int debut,limit; };
// Debuts are guaranteed. Subsequent waves use the engine's costs and weights.
// Stage 1 (waves 1..15): Calm 1.5x-length opening for single Scaredy-shroom (Normal & late Conehead only).
// Stage 2 (waves 16..28): Repeater & Torchwood unlock; Buckethead, low-frequency Bungee, Zomboni & Bobsled join.
// Stage 3 (waves 29..40): Split Pea unlocks; Football, Catapult, Giga-Football & Gargantuar join.
constexpr Entry roster[]={
    {ZOMBIE_NORMAL,1,50},
    {ZOMBIE_TRAFFIC_CONE,11,50},
    {ZOMBIE_NEWSPAPER,16,5},
    {ZOMBIE_PAIL,17,8},
    {ZOMBIE_POLEVAULTER,19,3},
    {ZOMBIE_DOOR,21,6},
    {ZOMBIE_BUNGEE,22,3},
    {ZOMBIE_LADDER,23,3},
    {ZOMBIE_ZAMBONI,25,2},
    {ZOMBIE_BOBSLED,26,2},
    {ZOMBIE_DANCER,28,1},
    {ZOMBIE_FOOTBALL,29,3},
    {ZOMBIE_JACK_IN_THE_BOX,31,2},
    {ZOMBIE_CATAPULT,32,2},
    {ZOMBIE_POGO,34,3},
    {ZOMBIE_GIGA_FOOTBALL,36,2},
    {ZOMBIE_GARGANTUAR,38,2},
    {ZOMBIE_REDEYE_GARGANTUAR,53,1}
};
constexpr bool huge(int wave){return wave>0 && localWaveFor(wave)==wavesInFlag(flagForWave(wave));}
constexpr int basePoints(int wave){return 1+2*(wave-1)/5;}
// Three-stage (40-wave: 15 + 13 + 12, ~12-13 min) budget curve.
constexpr std::array<int,totalOpeningWaves> openingPoints{
    // Stage 1 (waves 1..15): 1.5x length, Normal + late Coneheads (max 1/wave)
    1,1,1,1,1, 1,1,1,2,2, 2,2,2,2,3,
    // Stage 2 (waves 16..28): Repeater & Torchwood; Bucket, limited Bungee, Zomboni & Bobsled
    3,4,3,4,4, 4,5,5,5,7, 6,6,8,
    // Stage 3 (waves 29..40): Split Pea; Football, Catapult, Giga-Football & Gargantuar
    7,8,9,9,10, 11,12,13,14,15, 16,20
};
constexpr int budget(int wave){
    if(wave>=1 && wave<=int(openingPoints.size()))return openingPoints[wave-1];
    return huge(wave)?basePoints(wave)*5/2:basePoints(wave);
}
constexpr int waveDelay(int wave,int flag,int jitter){
    if(huge(wave))return 0;
    if(huge(wave+1)){
        if(wave<stage1Waves)return 2000;
        if(wave<stage1Waves+stage2Waves)return 1800;
        return 1600;
    }
    if(wave<=6)return 1950;
    if(wave<=11)return 1850;
    if(wave<stage1Waves)return 1750;
    if(wave<=22)return 1600;
    if(wave<stage1Waves+stage2Waves)return 1500;
    if(wave<=35)return 1350;
    if(wave<totalOpeningWaves)return 1250;
    return std::max(750,1150-50*(flag-3))+jitter;
}

struct Wave {
    std::array<ZombieType,maxWaveSize> types{};
    int size=0;
    template<class Lookup,class Random>
    void plan(int wave,Lookup definition,Random random){
        size=0;
        int left=budget(wave);
        std::array<int,NUM_ZOMBIE_TYPES> counts{};
        auto add=[&](ZombieType type){
            types[size++]=type;
            left-=definition(type).mZombieValue;
            ++counts[type];
        };
        if(huge(wave)){
            add(ZOMBIE_FLAG);
            const int escorts=wave==stage1Waves?1:wave==stage1Waves+stage2Waves?2:std::min(6,basePoints(wave));
            for(int i=0;i<escorts;++i)add(ZOMBIE_NORMAL);
        }
        for(auto e:roster)if(wave==e.debut)add(e.type);
        while(left>0 && size<maxWaveSize){
            int weight=0;
            ZombieType pick=ZOMBIE_NORMAL;
            for(auto e:roster){
                int limit=e.limit;
                if(wave<=stage1Waves && e.type==ZOMBIE_TRAFFIC_CONE)limit=1;
                if(wave<=stage1Waves+stage2Waves){
                    if(e.type==ZOMBIE_BUNGEE)limit=1;
                    if(e.type==ZOMBIE_ZAMBONI)limit=1;
                    if(e.type==ZOMBIE_BOBSLED)limit=1;
                }
                if(wave<e.debut || counts[e.type]>=limit)continue;
                const auto& def=definition(e.type);
                if(def.mZombieValue>left || wave<def.mFirstAllowedWave)continue;
                int w=def.mPickWeight;
                if(e.type==ZOMBIE_NORMAL || e.type==ZOMBIE_TRAFFIC_CONE)
                    w=w*10/(10+std::min(30,flagForWave(wave)-1));
                // Keep Stage 2 Bungee low-frequency so it pressures without wrecking setups.
                if(wave<=stage1Waves+stage2Waves && e.type==ZOMBIE_BUNGEE)
                    w=std::max(1,w/4);
                if(w<=0)continue;
                weight+=w;
                if(random(weight)<w)pick=e.type;
            }
            add(pick);
        }
        // Keep the flag bearer in front. Mix the escorts into the crowd.
        int fixed=huge(wave)?1:0;
        for(int i=size-1;i>fixed;--i)
            std::swap(types[i],types[fixed+random(i-fixed+1)]);
    }
};

struct Survival {
    Wave group;
    int wave=0,sent=0,next=firstSpawn,elapsed=0,rest=0;
    bool deploying()const{return sent<group.size;}
    int flag()const{return flagForWave(wave);}
    int stage()const{return stageForFlag(flag());}
    int flagWaves()const{return wavesInFlag(flag());}
    int localWave()const{return localWaveFor(wave);}
};
}
