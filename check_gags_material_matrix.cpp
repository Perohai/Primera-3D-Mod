// SPDX-License-Identifier: AGPL-3.0-only
// Portable offline driver for the real CharacterPresets matcher. The source
// recipes/palettes are NOT passed to it. The other three frames are an oracle
// only; they are never inputs to the matcher. See gags_material_matrix.py.
#include <character_presets.h>
#include <array>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
using Frame = std::array<unsigned char,4096>;
static unsigned u8(std::istream& in) {
    const int b=in.get();
    if(b<0)throw std::runtime_error("truncated fixture");
    return unsigned(b);
}
static unsigned u16(std::istream& in){const auto a=u8(in);return a|(u8(in)<<8);}
static void bytes(std::istream& in,void* dst,size_t n){
    if(!in.read(static_cast<char*>(dst),std::streamsize(n)))throw std::runtime_error("short read");
}
template<class M> static auto recipeRoute(const M& m,int)->decltype(bool(m.colorRecipe)){return bool(m.colorRecipe);}
template<class M> static bool recipeRoute(const M&,long){return false;}
template<class M> static auto materialSides(const M& m,int)->decltype(unsigned(m.materialSides)){return unsigned(m.materialSides);}
template<class M> static unsigned materialSides(const M&,long){return 0;}
// Unqualified dependent lookup keeps this one driver usable with the saved
// old checkout, where knownMaterialSide was not part of the ABI.
template<class M> static auto projection(const M& m,unsigned d,unsigned char* out,int)->decltype(knownMaterialSide(m,d,out)){return knownMaterialSide(m,d,out);}
template<class M> static bool projection(const M&,unsigned,unsigned char*,long){return false;}
int main(int argc,char**argv) {
    try {
        if(argc!=2)throw std::runtime_error("usage: probe matrix.gpm");
        std::ifstream in(argv[1],std::ios::binary);
        char magic[4];bytes(in,magic,4);
        if(std::string(magic,4)!="GPM1")throw std::runtime_error("bad fixture magic");
        const unsigned count=u16(in);
        if(!count||count>10000)throw std::runtime_error("bad fixture count");
        std::cout<<"id\tmode\tstatus\taccepted\trole\tcut\tgroup\trecipe\tmaterial_sides\talternates\twrong_rgba\tforbidden\tbounded_extra\tp0\tp1\tp2\tp3\n";
        unsigned errors=0;
        for(unsigned n=0;n<count;++n){
            const unsigned len=u8(in), observed=u8(in), forbidden=u8(in);
            if(!len||len>110||observed>3||forbidden>15)throw std::runtime_error("invalid fixture key");
            std::string key(len,' ');bytes(in,key.data(),key.size());
            if(key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_")!=std::string::npos)
                throw std::runtime_error("invalid fixture label");
            std::array<Frame,4> reference{};for(auto& r:reference)bytes(in,r.data(),r.size());
            for(unsigned mode=0;mode<2;++mode){
                // Auto, with no native-side hint, is the production appearance path.
                auto match=CharacterPresets::match(reference[observed].data(),32,32,mode?observed:4);
                unsigned available=0,wrong=0,extra=0,projected=0;std::array<uint64_t,4> hashes{};
                for(unsigned d=0;d<4;++d){
                    Frame out{};out.fill(0xcc);
                    if(projection(match,d,out.data(),0)){
                        projected|=1u<<d;
                        if(out!=reference[d])wrong|=1u<<d;
                    }
                    out.fill(0xcc);
                    if(CharacterPresets::alternate(match,d,out.data())){
                        available|=1u<<d;
                        hashes[d]=CharacterPresets::detail::rawHash(out.data());
                        if(out!=reference[d]){
                            // Existing authored fit may explicitly use an upper
                            // opacity envelope on an unseen side. It may add alpha
                            // only, never drop/retint an observed opaque pixel.
                            bool bounded=(match.approximateOpacitySides&(1u<<d)) && d!=observed && bool(match.boundedFit);
                            for(size_t i=0;bounded&&i<out.size();i+=4)
                                if(std::memcmp(out.data()+i,reference[d].data()+i,4)!=0 &&
                                   (reference[d][i+3]!=0 || out[i+3]!=255))bounded=false;
                            if(bounded)extra|=1u<<d;else wrong|=1u<<d;
                        }
                    }
                }
                // Also guard a claimed certainty on an incomplete result, even
                // though the current complete-atlas renderer refuses to emit it.
                const unsigned sides=recipeRoute(match,0)?materialSides(match,0):0;
                if(projected!=sides)wrong|=projected^sides;
                const unsigned bad=(available|sides|projected)&forbidden;
                if(wrong||bad||(!bool(match)&&available))++errors;
                std::cout<<key<<'\t'<<(mode?"hint":"auto")<<'\t'<<unsigned(match.status)
                         <<'\t'<<bool(match)<<'\t'<<unsigned(match.role)<<'\t'<<unsigned(match.cut)
                         <<'\t'<<match.group<<'\t'<<recipeRoute(match,0)<<'\t'<<sides<<'\t'<<available
                         <<'\t'<<wrong<<'\t'<<bad<<'\t'<<extra;
                for(auto h:hashes)std::cout<<'\t'<<h;
                std::cout<<'\n';
            }
        }
        if(in.get()!=std::char_traits<char>::eof())throw std::runtime_error("unexpected trailing records");
        if(errors)std::cerr<<errors<<" unsafe reconstructions or forbidden hidden materials\n";
        return errors?1:0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
