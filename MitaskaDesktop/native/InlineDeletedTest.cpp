#include "InlineDeleted.h"
#include <cstdio>
#define CHECK(x) do { if(!(x)) { std::fprintf(stderr,"Failed at %d\n",__LINE__);return 1; } } while(false)
using namespace MitaskaDesktop;
int main() {
    const std::vector<InlineLivePosition> live = {{10,100},{14,100},{20,200},{0,300}};
    const std::vector<InlineDeletedPosition> copies = {{14,100},{12,100},{11,100},{5,50},{21,220},{12,100},{-1,100}};
    auto rows = placeDeletedCopies(live,copies,false,false);
    CHECK(rows.size()==2 && rows[0].before==1 && rows[0].copy==2 && rows[1].before==1 && rows[1].copy==1);
    rows=placeDeletedCopies(live,copies,true,true);
    CHECK(rows.size()==4 && rows[0].before==0 && rows[3].before==3);
    CHECK(placeDeletedCopies({},copies,false,true).empty());
    CHECK(placeDeletedCopies({},copies,true,true).size()==5);
    CHECK(placeDeletedCopies(live,{{14,100}},true,true).empty());
    CHECK(placeDeletedCopies({{0,100}},{{1,90}},false,false).empty());
    CHECK(placeDeletedCopies({{0,100}},{{1,90}},true,true).at(0).before==0);
    CHECK(placeDeletedCopies({{10,100},{11,100}},{{12,100}},true,false).empty());
}
