#include <vector>
#include <cmath>
#include <cassert>
#include <iostream>
namespace app{struct Vector3{float x,y,z;};}
float Distance3(app::Vector3 a,app::Vector3 b){return std::sqrt((a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y)+(a.z-b.z)*(a.z-b.z));}
bool FiniteRoutePoint(app::Vector3 p){return std::isfinite(p.x);}
std::vector<app::Vector3> requested;
bool AppendWalkPath(const app::Vector3&a,const app::Vector3&b,std::vector<app::Vector3>&out,bool partial=false){requested.push_back(b);if(requested.size()==1){out.push_back({0,0,8});out.push_back({8,1,8});return false;}out.push_back(b);return true;}
    static bool RefineWalkPolyline(std::vector<app::Vector3>& points, bool preserveCourseRoute = false)
    {
        if (points.size() < 2) return false;
        // The course chain owns portal order. Never attach a global partial endpoint to a nearby
        // later portal: vertically adjacent doors may be spatially close but topologically distinct.
        bool complete = true;
        std::vector<app::Vector3> refined{points.front()};
        for (size_t i = 1; i < points.size(); ++i)
        {
            if (!FiniteRoutePoint(points[i])) { refined.push_back(points[i]);complete=false;continue; }
            if (!FiniteRoutePoint(refined.back())) {refined.push_back(points[i]);continue;}
            const size_t before = refined.size();
            if (!AppendWalkPath(refined.back(), points[i], refined,preserveCourseRoute))
            {
                // Partial results contain valid corners up to the disconnected/closed boundary.
                if(!preserveCourseRoute)refined.resize(before);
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

int main(){std::vector<app::Vector3>p{{0,0,0},{10,1,10},{10,5,10},{50,0,0}};assert(!RefineWalkPolyline(p,true));assert(requested.size()==3);assert(requested[0].y==1&&requested[1].y==5);assert(p[1].z==8);size_t low=99,high=99;for(size_t i=0;i<p.size();++i){if(p[i].x==10&&p[i].y==1)low=i;if(p[i].x==10&&p[i].y==5)high=i;}assert(low<high);assert(p.back().x==50);std::cout<<"PASS: stacked doors preserve low/high portal order, partial Z corners and final target\n";}