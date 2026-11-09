#include <unordered_set>
#include <vector>
#include <string>
#include <mutex>
#include <algorithm>
#include <cstdint>
#include <cfloat>
#include <cmath>
#include <cassert>
#include <iostream>
using ULONGLONG=unsigned long long;
namespace app {
enum eDimensionIndex__Enum { D0,D1 };
struct Vector3 {float x,y,z;};
struct AIG_CourseNode {int id;};
struct LG_PowerGenerator_Core {bool powered=false;};
Vector3 AIG_CourseNode_get_Position(AIG_CourseNode* n,void*){return {float(n->id*10),0,0};}
}
struct Player {struct {struct {app::Vector3 m_position;app::eDimensionIndex__Enum m_dimensionIndex;} _;} fields;};
namespace G { bool navAssistantEnabled=true; int navUpdateIntervalMs=100; Player player{{{{0,0,0},app::D0}}}; Player* localPlayer=&player;std::mutex navMtx; }
struct NavTarget {std::string label; app::Vector3 position; int nodeDistance=0; bool solved=false,hasNode=true,held=false,isCell=false,mainObjective=true,generatorTarget=false;int layer=0,chain=0;uintptr_t identity=0;app::AIG_CourseNode* node=nullptr;};
std::vector<NavTarget> navTargets; app::eDimensionIndex__Enum navTargetDimension=app::D0;
std::vector<app::Vector3> navPathPoints,navPrepPathPoints;std::string navPathLabel,navPrepPathLabel;float navPathLength,navPrepPathLength;int navPathDoors,navPathLockedDoors;
ULONGLONG tick=1000;ULONGLONG GetTickCount64(){return tick;}
app::AIG_CourseNode node0{0},node1{1},node2{2},node3{3};app::AIG_CourseNode* current=&node0;
app::LG_PowerGenerator_Core generator; bool routeHasDoor=true;int searches=0;
app::AIG_CourseNode* PlayerCourseNode(){return current;}
float Distance3(app::Vector3 a,app::Vector3 b){return std::sqrt((a.x-b.x)*(a.x-b.x)+(a.z-b.z)*(a.z-b.z));}
bool GeneratorNeedsPower(app::LG_PowerGenerator_Core* p){return p && !p->powered;}
bool IsUnityObjectAlive(void* p){return p!=nullptr;}
bool FieldBoolOf(void*,const char*){return true;}
bool FieldVector3Of(void*,const char*,app::Vector3& p){p={5,0,0};return true;}
int DoorStatusOf(void*,bool& b){b=false;return generator.powered?10:3;}
bool DoorStatusIsPassable(int s){return s==10;}
app::LG_PowerGenerator_Core* NeededGeneratorForPortal(void*){return GeneratorNeedsPower(&generator)?&generator:nullptr;}
enum class RouteSearchResult {Found,NoPath,Unknown};
bool FindCoursePath(app::AIG_CourseNode* from,app::AIG_CourseNode* to,std::vector<app::AIG_CourseNode*>& chain,float& cost,std::vector<void*>* portals=nullptr,int* visited=nullptr,bool reachableOnly=false, RouteSearchResult* result=nullptr){
++searches; if(result)*result=RouteSearchResult::Found;if(!from||!to)return false;chain={from};if(from!=to)chain.push_back(to);cost=10;
if(portals){*portals={nullptr};if(from!=to)portals->push_back(routeHasDoor?&generator:nullptr);}return true;}
bool BuildPrepPath(app::eDimensionIndex__Enum,app::AIG_CourseNode*,const app::Vector3& pos,std::vector<app::Vector3>& points,float& length,app::AIG_CourseNode* known=nullptr,float* score=nullptr){
++searches;if(pos.z<0)return false;points={G::localPlayer->fields._.m_position,pos};length=pos.x;if(score)*score=pos.x;return true;}
bool GetGeneratorCorePosition(app::LG_PowerGenerator_Core*,app::Vector3& p){p={8,0,0};return true;}
int navSelectedLayer=0;
enum class DoorRouteState{Passable,Prerequisite,Unknown,Blocked};enum class KeyLocation{NotObserved,OnGround,Carried};
struct PrepRequirement{void*portal=nullptr;app::Vector3 approach{};uint32_t key=0;app::LG_PowerGenerator_Core*generator=nullptr;};
DoorRouteState ClassifyPortal(void*p){return p&&!generator.powered?DoorRouteState::Prerequisite:DoorRouteState::Passable;}
PrepRequirement ReadPrepRequirement(void*p,app::Vector3 v){return {p,v,0,&generator};}
KeyLocation FindWorldKeyById(uint32_t,app::Vector3&,std::string&){return KeyLocation::NotObserved;}
bool ResolvePrep(app::eDimensionIndex__Enum,app::AIG_CourseNode*,const PrepRequirement&r,const std::vector<NavTarget>&ts,std::vector<app::Vector3>&out,std::string&label,std::unordered_set<void*>&){
for(auto&t:ts)if(t.isCell&&t.held&&!t.solved){out={G::player.fields._.m_position,{8,0,0}};label="Generator (door)";return true;}
for(auto&t:ts)if(t.isCell&&!t.solved&&!t.held&&t.position.z>=0){out={G::player.fields._.m_position,t.position};label=t.label;return true;}return false;}
void il2cppi_log_write(const std::string&){}
    void UpdateNavPath()
    {
        if (!G::navAssistantEnabled || !G::localPlayer)
            return;
        const auto dimension = G::localPlayer->fields._.m_dimensionIndex;
        const auto playerPos = G::localPlayer->fields._.m_position;
        auto playerNode = PlayerCourseNode();
        const ULONGLONG now = GetTickCount64();
        const ULONGLONG interval = static_cast<ULONGLONG>((std::max)(100, G::navUpdateIntervalMs));
        static ULONGLONG stamp = 0;
        static ULONGLONG validPathStamp = 0;
        static ULONGLONG retryStamp = 0;
        static bool previousCarry = false;
        static int selectedLayer = -1;
        static app::eDimensionIndex__Enum lastDimension = dimension;
        static std::string mainLabel, prepLabel;
        static uintptr_t mainIdentity = 0, prepIdentity = 0;
        static std::vector<app::Vector3> mainPoints, prepPoints;
        static app::LG_PowerGenerator_Core* needed = nullptr;
        static void* owner = nullptr;
        static int doors = 0, locked = 0;
        // Door on the current route that still needs something before it opens.
        static PrepRequirement requirement;
        static ULONGLONG prepPoll = 0;
        static ULONGLONG prepFingerprint = 0;
        const bool dimensionChanged = dimension != lastDimension || owner != G::localPlayer
            || selectedLayer != navSelectedLayer;
        selectedLayer = navSelectedLayer;
        owner = G::localPlayer;
        std::vector<NavTarget> targets;
        app::eDimensionIndex__Enum targetDimension;
        {
            std::lock_guard<std::mutex> lock(G::navMtx);
            targets = navTargets;
            targetDimension = navTargetDimension;
        }
        if (targetDimension != dimension) targets.clear();
        auto same = [](const NavTarget& t, uintptr_t id, const std::string& label) {
            return id ? t.identity == id : t.label == label;
        };
        const NavTarget* previous = nullptr;
        for (const auto& t : targets)
            if (same(t, mainIdentity, mainLabel) && !t.solved && !t.held && t.hasNode && t.mainObjective && t.layer == navSelectedLayer)
                previous = &t;
        const bool invalid = !mainLabel.empty() && !previous;
        const bool powered = needed && !GeneratorNeedsPower(needed);
        bool teamCarry = false;
        for (const auto& t : targets) if (t.isCell && t.held && !t.solved) teamCarry = true;
        const bool carryChanged = teamCarry != previousCarry;
        const bool rebuild = dimensionChanged || powered || carryChanged || now - stamp >= interval
            || (invalid && now - retryStamp >= 100);
        if (dimensionChanged || (invalid && playerNode))
        {
            needed = nullptr; requirement = {};
            mainPoints.clear(); prepPoints.clear();
            doors = locked = 0;
            if (dimensionChanged) { mainLabel.clear(); prepLabel.clear(); }
        }
        if (rebuild && playerNode)
        {
            stamp = now;
            retryStamp = now;
            previousCarry = teamCarry;
            lastDimension = dimension;

            bool mainPower = false;
            for (const auto& t : targets)
                if (t.generatorTarget && t.mainObjective && t.layer == navSelectedLayer && !t.solved)
                    mainPower = true;
            const NavTarget* chosen = nullptr;
            int bestClass = 4;
            float bestCost = FLT_MAX;
            for (const auto& t : targets)
            {
                if (t.label == "Exit") continue;
                if (t.solved || t.held || !t.mainObjective || t.layer != navSelectedLayer || !t.node) continue;
                if (mainPower && (teamCarry ? !t.generatorTarget : !t.isCell)) continue;
                std::vector<app::AIG_CourseNode*> candidateChain;
                float cost = 0;
                int category = 0;
                RouteSearchResult search = RouteSearchResult::Unknown;
                if (!FindCoursePath(playerNode, t.node, candidateChain, cost, nullptr, nullptr, true, &search))
                {
                    category = 1;
                    if (!FindCoursePath(playerNode, t.node, candidateChain, cost, nullptr, nullptr, false, &search))
                    {
                        if (search == RouteSearchResult::NoPath) continue;
                        category = 2; cost = FLT_MAX / 4;
                    }
                }
                cost += Distance3(t.position, app::AIG_CourseNode_get_Position(t.node, NULL));
                const bool retain = previous == &t;
                if (category < bestClass || (category == bestClass && (cost < bestCost
                    || (retain && cost <= bestCost * 1.1f + 2))))
                { chosen = &t; bestClass = category; bestCost = cost; }
            }
            bool pendingObjective = false;
            for (const auto& t : targets)
                if (t.label != "Exit" && t.mainObjective && t.layer == navSelectedLayer && !t.solved) pendingObjective = true;
            if (!chosen && !mainPower && !pendingObjective)
                for (const auto& t : targets)
                    if (t.label == "Exit" && t.hasNode) { chosen = &t; break; }
            if (!chosen)
            {
                mainPoints.clear(); prepPoints.clear(); mainLabel.clear(); prepLabel.clear(); needed = nullptr; requirement = {};
                doors = locked = 0;
            }
            else
            {
                const bool changed = !same(*chosen, mainIdentity, mainLabel);
                if (changed || powered)
                { needed = nullptr; requirement = {}; prepIdentity = 0; prepPoints.clear(); prepLabel.clear(); }
                mainLabel = chosen->label; mainIdentity = chosen->identity;
                auto targetNode = chosen->node;
                std::vector<app::AIG_CourseNode*> chain;
                std::vector<void*> portals;
                float cost = 0;
                RouteSearchResult searchResult = RouteSearchResult::Unknown;
                const bool haveGraphPath = targetNode && FindCoursePath(playerNode, targetNode, chain, cost, &portals, nullptr, false, &searchResult);
                if (haveGraphPath)
                {
                    std::vector<app::Vector3> next{playerPos};
                    doors = locked = 0;
                    for (size_t k = 1; k < chain.size(); ++k)
                    {
                        auto portal = portals[k];
                        app::Vector3 point;
                        if (!FieldBoolOf(portal, "m_hasPosition") || !FieldVector3Of(portal, "m_position", point))
                            point = app::AIG_CourseNode_get_Position(chain[k], NULL);
                        next.push_back(point);
                        bool breakable = true;
                        const int status = DoorStatusOf(portal, breakable);
                        if (status >= 0) { ++doors; if (!DoorStatusIsPassable(status)) ++locked; }
                        if (!requirement.portal && ClassifyPortal(portal) == DoorRouteState::Prerequisite)
                        {
                            requirement = ReadPrepRequirement(portal, app::AIG_CourseNode_get_Position(chain[k-1], NULL));
                            needed = requirement.generator;
                        }
                    }
                    next.push_back(chosen->position);
                    // Preserve a consumed leading doorway when an otherwise identical route is rebuilt.
                    if (mainPoints.size() >= 2 && next.size() > mainPoints.size()
                        && Distance3(next.back(), mainPoints.back()) < 0.1f
                        && Distance3(next[1], playerPos) < 2.0f)
                        next.erase(next.begin() + 1);
                    mainPoints = std::move(next);
                    validPathStamp = now;
                }
                else
                {
                    // A sampled node with no graph route is unreachable, not a straight-line path.
                    if (searchResult == RouteSearchResult::NoPath || changed || now - validPathStamp > 750) mainPoints.clear();
                    doors = locked = 0;
                }


            }
        }
        // Keep prerequisite identity across node changes; retire only the satisfied condition.
        if (requirement.portal && ClassifyPortal(requirement.portal) != DoorRouteState::Prerequisite)
        { requirement = {}; needed = nullptr; prepPoints.clear(); prepLabel.clear(); }
        if (playerNode && now - prepPoll >= 100)
        {
            prepPoll = now;
            ULONGLONG fingerprint = reinterpret_cast<uintptr_t>(requirement.portal);
            for (const auto& t : targets)
                if (t.isCell) fingerprint ^= (t.identity * 31) + (t.held ? 7 : 0) + (t.solved ? 13 : 0);
            if (requirement.key)
            {
                app::Vector3 pos{}; std::string name;
                fingerprint ^= static_cast<ULONGLONG>(FindWorldKeyById(requirement.key, pos, name)) << 4;
            }
            if (requirement.portal && (rebuild || prepPoints.empty() || fingerprint != prepFingerprint))
            {
                std::unordered_set<void*> visiting;
                std::vector<app::Vector3> next; std::string label;
                ResolvePrep(dimension, playerNode, requirement, targets, next, label, visiting);
                prepPoints = std::move(next); prepLabel = label;
                prepFingerprint = fingerprint;
            }
            else if (!requirement.portal) { prepPoints.clear(); prepLabel.clear(); }
        }
        if (!playerNode && now - validPathStamp > 750)
        {
            mainPoints.clear(); prepPoints.clear();
        }
        auto advance = [&](std::vector<app::Vector3>& points) {
            if (points.empty()) return 0.0f;
            points.front() = playerPos;
            // Consume only the leading doorway. Never toggle every waypoint on a distance threshold.
            while (points.size() > 2 && Distance3(points[1], playerPos) < 1.0f)
                points.erase(points.begin() + 1);
            float length = 0;
            for (size_t k = 1; k < points.size(); ++k) length += Distance3(points[k-1], points[k]);
            return length;
        };
        // One line per change, so a prep route that goes to the wrong place is visible immediately.
        static std::string s_lastPrepLog;
        if (prepLabel != s_lastPrepLog)
        {
            s_lastPrepLog = prepLabel;
            il2cppi_log_write("Prep: " + (prepLabel.empty() ? std::string("(none)") : prepLabel));
        }

        const float length = advance(mainPoints), prepLength = advance(prepPoints);
        std::lock_guard<std::mutex> lock(G::navMtx);
        navPathPoints = mainPoints; navPathLabel = mainLabel; navPathLength = length;
        navPathDoors = doors; navPathLockedDoors = locked;
        navPrepPathPoints = prepPoints; navPrepPathLabel = prepLabel; navPrepPathLength = prepLength;
    }


int main(){
 NavTarget main;main.label="HSU";main.node=&node3;main.position={30,0,0};main.nodeDistance=3;
 NavTarget unreachable;unreachable.label="CELL blocked";unreachable.node=&node1;unreachable.position={1,0,-1};unreachable.isCell=true;unreachable.mainObjective=false;unreachable.identity=1;
 NavTarget cell=unreachable;cell.label="CELL reachable";cell.node=&node2;cell.position={12,0,0};cell.identity=2;
 navTargets={main,unreachable,cell};UpdateNavPath();assert(navPathLabel=="HSU");assert(navPrepPathLabel=="CELL reachable");
 int count=searches;G::player.fields._.m_position.x=1;tick+=16;UpdateNavPath();assert(searches==count);assert(navPrepPathPoints.front().x==1);
 routeHasDoor=false;current=&node1;tick+=100;UpdateNavPath();assert(navPrepPathLabel=="CELL reachable");
 navTargets[2].held=true;tick+=100;UpdateNavPath();assert(navPrepPathLabel=="Generator (door)");
 navTargets[2].held=false;tick+=100;UpdateNavPath();assert(navPrepPathLabel=="CELL reachable");
 G::navUpdateIntervalMs=1000;count=searches;tick+=200;UpdateNavPath();assert(searches==count);
 tick+=1000;UpdateNavPath();assert(searches>count);
 G::navUpdateIntervalMs=0;tick+=100;UpdateNavPath();count=searches;tick+=16;UpdateNavPath();assert(searches==count);
 current=nullptr;tick+=16;UpdateNavPath();assert(!navPathPoints.empty());
 tick+=800;UpdateNavPath();assert(navPathPoints.empty());current=&node1;tick+=100;UpdateNavPath();
 generator.powered=true;tick+=16;UpdateNavPath();assert(navPrepPathPoints.empty());
 NavTarget gen=main;gen.label="Generator A";gen.generatorTarget=true;gen.identity=10;gen.position={20,0,0};gen.node=&node2;
 NavTarget genB=gen;genB.label="Generator B";genB.identity=11;genB.node=&node3;genB.position={30,0,0};
 cell.mainObjective=true;cell.held=false;navTargets={gen,genB,cell};tick+=100;UpdateNavPath();assert(navPathLabel==cell.label);
 navTargets[2].held=true;tick+=100;UpdateNavPath();assert(navPathLabel=="Generator A");
 navTargets[0].solved=true;tick+=100;UpdateNavPath();assert(navPathLabel=="Generator B");
 navTargets[2].held=false;tick+=100;UpdateNavPath();assert(navPathLabel==cell.label);
 navTargets[0].layer=1;navTargets[1].layer=1;navTargets[2].layer=1;navSelectedLayer=1;tick+=100;UpdateNavPath();assert(navPathLabel==cell.label);
 navSelectedLayer=0;tick+=100;UpdateNavPath();assert(navPathPoints.empty());
 G::player.fields._.m_dimensionIndex=app::D1;tick+=16;UpdateNavPath();assert(navPathPoints.empty()&&navPrepPathPoints.empty());
 std::cout<<"PASS: blocked CELL excluded, reachable CELL selected, teammate carry/drop, door-node persistence, per-frame head, 1000ms cadence, power completion, dimension invalidation\n";
}
