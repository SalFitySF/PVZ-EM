#pragma once
// The engine owns a single active board. Clear the flag before building another bank.
#include "EMWaves.h"
#include "EMFish.h"
#include "EMGlitch.h"
class Plant;
class Reanimation;
namespace Sexy {class Graphics;}
namespace em {
    inline bool editing=false;
    inline bool opening=false;
    struct ConveyorBag {
        std::array<SeedType,6> bag{};
        int remaining=0,bagStage=0;
        SeedType prevCard=SEED_NONE;
        int prevStreak=0;
        static int stageBagSize(int){return 6;}
        static std::array<SeedType,6> stageCards(int stage){
            // Scaredy-shroom is removed from fixed bags (rare bonus roll only).
            // Magnet (40s) & Gold Magnet (50s) stay well-supplied to support lifetimes.
            if(stage<=1)return {
                SEED_MAGNETSHROOM,SEED_PEASHOOTER,SEED_GOLD_MAGNET,
                SEED_MAGNETSHROOM,SEED_PEASHOOTER,SEED_GOLD_MAGNET
            };
            if(stage==2)return {
                SEED_REPEATER,SEED_GOLD_MAGNET,SEED_MAGNETSHROOM,
                SEED_REPEATER,SEED_TORCHWOOD,SEED_GOLD_MAGNET
            };
            // Split Pea reduced to 1/6 (~14-15%) in Stage 3; Magnet & Gold stay plentiful.
            return {
                SEED_SPLITPEA,SEED_REPEATER,SEED_TORCHWOOD,
                SEED_MAGNETSHROOM,SEED_GOLD_MAGNET,SEED_MAGNETSHROOM
            };
        }
        template<class Random>
        SeedType draw(int stage,bool fishAvailable,Random random){
            stage=std::clamp(stage,1,3);
            const int roll=random(100);
            auto finish=[&](SeedType card){
                if(card==prevCard)++prevStreak;
                else{prevCard=card;prevStreak=1;}
                return card;
            };
            if(fishAvailable && fishRoll(roll))return finish(fishCard);
            if(stage==1){
                // Stage 1: No Repeater, no Torchwood, no Split Pea; rare ~5% Scaredy-shroom.
                if(roll>=2 && roll<7)return finish(SEED_SCAREDYSHROOM);
            }else if(stage==2){
                // Stage 2: Repeater & Torchwood unlocked; still no Split Pea; ~4% Scaredy.
                if(roll>=2 && roll<6)return finish(SEED_SCAREDYSHROOM);
                if(roll>=6 && roll<12)return finish(SEED_PEASHOOTER);
                if(roll>=12 && roll<19)return finish(SEED_MAGNETSHROOM);
                if(roll>=19 && roll<24)return finish(SEED_TORCHWOOD);
            }else{
                // Stage 3+: Split Pea unlocked at reduced ~14-15% rate; ~3% Scaredy.
                if(roll>=2 && roll<5)return finish(SEED_SCAREDYSHROOM);
                if(roll>=5 && roll<12)return finish(SEED_REPEATER);
                if(roll>=12 && roll<19)return finish(SEED_GOLD_MAGNET);
            }
            if(!remaining || bagStage!=stage){
                bag=stageCards(stage);
                bagStage=stage;
                remaining=stageBagSize(stage);
                for(int i=remaining-1;i>0;--i)std::swap(bag[i],bag[random(i+1)]);
            }
            // Prevent frustrating 3-in-a-row streaks of the same card.
            if(prevStreak>=2 && bag[remaining-1]==prevCard){
                for(int i=remaining-2;i>=0;--i){
                    if(bag[i]!=prevCard){std::swap(bag[i],bag[remaining-1]);break;}
                }
            }
            return finish(bag[--remaining]);
        }
    };
    SeedType drawCard();
    int currentCardPeriod();
    int beltTick();
    bool advanceBeltTick();
    bool isFish(SeedType seed);
    void fishSprite(Sexy::Graphics* g,float x,float y,float size,float angle=0,int tail=0,float scaleX=1,float scaleY=1);
    bool drawGoldMagnet(Plant* plant,Reanimation* body,Sexy::Graphics* g);
    float fieldAlpha(const Plant* plant);
    int fieldFlash(const Plant* plant);
}
