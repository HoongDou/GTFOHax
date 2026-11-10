#include <vector>
#include <cmath>
#include <cassert>
#include <iostream>
namespace app{struct Vector3{float x,y,z;};}
float Distance3(app::Vector3 a,app::Vector3 b){return std::fabs(a.x-b.x);}
int mode=0;bool AppendWalkPath(const app::Vector3&,const app::Vector3& to,std::vector<app::Vector3>& out){if(mode==1 || (mode==2&&to.x==20))return false;out.push_back({to.x-0.25f,to.y,to.z});return true;}
    static bool RefineWalkPolyline(std::vector<app::Vector3>& points, bool preserveCourseRoute = false)
    {
        if (points.size() < 2) return false;
        bool complete = true;
        std::vector<app::Vector3> refined{points.front()};
        for (size_t i = 1; i < points.size(); ++i)
        {
            const size_t before = refined.size();
            if (!AppendWalkPath(refined.back(), points[i], refined))
            {
                refined.resize(before);
                complete = false;
                if (!preserveCourseRoute) return false;
            }
            // NavMesh endpoints may be projected onto the floor. Keep the exact graph anchor/OBJ.
            if (Distance3(refined.back(), points[i]) > 0.05f)
                refined.push_back(points[i]);
        }
        points = std::move(refined);
        return complete;
    }

int main(){for(int m=0;m<3;++m){mode=m;std::vector<app::Vector3>p{{0,0,0},{10,0,0},{20,0,0},{30,0,0}};bool ok=RefineWalkPolyline(p,true);assert(p.back().x==30);assert(p.front().x==0);assert(p.size()>=4);assert(ok==(m==0));}mode=1;std::vector<app::Vector3>p{{0,0,0},{30,0,0}};assert(!RefineWalkPolyline(p));assert(p.size()==2&&p.back().x==30);std::cout<<"PASS: first/middle/all failure preserves cyan OBJ; strict prep reports failure; projected target restored\n";}