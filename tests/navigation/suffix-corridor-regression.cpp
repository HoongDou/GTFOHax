#include <vector>
#include <cassert>
#include <iostream>
struct Point{int id;};
int main(){
 // A locked prefix remains in order, while the complete post-door corridor
 // replaces approximate room-centre anchors rather than joining straight to target.
 std::vector<Point> anchors{{0},{1},{2},{3},{4}};
 const size_t lastPrerequisite=1;
 std::vector<Point> suffix{{1},{8},{9},{4}};
 std::vector<Point> result(anchors.begin(),anchors.begin()+lastPrerequisite+1);
 result.insert(result.end(),suffix.begin()+1,suffix.end());
 assert(result.size()==5);
 assert(result[0].id==0&&result[1].id==1&&result[2].id==8&&result[3].id==9&&result[4].id==4);
 std::cout<<"PASS: locked portal prefix preserved, complete suffix corners retained once, final target preserved\n";
}
