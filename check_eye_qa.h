// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "check_eye_shape_qa.h"
#include "check_face_qa.h"

static bool eyeQaCase(const std::string& name){return name.rfind("eyeqa-",0)==0;}
// Original raw y6 iris is independent evidence; anatomical material patch
// and generic opposite-eye marker are recorded separately. A stylized eye
// must never be presented as a newly observed source iris.
static void writeEyeQa(FILE* report,const std::string& name,unsigned native,const Sprite& actor,const EyeQaAtlas& atlas){
    if(!report)return;
    unsigned left=0,right=0,neutral=0,detail[4]{};
    if(actor.character){
        left=unsigned(actor.character->eyeNegative);right=unsigned(actor.character->eyePositive);
        neutral=unsigned(actor.character->neutralEye);
        for(unsigned side=0;side<4;++side)detail[side]=actor.character->detailedEyeSides[side];
    }
    fprintf(report,"%s\t%u\t%u\t%u\t%u\t%08x\t%08x\t%08x\t%08x\t%u\t%u\t%u\t%u\t%u\t%u",
            name.c_str(),native,unsigned(actor.character!=nullptr),left,right,
            atlas.raw[0],atlas.raw[1],atlas.raw[2],atlas.raw[3],atlas.other,
            neutral,detail[0],detail[1],detail[2],detail[3]);
    static constexpr char hex[]="0123456789abcdef";
    for(const auto& patch:atlas.patches){
        fputc('\t',report);char buffer[qaEyeW*qaEyeH*8+1]{};
        for(size_t i=0;i<patch.size();++i){buffer[2*i]=hex[patch[i]>>4];buffer[2*i+1]=hex[patch[i]&15];}
        fputs(buffer,report);
    }
    fputc('\n',report);fflush(report);
}
