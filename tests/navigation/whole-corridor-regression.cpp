#include <vector>
#include <cmath>
#include <cassert>
#include <iostream>
namespace app{struct Vector3{float x,y,z;};}
float Distance3(app::Vector3 a,app::Vector3 b){return std::sqrt((a.x-b.x)*(a.x-b.x)+(a.z-b.z)*(a.z-b.z));}
bool FiniteRoutePoint(app::Vector3 a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);}
bool succeed=true;int calls=0;bool AppendWalkPath(const app::Vector3& a,const app::Vector3& b,std::vector<app::Vector3>&out){++calls;if(!succeed)return false;out.push_back({a.x,a.y,b.z});out.push_back(b);return true;}
    static bool RefineWalkPolyline(std::vector<app::Vector3>& points, bool preserveCourseRoute = false)
    {
        if (points.size() < 2) return false;
        // Prefer one complete walking corridor: intermediate room/portal centres may sit across a wall.
        std::vector<app::Vector3> whole{points.front()};
        if(FiniteRoutePoint(points.back()) && AppendWalkPath(points.front(),points.back(),whole))
        {
            if(Distance3(whole.back(),points.back())>0.05f)whole.push_back(points.back());
            points=std::move(whole);return true;
        }
        bool complete = true;
        std::vector<app::Vector3> refined{points.front()};
        for (size_t i = 1; i < points.size(); ++i)
        {
            if (!FiniteRoutePoint(points[i])) { refined.push_back(points[i]);complete=false;continue; }
            if (!FiniteRoutePoint(refined.back())) {refined.push_back(points[i]);continue;}
            const size_t before = refined.size();
            if (!AppendWalkPath(refined.back(), points[i], refined))
            {
                refined.resize(before);
                complete = false;
                if (!preserveCourseRoute) return false;
                refined.push_back(points[i]);
                continue;
            }
            // NavMesh endpoints may be projected onto the floor. Keep the exact graph anchor/OBJ.
            if (FiniteRoutePoint(refined.back()) && Distance3(refined.back(), points[i]) <= 0.2f)
                refined.push_back(points[i]);
            else if (Distance3(refined.back(), points[i]) > 0.05f)
            {
                refined.push_back(points[i]);
            }

        }
        points = std::move(refined);
        return complete;
    }

int main(){std::vector<app::Vector3>p{{0,0,0},{9,0,1},{10,0,10}};assert(RefineWalkPolyline(p,true));assert(calls==1&&p.size()==3&&p[1].x==0&&p[1].z==10);succeed=false;p={{0,0,0},{9,0,1},{10,0,10}};assert(!RefineWalkPolyline(p,true));assert(p.size()==3&&p.back().x==10);std::cout<<"PASS: complete right-turn corridor replaces incorrect intermediate anchor; failed refinement keeps continuous target route\n";}