#pragma once
#include "../ConstEnums.h"
#include <algorithm>
#include <vector>

namespace em {
// The unoffered Squash slot supplies the native bank/drag metadata in EM only.
// A fish never instantiates a Squash or runs its targeting logic.
constexpr SeedType fishCard=SEED_SQUASH;
constexpr bool fishRoll(int roll){return roll<2;} // uniform [0,100)
struct Fish {
    int col,row,age=0;
    std::vector<ZombieID> targets;
    static constexpr int slap=28,hop=42,hops=4,settle=16,fade=18;
    // Sprite-space tail/body joint, at the normal 90-pixel render size.
    static constexpr float pivotX=12,pivotY=-12;
    enum Event { none,impact,landing,expired };
    bool attacking()const{return !targets.empty();}
    int duration()const{return (attacking()?slap:hops*hop)+settle+fade;}
    Event step(){
        ++age;
        if(age>=duration())return expired;
        if(attacking())return age==slap?impact:none;
        return age<=hops*hop && age%hop==0?landing:none;
    }
    bool onTile(int lane,int left,int width)const{
        int center=left+width/2;
        return row==lane && center>=40+80*col && center<120+80*col;
    }
    struct Pose {float rise,angle,alpha;int tail;float scaleX=1,scaleY=1;};
    Pose pose()const{
        float alpha=std::clamp(float(duration()-age)/fade,0.f,1.f);
        if(attacking()){
            // Raise the head around a stationary tail joint, then whip it down.
            constexpr int windup=18;
            if(age<windup){
                float t=float(age)/windup;
                t=t*t*(3-2*t);
                return {0,.3f+1.3f*t,alpha,1,1,1};
            }
            if(age<slap){
                float t=float(age-windup)/(slap-windup);
                return {0,1.6f-1.95f*t*t,alpha,2,1-.1f*t,1+.14f*t};
            }
            float rebound=1-std::min(1.f,float(age-slap)/settle);
            rebound*=rebound;
            return {0,-.1f-.25f*rebound,alpha,0,1+.23f*rebound,1-.2f*rebound};
        }
        int n=age/hop;
        int phase=age%hop;
        float t=float(phase)/hop;
        float arc=n<hops?4*t*(1-t):0.f;
        float rise=(36.f-5*n)*arc;
        float tilt=(n%2==0?-.78f:.86f)*arc;
        float compression=n<hops?std::max(0.f,1-phase/6.f):
            std::max(0.f,1-(age-hops*hop)/float(settle));
        int tail=0;
        if(n<hops && phase>=3 && phase<hop-4)
            tail=(phase<hop/3||phase>=2*hop/3)==(n%2==0)?1:2;
        return {rise,.78f+tilt,alpha,tail,
            1-.12f*arc+.25f*compression,1+.2f*arc-.3f*compression};
    }
};
}
