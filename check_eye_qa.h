// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

static bool eyeQaCase(const std::string& name){return name.rfind("eyeqa-",0)==0;}
// GPU readback from the actual production eye-material atlas. Standard
// eye source is independently specified by four exact DMI texel coordinates.
// No copying a whole head color or guessing an unseen opposite iris.
static void writeEyeQa(FILE* report,const std::string& name,unsigned native,const Sprite& actor){
    if(!report)return;
    uint32_t colors[4]{};unsigned other=0,left=0,right=0;
    if(actor.character){
        left=unsigned(actor.character->eyeNegative);right=unsigned(actor.character->eyePositive);
        for(unsigned side=0;side<4;++side){
            std::array<unsigned char,4096> rgba{};
            gagsNativeRow(*actor.character,int(CharacterLayers::eyeRow),side,rgba);
            for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
                uint32_t value=0;memcpy(&value,rgba.data()+4*(y*32+x),4);
                if(y==6 && side==0 && x==14)colors[0]=value;
                else if(y==6 && side==0 && x==16)colors[1]=value;
                else if(y==6 && side==2 && x==18)colors[2]=value;
                else if(y==6 && side==3 && x==13)colors[3]=value;
                else if(value>>24)++other;
            }
        }
    }
    fprintf(report,"%s\t%u\t%u\t%u\t%u\t%08x\t%08x\t%08x\t%08x\t%u\n",
            name.c_str(),native,unsigned(actor.character!=nullptr),left,right,
            colors[0],colors[1],colors[2],colors[3],other);fflush(report);
}
