// SPDX-License-Identifier: AGPL-3.0-only
// Cross-platform test of the exact scene guard used before native compositing.
// No game process, injected code, network, graphics or target client needed.
#include "folder_frames.h"
#include <vector>
#include <cassert>
#include <cstdio>

struct Model { uint64_t hash; };
struct Sprite {
    unsigned kind, axis;
    const Model *model;
    unsigned color;
    const unsigned *data;
    struct {const unsigned *icon;} anchor;
    int parent;
};
using Scene=std::vector<Sprite>;
int main() {
    const Model folder{0xc75bc4ad682e9eeaull}, wrench{0x065f7f4c2f161a10ull}, table{0xce02fff5ed0ca811ull};
    unsigned a=1, b=2, aCopy=1, zero=0;
    const Sprite base{68,0,&folder,~0u,&a,{&a},-1}, nullChild{0,0,nullptr,~0u,&zero,{nullptr},-1};
    auto guard=[](Scene &s){FolderFrames::keepStandalone(s,68,[](const unsigned* id){return *id;});};
    { Scene s{base}; guard(s); assert(s[0].model==&folder); }
    for(bool reversed:{false,true}) {
        Sprite label=nullChild;label.data=&aCopy; // same id, no known art required
        Scene s=reversed?Scene{label,base}:Scene{base,label};guard(s);
        assert(!s[reversed?1:0].model);
    }
    { Scene s{base,nullChild};s[1].parent=0;guard(s);assert(!s[0].model); }
    { Scene s{base,nullChild};s[1].anchor.icon=&aCopy;guard(s);assert(!s[0].model); }
    { Scene s{base,nullChild,nullChild};s[1].color=0;s[1].parent=0;s[2].parent=1;
      guard(s);assert(!s[0].model); }
    { Scene s{base,base};guard(s);assert(!s[0].model&&!s[1].model); }
    { Scene s{base,nullChild};s[1].parent=0;s[1].color=0;guard(s);assert(s[0].model==&folder); }
    { Scene s{base,base};s[1].data=&b;s[1].anchor.icon=&b;guard(s);
      assert(s[0].model==&folder && s[1].model==&folder); }
    for(bool reversed:{false,true}) for(bool paper:{false,true}) {
        Sprite tool=base,neighbor=base,desk=base;
        tool.model=neighbor.model=&wrench; tool.data=&aCopy; neighbor.data=&b;neighbor.anchor.icon=&b;
        desk.kind=3;desk.model=&table;desk.data=&b;desk.anchor.icon=&b;
        Scene s=reversed?Scene{tool,base}:Scene{base,tool};
        if(paper){auto note=nullChild;note.data=&aCopy;note.color=0xff00ffffu;s.push_back(note);}
        s.push_back(neighbor);s.push_back(desk);guard(s);
        assert(!s[0].model && !s[1].model && !s[0].kind && !s[1].kind);
        assert(s[s.size()-2].model==&wrench && s.back().model==&table);
    }
    { Scene s{base,base};s[1].kind=3;s[1].model=&table;guard(s);
      assert(!s[0].model && s[1].model==&table && s[1].kind==3); }
    puts("Folder scene guard: standalone/neighbor preserved; duplicate identity, anchor, child, nested layer and separate overlay refused.");
}
