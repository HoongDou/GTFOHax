#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <queue>
#include <algorithm>
#include <string>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cassert>
#include <iostream>
namespace app {
enum eDimensionIndex__Enum{D0};struct Vector3{float x=0,y=0,z=0;};
struct AIG_CourseNode{int id;Vector3 pos;std::vector<void*> portals;};
struct LG_PowerGenerator_Core{bool powered=false;Vector3 pos;};
struct DCState{struct{int status=2;}m_currentState;};struct LG_GenericTerminalItem{Vector3 pos;};
struct LG_BulkheadDoorController_Core{struct{DCState* m_stateReplicator;LG_GenericTerminalItem* m_terminalItem;}fields;AIG_CourseNode* node;};
Vector3 AIG_CourseNode_get_Position(AIG_CourseNode* n,void*){return n->pos;}
AIG_CourseNode* sample=nullptr;bool AIG_CourseNode_TryGetCourseNode(eDimensionIndex__Enum,Vector3,float,AIG_CourseNode** n,void*){*n=sample;return *n!=nullptr;}
Vector3 LG_GenericTerminalItem_get_LocatorBeaconPosition(LG_GenericTerminalItem* t,void*){return t->pos;}
AIG_CourseNode* LG_BulkheadDoorController_Core_get_SpawnNode(LG_BulkheadDoorController_Core* dc,void*){return dc->node;}
}
struct Portal{app::AIG_CourseNode*a,*b;int status=10;bool weak=false;uint32_t key=0;app::LG_PowerGenerator_Core* gen=nullptr;app::LG_BulkheadDoorController_Core* dc=nullptr;};
struct NavTarget{std::string label;app::Vector3 position;int nodeDistance=0;bool solved=false,hasNode=true,held=false,isCell=false,mainObjective=true,generatorTarget=false;int layer=0,chain=0;uintptr_t identity=0;app::AIG_CourseNode* node=nullptr;};
enum class DoorRouteState{Passable,Prerequisite,Scan,Unknown,Blocked};enum class RouteSearchResult{Found,NoPath,Unknown};enum class KeyLocation{NotObserved,OnGround,Carried};
float Distance3(const app::Vector3&a,const app::Vector3&b){return std::sqrt((a.x-b.x)*(a.x-b.x)+(a.z-b.z)*(a.z-b.z));}
int DoorStatusOf(void*p,bool& weak){weak=static_cast<Portal*>(p)->weak;return static_cast<Portal*>(p)->status;}
void* FieldPtrOf(void*p,const char*n){if(!p)return nullptr;if(!strcmp(n,"m_portals"))return &static_cast<app::AIG_CourseNode*>(p)->portals;auto e=static_cast<Portal*>(p);if(!strcmp(n,"m_nodeA"))return e->a;if(!strcmp(n,"m_nodeB"))return e->b;return e;}
int ListSizeOf(void*p){return static_cast<std::vector<void*>*>(p)->size();}void*ListItemOf(void*p,int i){return (*static_cast<std::vector<void*>*>(p))[i];}
bool DoorStatusIsPassable(int s){return s==1||s==9||s==10||s==11||s==16;}float PortalExtraCost(void*p){auto s=static_cast<Portal*>(p)->status;return s==10?0:15;}
bool GeneratorNeedsPower(app::LG_PowerGenerator_Core*g){return g&&!g->powered;}bool IsUnityObjectAlive(void*p){return p!=nullptr;}
bool GetGeneratorCorePosition(app::LG_PowerGenerator_Core*g,app::Vector3&p){p=g->pos;return true;}
app::LG_PowerGenerator_Core*NeededGeneratorForPortal(void*p){return static_cast<Portal*>(p)->gen;}
void ReadDoorLockRequirement(void*p,uint32_t&k,uint32_t&b,bool&scan,app::LG_BulkheadDoorController_Core**dc=nullptr){auto e=static_cast<Portal*>(p);k=e->key;b=0;scan=e->status==4;if(dc)*dc=e->dc;}
KeyLocation keyState=KeyLocation::OnGround;app::Vector3 keyPos;KeyLocation FindWorldKeyById(uint32_t,app::Vector3&p,std::string&l){p=keyPos;l="Key";return keyState;}
    static DoorRouteState ClassifyPortal(void* portal)
    {
        if (!portal) return DoorRouteState::Unknown;
        bool breakable = true;
        const int status = DoorStatusOf(portal, breakable);
        if (status == 2 || status == 7) return DoorRouteState::Blocked;
        if (status == 3 || status == 4 || status == 5 || status == 6 || status == 8 || status == 15)
            return DoorRouteState::Prerequisite;
        if (status == 12 || status == 13 || status == 14)
            return breakable ? DoorRouteState::Passable : DoorRouteState::Unknown;
        if (DoorStatusIsPassable(status)) return DoorRouteState::Passable;
        // A portal with no physical door is an ordinary graph connection.
        if (!FieldPtrOf(portal, "m_door") && !FieldPtrOf(portal, "m_gate"))
            return DoorRouteState::Passable;
        return DoorRouteState::Unknown;
    }

    static bool FindCoursePath(app::AIG_CourseNode* from, app::AIG_CourseNode* to,
                               std::vector<app::AIG_CourseNode*>& outChain, float& outLength,
                               std::vector<void*>* outPortals = nullptr,
                               int* outVisited = nullptr, bool reachableOnly = false, RouteSearchResult* result = nullptr)
    {
        if (result) *result = RouteSearchResult::Unknown;
        outChain.clear();
        if (outPortals) outPortals->clear();
        if (!from || !to)
            return false;

        std::unordered_map<app::AIG_CourseNode*, float> dist;
        std::unordered_map<app::AIG_CourseNode*, app::AIG_CourseNode*> parent;
        std::unordered_map<app::AIG_CourseNode*, void*> parentPortal;
        auto worse = [](const std::pair<float, app::AIG_CourseNode*>& a, const std::pair<float, app::AIG_CourseNode*>& b) {
            return a.first > b.first;
        };
        std::priority_queue<std::pair<float, app::AIG_CourseNode*>,
            std::vector<std::pair<float, app::AIG_CourseNode*>>, decltype(worse)> queue(worse);

        dist[from] = 0.0f;
        parent[from] = nullptr;
        queue.push({ 0.0f, from });

        int visited = 0;
        bool found = (from == to);
        bool unknownEdge = false;

        while (!queue.empty() && !found && visited < 4096)
        {
            auto [cost, node] = queue.top();
            queue.pop();
            if (cost > dist[node])
                continue;
            visited++;
            if (node == to) { found = true; break; }

            auto portals = FieldPtrOf(node, "m_portals");
            const int32_t portalCount = ListSizeOf(portals);
            const app::Vector3 nodePos = app::AIG_CourseNode_get_Position(node, NULL);

            for (int32_t i = 0; i < portalCount && i < 64; i++)
            {
                auto portal = ListItemOf(portals, i);
                if (!portal)
                    continue;
                auto nodeA = reinterpret_cast<app::AIG_CourseNode*>(FieldPtrOf(portal, "m_nodeA"));
                auto nodeB = reinterpret_cast<app::AIG_CourseNode*>(FieldPtrOf(portal, "m_nodeB"));
                if (!nodeA || !nodeB)
                    continue;
                app::AIG_CourseNode* other = (nodeA == node) ? nodeB : nodeA;
                if (other == node || (nodeA != node && nodeB != node))
                    continue;

                const auto state = ClassifyPortal(portal);
                if (state == DoorRouteState::Unknown) unknownEdge = true;
                if (state == DoorRouteState::Blocked
                    || (reachableOnly && state != DoorRouteState::Passable))
                    continue;
                // Main routing can show prerequisites; prep routing must not cross them.
                const float weight = Distance3(nodePos, app::AIG_CourseNode_get_Position(other, NULL))
                                   + PortalExtraCost(portal);
                const float next = cost + weight;

                auto it = dist.find(other);
                if (it == dist.end() || next < it->second)
                {
                    dist[other] = next;
                    parent[other] = node;
                    parentPortal[other] = portal;
                    queue.push({ next, other });

                }
            }
        }

        if (outVisited)
            *outVisited = visited;
        if (!found)
        {
            if (result) *result = (visited >= 4096 || unknownEdge) ? RouteSearchResult::Unknown : RouteSearchResult::NoPath;
            return false;
        }
        if (result) *result = RouteSearchResult::Found;

        outChain.clear();
        for (auto* walk = to; walk; walk = parent[walk])
        {
            outChain.push_back(walk);
            if (walk == from)
                break;
        }
        std::reverse(outChain.begin(), outChain.end());
        outLength = dist[to];

        if (outPortals)
        {
            outPortals->clear();
            outPortals->push_back(nullptr);
            for (size_t i = 1; i < outChain.size(); i++)
            {
                auto it = parentPortal.find(outChain[i]);
                outPortals->push_back(it == parentPortal.end() ? nullptr : it->second);
            }
        }
        return true;
    }

bool BuildPrepPath(app::eDimensionIndex__Enum,app::AIG_CourseNode*from,const app::Vector3&pos,std::vector<app::Vector3>&out,float&len,app::AIG_CourseNode*node=nullptr,float*cost=nullptr){if(!node)node=app::sample;std::vector<app::AIG_CourseNode*>chain;float c=0;if(!FindCoursePath(from,node,chain,c,nullptr,nullptr,true))return false;out={from->pos,pos};len=c;if(cost)*cost=c;return true;}
bool HasPrepAction(DoorRouteState s){return s==DoorRouteState::Prerequisite||s==DoorRouteState::Scan;}
    struct PrepRequirement
    {
        void* portal = nullptr;
        app::Vector3 approach{};
        app::AIG_CourseNode* approachNode = nullptr;
        uint32_t key = 0;
        app::LG_PowerGenerator_Core* generator = nullptr;
        app::LG_BulkheadDoorController_Core* controller = nullptr;
        bool puzzle = false;
    };

    static PrepRequirement ReadPrepRequirement(void* portal, const app::Vector3& approach)
    {
        PrepRequirement r;
        if (!HasPrepAction(ClassifyPortal(portal))) return r;
        r.portal = portal; r.approach = approach;
        uint32_t bulkheadKey = 0;
        ReadDoorLockRequirement(portal, r.key, bulkheadKey, r.puzzle, &r.controller);
        if (!r.key) r.key = bulkheadKey;
        r.generator = NeededGeneratorForPortal(portal);
        return r;
    }

    static bool ResolvePrep(app::eDimensionIndex__Enum dimension, app::AIG_CourseNode* from,
        const PrepRequirement& r, const std::vector<NavTarget>& targets,
        std::vector<app::Vector3>& points, std::string& label, std::unordered_set<void*>& visiting, int depth = 0)
    {
        if (!r.portal || depth >= 8 || !visiting.insert(r.portal).second) return false;
        // Each recursive branch releases its portal; sibling CELL candidates may share prerequisites.
        struct Release { std::unordered_set<void*>& set; void* p; ~Release() { set.erase(p); } } release{visiting, r.portal};
        auto routeTo = [&](const app::Vector3& pos, const std::string& name, app::AIG_CourseNode* known) {
            app::AIG_CourseNode* node = known;
            if (!node)
                for (float sample : {8.0f,20.0f,40.0f})
                    if (app::AIG_CourseNode_TryGetCourseNode(dimension, pos, sample, &node, NULL) && node) break;
            if (!node) return false;
            std::vector<app::AIG_CourseNode*> chain;
            std::vector<void*> portals;
            float cost = 0;
            if (!FindCoursePath(from, node, chain, cost, &portals)) return false;
            for (size_t i = 1; i < portals.size(); ++i)
            {
                const auto state = ClassifyPortal(portals[i]);
                if (state == DoorRouteState::Unknown) return false;
                if (HasPrepAction(state))
                {
                    const auto approach = app::AIG_CourseNode_get_Position(chain[i-1], NULL);
                    auto nested = ReadPrepRequirement(portals[i], approach);
                    nested.approachNode = chain[i-1];
                    return ResolvePrep(dimension, from, nested, targets, points, label, visiting, depth + 1);
                }
            }
            float length = 0;
            if (!BuildPrepPath(dimension, from, pos, points, length, node)) return false;
            label = name; return true;
        };
        if (r.key)
        {
            app::Vector3 pos{}; std::string name;
            const auto state = FindWorldKeyById(r.key, pos, name);
            if (state == KeyLocation::NotObserved) { label = "Waiting for key data"; return false; }
            if (state == KeyLocation::OnGround) return routeTo(pos, name, nullptr);
            // The key is carried; continue at the exact controller or this side of the door.
        }
        if (r.controller)
        {
            if (!IsUnityObjectAlive(r.controller)) return false;
            auto terminal = reinterpret_cast<app::LG_GenericTerminalItem*>(r.controller->fields.m_terminalItem);
            if (!terminal || !IsUnityObjectAlive(terminal)) return false;
            const auto pos = app::LG_GenericTerminalItem_get_LocatorBeaconPosition(terminal, NULL);
            return routeTo(pos, r.key ? "Bulkhead DC (insert key)" : "Bulkhead DC (scan)",
                app::LG_BulkheadDoorController_Core_get_SpawnNode(r.controller, NULL));
        }
        if (r.generator && GeneratorNeedsPower(r.generator))
        {
            bool carried = false;
            for (const auto& t : targets) if (t.isCell && t.held && !t.solved) carried = true;
            if (carried)
            {
                app::Vector3 pos{};
                return GetGeneratorCorePosition(r.generator, pos) && routeTo(pos, "Generator (door)", nullptr);
            }
            const NavTarget* best = nullptr;
            int bestClass = 3; float bestCost = FLT_MAX;
            for (const auto& t : targets)
            {
                if (!t.isCell || t.solved || t.held || !t.node) continue;
                std::vector<app::AIG_CourseNode*> chain; float cost = 0;
                int category = 0;
                if (!FindCoursePath(from, t.node, chain, cost, nullptr, nullptr, true))
                { category = 1; if (!FindCoursePath(from, t.node, chain, cost)) continue; }
                cost += Distance3(t.position, app::AIG_CourseNode_get_Position(t.node, NULL));
                if (category < bestClass || (category == bestClass && cost < bestCost))
                { best = &t; bestCost = cost; bestClass = category; }
            }
            return best && routeTo(best->position, best->label, best->node);
        }
        return routeTo(r.approach, r.puzzle ? "Door scan" : "Door (key carried)", r.approachNode);
    }

int main(){
app::AIG_CourseNode a{0,{0,0,0}},b{1,{10,0,0}},c{2,{20,0,0}};Portal ab{&a,&b},bc{&b,&c};a.portals={&ab};b.portals={&ab,&bc};c.portals={&bc};std::vector<app::AIG_CourseNode*>chain;float cost;RouteSearchResult result;
ab.status=2;assert(!FindCoursePath(&a,&c,chain,cost,nullptr,nullptr,false,&result)&&result==RouteSearchResult::NoPath);
ab.status=3;ab.key=1;assert(FindCoursePath(&a,&c,chain,cost));assert(!FindCoursePath(&a,&c,chain,cost,nullptr,nullptr,true));
ab.status=7;assert(!FindCoursePath(&a,&c,chain,cost));ab.status=16;assert(FindCoursePath(&a,&c,chain,cost,nullptr,nullptr,true));
ab.status=-1;assert(!FindCoursePath(&a,&c,chain,cost,nullptr,nullptr,true,&result)&&result==RouteSearchResult::Unknown);ab.status=10;ab.key=0;assert(HasPrepAction(DoorRouteState::Scan));assert(!HasPrepAction(DoorRouteState::Passable));
app::sample=&a;keyPos=a.pos;PrepRequirement r;r.portal=&bc;r.key=1;r.approach=b.pos;std::vector<NavTarget>targets;std::vector<app::Vector3>points;std::string label;std::unordered_set<void*>visiting;
keyState=KeyLocation::NotObserved;assert(!ResolvePrep(app::D0,&a,r,targets,points,label,visiting));assert(label=="Waiting for key data");
keyState=KeyLocation::OnGround;assert(ResolvePrep(app::D0,&a,r,targets,points,label,visiting)&&label=="Key");
keyState=KeyLocation::Carried;assert(ResolvePrep(app::D0,&a,r,targets,points,label,visiting));
keyState=KeyLocation::OnGround;app::sample=&c;bc.status=3;bc.key=1;assert(!ResolvePrep(app::D0,&a,r,targets,points,label,visiting));assert(visiting.empty());
app::sample=&a;app::DCState state;app::LG_GenericTerminalItem terminal{a.pos};app::LG_BulkheadDoorController_Core dc{{&state,&terminal},&a};r.key=0;r.controller=&dc;assert(ResolvePrep(app::D0,&a,r,targets,points,label,visiting)&&label=="Bulkhead DC (scan)");
bc.status=4;bc.key=0;app::sample=&a;r=ReadPrepRequirement(&bc,a.pos);r.approachNode=&a;assert(r.puzzle);assert(ResolvePrep(app::D0,&a,r,targets,points,label,visiting)&&label=="Door scan");
std::cout<<"PASS: blocked/unknown/opening doors, conditional cyan, strict prep, missing/carried keys, recursion cycle and bulkhead scan target\n";
}
