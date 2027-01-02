// SPDX-License-Identifier: AGPL-3.0-only
// Independent source-composed exact Skirt geometry, not palette admission.
#include "check_character_clothing_profile.h"
#include <fstream>
#include <iostream>

int main(int argc,char**argv) {
    using namespace CharacterModel;
    using namespace CharacterLayers;
    using namespace CharacterClothing;
    using CharacterPresets::Cut;
    auto require=[](bool ok,const char*msg){if(!ok)throw std::runtime_error(msg);};
    try {
        require(argc==2,"expected pinned fixture file");
        std::ifstream input(argv[1],std::ios::binary);
        std::vector<ShortSkirtSourceFrames> frames(6);
        for(auto&f:frames)require(bool(input.read(reinterpret_cast<char*>(f.data()),sizeof f)),"incomplete fixture");
        require(input.peek()==std::char_traits<char>::eof(),"unexpected fixture data");
        // Use the same production geometry suite, including skin clearance,
        // ring seams and sampled hem texels, for every actual source/fit.
        checkCharacterClothingProfile(frames);
        PresetMeshCache cache;
        std::array<Profile,2> reference{};
        std::cout<<"fit\tpalette\tnative_views\tprofile\tfaces\twall_faces\topaque_texels\tmesh_reused\n";
        for(unsigned i=0;i<frames.size();++i){
            const unsigned fit=i/3,color=i%3;
            Atlas a;
            a.rgba.assign(size_t(width)*height*4,0);
            a.roles=CharacterLayers::bit(Role::Uniform);
            unsigned opaque=0;
            for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y){
                const auto*p=frames[i][d].data()+128*y;
                std::copy_n(p,128,a.rgba.data()+4*((size_t(row(Role::Uniform))*32+y)*width+32*d));
                for(unsigned x=0;x<32;++x){
                    require(p[4*x+3]==0||p[4*x+3]==255,"fractional alpha outside known source");
                    opaque+=p[4*x+3]==255;
                }
            }
            const auto raw=a.rgba;
            auto p=profile(Kind::Uniform,a,Cut::Skirt,&cache);
            require(p.supported&&!p.faces.empty()&&a.rgba==raw,"material changed or fit failed");
            unsigned lower=0;
            for(const auto&f:p.faces)lower+=f.part==Part::Pelvis;
            require(lower==56&&p.bottom==25,"wrong skirt geometry");
            const bool reused=color&&&p.faces[0]==&reference[fit].faces[0];
            if(!color)reference[fit]=p;
            else require(reused,"recolour allocated another mesh for same source shape");
            require(p.faces.size()==reference[fit].faces.size(),"recolour changed depth/geometry");
            // Distinct upper fits must not use the other fit's face buffer.
            if(fit)require(&p.faces[0]!=&reference[0].faces[0],"different fit incorrectly shared mesh");
            std::cout<<(fit?"female_top":"native")<<'\t'<<
                (color==0?"#b3b3b3":color==1?"#b3b3b4":"#65b8e5")<<"\t4\tSkirt\t"
                <<p.faces.size()<<'\t'<<lower<<'\t'<<opaque<<'\t'<<reused<<'\n';
        }
        // Return to the first palette after both fits and other colors.
        Atlas a;a.rgba.assign(size_t(width)*height*4,0);a.roles=CharacterLayers::bit(Role::Uniform);
        for(unsigned d=0;d<4;++d)for(unsigned y=0;y<32;++y)
            std::copy_n(frames[0][d].data()+128*y,128,a.rgba.data()+
                4*((size_t(row(Role::Uniform))*32+y)*width+32*d));
        const auto restored=profile(Kind::Uniform,a,Cut::Skirt,&cache);
        require(restored.supported&&&restored.faces[0]==&reference[0].faces[0],"return palette did not reuse mesh");
    }catch(const std::exception&e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
