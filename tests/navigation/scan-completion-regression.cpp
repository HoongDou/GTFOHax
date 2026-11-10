#include <cassert>
#include <iostream>
enum class DoorRouteState{Passable,Prerequisite,Scan,Unknown,Blocked};struct Portal{int status;bool solved;};
bool ScanSolved(void*p){return static_cast<Portal*>(p)->solved;}
int DoorStatusOf(void*p,bool&b){b=false;return static_cast<Portal*>(p)->status;}
bool DoorStatusIsPassable(int s){return s==1||s==9||s==10||s==11||s==16;}
void*FieldPtrOf(void*p,const char*){return p;}
    static DoorRouteState ClassifyPortal(void* portal)
    {
        if (!portal) return DoorRouteState::Unknown;
        bool breakable = true;
        const int status = DoorStatusOf(portal, breakable);
        if (status == 2 || status == 7) return DoorRouteState::Blocked;
        // A chained-puzzle door only needs a scan at the door itself: you can walk through it, so it must
        // not be a prerequisite (nothing to fetch) nor count as a blocked door on the cyan route.
        if (status == 4 || status == 5 || status == 8)
            return ScanSolved(portal) ? DoorRouteState::Passable : DoorRouteState::Scan;
        if (status == 3 || status == 6 || status == 15)
            return DoorRouteState::Prerequisite;
        if (status == 12 || status == 13 || status == 14)
            return DoorRouteState::Passable;
        if (DoorStatusIsPassable(status)) return DoorRouteState::Passable;
        // A portal with no physical door is an ordinary graph connection.
        if (!FieldPtrOf(portal, "m_door") && !FieldPtrOf(portal, "m_gate"))
            return DoorRouteState::Passable;
        return DoorRouteState::Unknown;
    }

int main(){for(int status:{4,5,8}){Portal p{status,false};assert(ClassifyPortal(&p)==DoorRouteState::Scan);p.solved=true;assert(ClassifyPortal(&p)==DoorRouteState::Passable);}Portal key{3,true};assert(ClassifyPortal(&key)==DoorRouteState::Prerequisite);Portal open{10,false};assert(ClassifyPortal(&open)==DoorRouteState::Passable);std::cout<<"PASS: solved scan retires despite stale lock status; key prerequisite and open door preserved\n";}