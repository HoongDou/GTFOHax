#include "../../GTFOHax/hacks/fine-nav.h"
#include <cassert>
#include <random>
#include <iostream>
int main() {
    std::mt19937 rng(42);
    for(int run=0;run<80;++run) {
        std::vector<FineNav::Vertex> g(60);
        for(auto& n:g) n.position={float(rng()%100),float(rng()%20),float(rng()%100)};
        for(uint32_t a=0;a<g.size();++a)
            for(uint32_t b=0;b<g.size();++b)
                if(a!=b && rng()%13==0) {
                    FineNav::Edge e;e.to=b;e.cost=FineNav::Distance(g[a].position,g[b].position)+float(rng()%20);
                    g[a].edges.push_back(e);
                }
        for(int j=0;j<20;++j) {
            const uint32_t a=rng()%60,b=rng()%60;
            auto astar=FineNav::Search(g,a,b,true), dijkstra=FineNav::Search(g,a,b,false);
            assert(FineNav::Equivalent(astar,dijkstra));
            if(astar.found) {
                float cost=0;
                for(size_t k=0;k<astar.edges.size();++k) cost+=g[astar.vertices[k]].edges[astar.edges[k]].cost;
                assert(std::fabs(cost-astar.cost)<0.01f);
            }
        }
    }
    std::vector<FineNav::Vertex> g(2);g[0].position={0,0,0};g[1].position={10,0,0};
    g[0].edges.push_back({1,1,{}});assert(!FineNav::Search(g,0,1,true).found);
    g[0].edges[0].cost=20;assert(FineNav::Search(g,0,1,true).cost==20);
    assert(!FineNav::Search(g,1,0,true).found);
    assert(FineNav::Search(g,0,0,true).cost==0);
    assert(!FineNav::Search(g,2,0,true).found);
    std::cout<<"PASS: 1600 deterministic A*/Dijkstra comparisons, reconstruction, directed edges, invalid chord, invalid endpoint and same node\n";
}
