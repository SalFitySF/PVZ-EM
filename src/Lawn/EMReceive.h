#pragma once
namespace em {
enum ReceiveSide { fromLeft=1,fromRight=2,fromTop=4,fromBottom=8 };
// Compact plant-pea collision half-size (0.22 < 1 - 1/sqrt(2) ~= 0.2929) so an
// orbit around a diagonally adjacent Magnet-shroom never clips a plant corner.
constexpr double hitHalf=.22;
inline unsigned peaReceive=fromLeft|fromRight|fromTop|fromBottom;
inline unsigned repeatReceive=fromLeft|fromTop|fromBottom,splitReceive=fromTop|fromBottom;
// Classify the face crossed on entry. Diagonal arrivals use the last boundary.
inline unsigned entrySide(double ox,double oy,double x,double y,double cx,double cy){
    double dx=x-ox,dy=y-oy;
    double tx=-1,ty=-1;
    if(dx>0 && ox<cx-hitHalf)tx=(cx-hitHalf-ox)/dx;
    if(dx<0 && ox>cx+hitHalf)tx=(cx+hitHalf-ox)/dx;
    if(dy>0 && oy<cy-hitHalf)ty=(cy-hitHalf-oy)/dy;
    if(dy<0 && oy>cy+hitHalf)ty=(cy+hitHalf-oy)/dy;
    if(tx>=0||ty>=0)return tx>=ty?(dx>0?fromLeft:fromRight):(dy>0?fromTop:fromBottom);
    return (dx*dx>=dy*dy)?(dx>=0?fromLeft:fromRight):(dy>=0?fromTop:fromBottom);
}
}
