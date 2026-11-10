#pragma once
#include <vector>
#include <queue>
#include <cmath>
#include <limits>
#include <algorithm>
#include <cstdint>

namespace FineNav {
struct Point { float x, y, z; };
inline float Distance(Point a, Point b) {
    const float x=a.x-b.x, y=a.y-b.y, z=a.z-b.z;
    return std::sqrt(x*x+y*y+z*z);
}
struct Edge {
    uint32_t to;
    float cost;
    std::vector<Point> corners;
    uintptr_t gate = 0;
};
struct Vertex {
    Point position;
    uintptr_t room = 0;
    std::vector<Edge> edges;
};
struct Result {
    bool found = false;
    float cost = 0;
    std::vector<uint32_t> vertices;
    std::vector<uint32_t> edges;
    size_t expanded = 0;
};
// All edge weights must dominate their endpoint chord; then Euclidean A* is admissible.
inline Result Search(const std::vector<Vertex>& graph, uint32_t start, uint32_t goal, bool astar) {
    Result out;
    if (start>=graph.size() || goal>=graph.size()) return out;
    struct Entry { float priority, cost; uint32_t node; };
    auto greater=[](const Entry& a,const Entry& b){ return a.priority>b.priority; };
    std::priority_queue<Entry,std::vector<Entry>,decltype(greater)> queue(greater);
    std::vector<float> distance(graph.size(),std::numeric_limits<float>::infinity());
    std::vector<uint32_t> parent(graph.size(),UINT32_MAX), edgeIndex(graph.size(),UINT32_MAX);
    auto heuristic=[&](uint32_t node){ return astar?Distance(graph[node].position,graph[goal].position):0.0f; };
    distance[start]=0; queue.push({heuristic(start),0,start});
    while(!queue.empty()) {
        const auto item=queue.top();queue.pop();
        if(item.cost>distance[item.node]) continue;
        ++out.expanded;
        if(item.node==goal) {
            out.found=true;out.cost=item.cost;
            for(uint32_t n=goal;n!=start;n=parent[n]) {
                out.vertices.push_back(n);out.edges.push_back(edgeIndex[n]);
            }
            out.vertices.push_back(start);
            std::reverse(out.vertices.begin(),out.vertices.end());
            std::reverse(out.edges.begin(),out.edges.end());
            return out;
        }
        for(uint32_t i=0;i<graph[item.node].edges.size();++i) {
            const auto& edge=graph[item.node].edges[i];
            if(edge.to>=graph.size() || !std::isfinite(edge.cost) || edge.cost<0) continue;
            const float chord=Distance(graph[item.node].position,graph[edge.to].position);
            // Never silently accept an edge that breaks A*'s heuristic contract.
            if(edge.cost+0.001f<chord) continue;
            const float next=item.cost+edge.cost;
            if(next<distance[edge.to]) {
                distance[edge.to]=next;parent[edge.to]=item.node;edgeIndex[edge.to]=i;
                queue.push({next+heuristic(edge.to),next,edge.to});
            }
        }
    }
    return out;
}
inline bool Equivalent(const Result& a,const Result& b) {
    return a.found==b.found && (!a.found || std::fabs(a.cost-b.cost)<=0.001f*(std::max)(1.0f,b.cost));
}
}
