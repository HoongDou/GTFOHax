#include <vector>
#include <cmath>
#include <cassert>
#include <iostream>
namespace app{struct Vector3{float x,y,z;};}
float Distance3(app::Vector3 a,app::Vector3 b){return std::sqrt((a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y)+(a.z-b.z)*(a.z-b.z));}
bool FiniteRoutePoint(app::Vector3 a){return std::isfinite(a.x);}
int calls=0;bool AppendWalkPath(const app::Vector3&,const app::Vector3&,std::vector<app::Vector3>&p,bool partial=false){++calls;if(calls==1&&partial){p.push_back({0,2,10});p.push_back({10,2,10});p.push_back({10,0,20});}return false;}
    static bool RefineWalkPolyline(std::vector<app::Vector3>& points, bool preserveCourseRoute = false)
    {
        if (points.size() < 2) return false;
        // Prefer one complete walking corridor: intermediate room/portal centres may sit across a wall.
        std::vector<app::Vector3> whole{points.front()};
        if(FiniteRoutePoint(points.back()) && AppendWalkPath(points.front(),points.back(),whole,preserveCourseRoute))
        {
            if(Distance3(whole.back(),points.back())>0.05f)whole.push_back(points.back());
            points=std::move(whole);return true;
        }
        const bool partialPrefix=whole.size()>1;
        bool complete = !partialPrefix;
        std::vector<app::Vector3> refined=partialPrefix?whole:std::vector<app::Vector3>{points.front()};
        size_t resume=1;
        if(partialPrefix) {
            float nearest=FLT_MAX;
            for(size_t i=1;i<points.size();++i) {
                const float distance=Distance3(whole.back(),points[i]);
                if(distance<nearest){nearest=distance;resume=i;}
            }
        }
        for (size_t i = resume; i < points.size(); ++i)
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

int main(){std::vector<app::Vector3>p{{0,0,0},{10,0,20},{30,0,20}};assert(!RefineWalkPolyline(p,true));assert(p[1].z==10&&p[1].y==2);assert(p[2].x==10&&p[2].y==2);assert(p.back().x==30);std::cout<<"PASS: partial Z corridor corners and vertical change retained; objective continuation preserved\n";}