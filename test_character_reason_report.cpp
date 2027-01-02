// SPDX-License-Identifier: AGPL-3.0-only
#include "character_reason_report.h"
#include <cassert>
#include <climits>
#include <cstring>
#include <string>
#include <iostream>
int main(){
    using namespace CharacterReasonReport;
    using namespace CharacterReasonDetails;
    Counts counts;
    TorsoEvidence a,b,c,d;
    a.observe({true,true,true,false,true,false,true,false,false,false});
    a.observe({true,true,true,true,false,true,true,true,true,false});
    b.observe({true,true,true,false,true,false,true,false,false,false});
    c.observe({true,true,true,false,false,true,true,false,false,true});
    d.observe({true,false,false,false,false,false,false,false,false,false});
    for(const auto&e:{a,b,c,d})counts.countTorso(e);
    for(unsigned n:counts.torso)assert(n==1);
    assert(counts.torsoSingle==2&&counts.torsoMultiple==1&&counts.torsoMissing==1&&counts.torsoUnknownNonTiny==1);
    assert(counts.torsoMatrix==1&&counts.torsoTint==1&&counts.torsoShift==1);
    for(unsigned i=unsigned(Gate::UnknownTinyTransform);i<=unsigned(Gate::UnknownNoMatch);++i)
        counts.countUnknown({static_cast<Gate>(i),true,true,true});
    counts.countUnknown({Gate::PresetIncomplete});
    for(unsigned i=unsigned(Gate::PresetIncompatible);i<=unsigned(Gate::PresetProfile);++i)counts.countPreset({static_cast<Gate>(i)});
    counts.countPreset({});
    for(unsigned i=unsigned(Gate::ShellCardinal);i<=unsigned(Gate::ShellProfile);++i)counts.countShell({static_cast<Gate>(i)});
    counts.countShell({Gate::UnknownShift});
    assert(counts.unknownOther==1&&counts.presetOther==1&&counts.shellOther==1);
    assert(counts.unknownMatrix==5&&counts.unknownTint==5&&counts.unknownNativeOnly==5);
    char buffer[4096]="character_group_samples frame=120 model=3 no_known_torso=4 unknown_art=6 preset_proof=9 exact_shell=4";
    size_t n=std::strlen(buffer);assert(counts.append(buffer,sizeof(buffer),n));
    std::string line(buffer,n);
    for(const char* token:{" detail_v=1"," nt_partial_unknown32=1"," nt_partial_no_unknown32=1"," nt_no_body_unknown32=1"," nt_no_body_no_unknown32=1"," ua_no_preset_match=1"," ua_other=1"," pp_profile=1"," pp_other=1"," es_profile=1"," es_other=1"})assert(line.find(token)!=std::string::npos);
    assert(line.find("character_group_samples frame=120 model=3 no_known_torso=4 unknown_art=6 preset_proof=9 exact_shell=4")==0);
    char small[16]{};size_t at=0;assert(!counts.append(small,sizeof(small),at));
    assert(fits(0,n+2,0)&&fits(byteLimit-(n+2),n+2,119));
    assert(!fits(byteLimit-(n+2)+1,n+2,119)&&!fits(0,n+2,lineLimit)&&!fits(byteLimit+1,1,0));
    // Worst-case unsigned field widths comfortably fit the fixed line buffer.
    counts.torso.fill(UINT_MAX);counts.gate.fill(UINT_MAX);
    counts.torsoSingle=counts.torsoMultiple=counts.torsoUnknownNonTiny=counts.torsoOtherSize=counts.torsoMissing=counts.torsoMatrix=counts.torsoTint=counts.torsoShift=UINT_MAX;
    counts.unknownOther=counts.presetOther=counts.shellOther=counts.unknownMatrix=counts.unknownTint=counts.unknownNativeOnly=UINT_MAX;
    at=1024;assert(counts.append(buffer,sizeof(buffer),at)&&at+2<sizeof(buffer));
    counts={};assert(counts.gate[unsigned(Gate::UnknownShift)]==0&&counts.torso[0]==0&&counts.unknownOther==0);
    std::cout<<"PASS: 4 torso partitions, 16 gate buckets, overlap flags, overflow/cap/line-limit/clear; aggregate only\n";
}
