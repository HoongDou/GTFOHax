#include <vector>
#include <cassert>
#include <iostream>
struct V {float x,y,z;};
// Production AppendWalkPath takes inputs by value: callers may pass output.back().
static V cached;
static void append(V from,V to,std::vector<V>& output) {
    for(int i=0;i<128;++i) output.push_back({float(i),0,0});
    cached=from; output.push_back(to);
}
int main(){std::vector<V> p;p.reserve(1);p.push_back({42,2,3});
 append(p.back(),V{99,0,0},p);assert(cached.x==42&&cached.y==2&&cached.z==3);
 std::cout<<"PASS: aliased endpoint survives forced vector reallocation; copied cache key remains stable\n";}
