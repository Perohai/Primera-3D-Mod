// SPDX-License-Identifier: AGPL-3.0-only
// CPU material fixture driver; see check_backpack_overprint_sources.py.
#include "character_backpack.h"
#include <exception>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace CharacterBackpack;
using namespace CharacterLayers;

static void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}

// Decompose a pinned bag and mask using production admission, material and
// geometry; the deliberately tiny synthetic body only supplies the frame of
// reference. This executable is not the full mannequin renderer.
int main(int argc,char**argv) {
    try {
        check(argc==2,"USAGE: executable fixture.bin");
        std::ifstream input(argv[1],std::ios::binary);
        std::array<Frames,9> bags;
        std::array<Frames,5> masks;
        input.read(reinterpret_cast<char*>(bags.data()),sizeof bags);
        check(bool(input.read(reinterpret_cast<char*>(masks.data()),sizeof masks)) &&
                    input.peek()==std::char_traits<char>::eof(),"invalid fixture");
        for(unsigned g=0;g<bags.size();++g)for(unsigned side=0;side<4;++side)
            check(fingerprint32(bags[g][side].data())==views[g][side],"wrong pinned bag group/side");
        const auto decode=[&](uint64_t key,Frame&out) {
            for(unsigned g=0;g<bags.size();++g)for(unsigned side=0;side<4;++side)
                if(views[g][side]==key){out=bags[g][side];return true;}
            return false;
        };
        std::array<Frames,6> body{};
        std::vector<Input> base;
        for(unsigned r=0;r<body.size();++r){
            base.push_back({{Role::Body,Region(r+1),1}});
            for(auto&f:body[r]){
                auto*p=f.data()+4*(32*(9+r)+15);
                p[0]=static_cast<unsigned char>(80+r);p[1]=111;p[2]=91;p[3]=255;
            }
        }
        std::array<CharacterClothing::Profile,7> profiles{};
        constexpr const char* maskNames[]={"clown","cards","sexyclown","joker","rainbow"};
        constexpr const char* bagNames[]={"backpack","satchel-norm","satchel-leather","duffel",
            "messenger","messenger_clown","messenger_hydroponics","backpack-clown","duffel-clown"};
        std::cout<<"bag_group\tnative\tmask\told\tstage1\tnew\tstrokes\tfaces\tmatched_controls\trow_policy\n";
        for(unsigned group:{0u,1u,2u,3u,4u,5u,7u,8u})for(unsigned native=0;native<4;++native){
            // Hydro is decoded as a possible Messenger alternative, not a
            // ninth fixture in the original eight-bag clown wardrobe plan.
            const Receipt receipt{32,32,native,126,1,0,0,0xffffffffu,false,true,true,bags[group][native].data()};
            PreparedMaterial material;
            check(prepareMaterial(receipt,decode,material),"source receipt refused");
            if(material.match.approximateSides){
                check(material.match.kind==CharacterBackpack::Kind::MessengerConsensus && material.paintOwners(),
                      "bounded material without candidate-local proof");
                // Derive every bit independently from raw candidate frames.
                // The union values themselves are not proof of ownership.
                for(unsigned d=0;d<4;++d)for(unsigned j=0;j<1024;++j){
                    const auto*a=bags[4][d].data()+4*j;
                    const auto*b=bags[5][d].data()+4*j;
                    const auto*c=bags[6][d].data()+4*j;
                    const bool common=a[3]==255&&std::equal(a,a+4,b)&&std::equal(a,a+4,c);
                    check(bool(material.commonOwners[d][j/32]&(uint32_t(1)<<(j%32)))==common,
                          "common owner bitmap did not match exact raw candidates");
                }
            }else check(!material.paintOwners(),"exact source receipt incorrectly marked bounded");
            auto layers=base;
            layers.push_back({{Role::Backpack,Region::None,static_cast<uint8_t>(1u<<native)}});
            const size_t bagLayer=layers.size()-1;
            layers[bagLayer].approximateOpacitySides=layers[bagLayer].approximateColorSides=
                material.match.approximateSides;

            for(unsigned mask=0;mask<masks.size();++mask){
                const auto hint=classify(fingerprint32(masks[mask][native].data()),32,32);
                const auto resolve=[&](size_t i,unsigned side,const unsigned char*&out){
                    if(i<body.size())out=body[i][side].data();
                    else if(i==bagLayer)out=material.frames[side].data();
                    else {
                        check(hint.role==Role::Detail && (side==native ||
                            expectedViewHash(hint,side)==fingerprint32(masks[mask][side].data())),
                            "flat alternate not certified from the actual received mask");
                        out=masks[mask][side].data();
                    }
                    return true;
                };
                Atlas clean,shown;
                check(buildAtlas(layers,resolve,clean),"unpainted atlas");
                const auto confirmed=fittedGeometry(clean,material.frames,material.match.shape,profiles);
                check(!confirmed.empty(),"missing original geometry");
                auto candidate=layers;candidate.push_back({hint});
                FlatSurfacePaint paint;paint.layer=bagLayer;
                paint.commonOwners=material.paintOwners();
                check(buildAtlas(candidate,resolve,shown,&paint),"layered atlas");
                const auto before=fittedGeometry(shown,material.frames,material.match.shape,profiles);
                const bool split=separateFlatPaint(shown,material.frames,paint);
                // Stage 1 allowed only fully exact bags to split. Its
                // raw-fit path for already bounded bags stayed unmodified.
                const bool stage1=!before.empty()||(!material.match.approximateSides&&split);
                const auto after=fittedGeometry(shown,material.frames,material.match.shape,profiles);

                if(!after.empty()){
                    check(after.size()==confirmed.size(),"lost geometry");
                    for(size_t i=0;i<after.size();++i){
                        const auto&a=confirmed[i];const auto&b=after[i];
                        check(a.side==b.side&&a.part==b.part,"changed native face ownership");
                        const unsigned d=CharacterModel::atlasColumn(b.side),r=surfaceRow(b,split);
                        for(unsigned j=0;j<4;++j){
                            check(a.p[j].x==b.p[j].x&&a.p[j].y==b.p[j].y&&a.p[j].z==b.p[j].z&&
                                  a.uv[j].u==b.uv[j].u&&a.uv[j].v==b.uv[j].v,"depth/native UV changed");
                            const unsigned x=unsigned(b.uv[j].u*32),y=unsigned(b.uv[j].v*32);
                            const auto*bag=material.frames[d].data()+4*(32*y+x);
                            const auto*ink=masks[mask][d].data()+4*(32*y+x);
                            const auto*tex=shown.rgba.data()+4*((r*32+y)*width+d*32+x);
                            // Source-over wall or ORIGINAL neutral cap. These
                            // pinned masks have binary ink on the bag footprint.
                            const auto*expected=(!capFace(b)&&ink[3]==255)?ink:bag;
                            check(std::equal(expected,expected+4,tex)&&bag[3]==tex[3],"display RGBA differs");
                        }
                    }
                }
                check(!stage1||!after.empty(),"previously compatible geometry lost");
                std::cout<<bagNames[group]<<'\t'<<"snew"[native]<<'\t'<<maskNames[mask]<<'\t'
                         <<!before.empty()<<'\t'<<stage1<<'\t'<<!after.empty()<<'\t'<<paint.strokes.size()<<'\t'
                         <<after.size()<<'\t'<<after.size()<<'\t'<<(split?(material.match.approximateSides?
                            "common-owner-overprint":"exact-overprint"):
                            material.match.approximateSides?"bounded-no-split":"unchanged")<<'\n';
            }
        }
    }catch(const std::exception&e){
        std::cerr<<e.what()<<'\n';return 1;
    }
}
