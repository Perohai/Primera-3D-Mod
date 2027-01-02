// SPDX-License-Identifier: AGPL-3.0-only
// Offline integration of material proof -> garment atlas -> CPU mesh cache.
// The fixture format is GPM1 from gags_material_matrix.py. No BYOND or D3D.
// A supported garment mesh is NOT an admission of the complete actor.
#include "character_presets.h"
#include "character_clothing.h"
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>

using Frame=std::array<unsigned char,4096>;
static unsigned u8(std::istream& in) {
    const int b=in.get();if(b<0)throw std::runtime_error("truncated fixture");return unsigned(b);
}
static void read(std::istream& in,void* out,size_t bytes) {
    if(!in.read(static_cast<char*>(out),std::streamsize(bytes)))throw std::runtime_error("truncated record");
}
static CharacterClothing::Kind kind(CharacterLayers::Role role) {
    using K=CharacterClothing::Kind;using R=CharacterLayers::Role;
    switch(role) {
    case R::Uniform:return K::Uniform;
    case R::Outer:return K::Outer;
    case R::Shoes:return K::Shoes;
    case R::Gloves:return K::Gloves;
    default:return K::Unknown;
    }
}
int main(int argc,char** argv) {
    try {
        if(argc!=2)throw std::runtime_error("usage: check_gags_mesh_projection matrix.gpm");
        std::ifstream in(argv[1],std::ios::binary);char magic[4];read(in,magic,4);
        if(std::string(magic,4)!="GPM1")throw std::runtime_error("bad fixture magic");
        const unsigned lo=u8(in),hi=u8(in),count=lo|(hi<<8);
        if(!count||count>10000)throw std::runtime_error("bad fixture count");
        CharacterClothing::PresetMeshCache cache;
        // Keep all returned faces alive, so a reused address cannot be a
        // new heap allocation accidentally placed at a freed address.
        std::vector<CharacterClothing::Profile> retained;
        std::set<const CharacterModel::Face*> allocations;
        unsigned admitted=0,failures=0;
        std::cout<<"id\tmaterial_admitted\tgeometry_supported\tfaces\tbuffer\n";
        std::vector<const CharacterModel::Face*> ids;
        auto previousKind=CharacterClothing::Kind::Unknown;
        for(unsigned i=0;i<count;++i) {
            const unsigned len=u8(in),observed=u8(in),forbidden=u8(in);
            if(!len||len>110||observed>3||forbidden>15)throw std::runtime_error("invalid fixture key");
            std::string name(len,' ');read(in,name.data(),len);std::array<Frame,4> source;
            for(auto& f:source)read(in,f.data(),f.size());
            const auto m=CharacterPresets::match(source[observed].data(),32,32);
            std::cout<<name<<'\t'<<bool(m);
            if(!m){std::cout<<"\t0\t0\t0\n";continue;}
            ++admitted;
            if(forbidden)throw std::runtime_error("full turnaround on a hidden channel");
            using namespace CharacterLayers;
            const auto role=Role(m.role);const auto k=kind(role);const int r=row(role);
            if(k==CharacterClothing::Kind::Unknown||r<0)throw std::runtime_error("unsupported clothing role");
            Atlas atlas;atlas.roles=bit(role);atlas.rgba.resize(size_t(width)*height*4);
            for(unsigned d=0;d<4;++d) {
                Frame material=source[observed];
                if(d!=observed&&!CharacterPresets::alternate(m,d,material.data()))
                    throw std::runtime_error("accepted match has no material");
                if(m.approximateOpacitySides&(1u<<d))atlas.approximateOpacityRoles[d]|=bit(role);
                for(unsigned y=0;y<32;++y)
                    std::copy_n(material.data()+128u*y,128u,atlas.rgba.data()+4u*((unsigned(r)*32+y)*width+d*32));
            }
            auto p=CharacterClothing::profile(k,atlas,m.cut,&cache);
            if(!p.supported||p.cut!=m.cut||p.faces.empty()) {
                ++failures;std::cout<<"\t0\t0\t0\n";continue;
            }
            auto ptr=&p.faces[0];
            // Immediately repeated mesh keys must share storage. This
            // includes a different palette or actor with the same proven
            // alpha, but does not assume differently fitted art is one mesh.
            if(!retained.empty()&&previousKind==k) {
                const auto &prev=retained.back();
                if(prev.cut==p.cut&&prev.sides==p.sides&&prev.top==p.top&&prev.bottom==p.bottom&&
                   prev.opaque==p.opaque&&prev.visible==p.visible&&prev.covered==p.covered&&prev.spans==p.spans&&
                   &prev.faces[0]!=ptr)throw std::runtime_error("repeated mesh key did not reuse geometry");
            }
            if(allocations.insert(ptr).second)ids.push_back(ptr);
            const auto ordinal=std::find(ids.begin(),ids.end(),ptr)-ids.begin()+1;
            std::cout<<"\t1\t"<<p.faces.size()<<'\t'<<ordinal<<'\n';
            previousKind=k;
            retained.push_back(std::move(p));
        }
        if(in.get()!=std::char_traits<char>::eof())throw std::runtime_error("unexpected trailing records");
        std::cerr<<admitted<<" admitted materials; "<<retained.size()<<" supported meshes; "
                 <<allocations.size()<<" distinct face buffers; "<<failures<<" profile failures\n";
        return failures?1:0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 2;}
}
