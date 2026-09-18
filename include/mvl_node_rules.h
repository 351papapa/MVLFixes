#pragma once
#include <array>
#include <string>
#include <string_view>
#include <vector>
#include <algorithm>
namespace vehlight {
inline bool IsRecoverableMeshName(const char* raw){
    if(!raw)return false;
    if(strlen(raw)==16 && !strncmp(raw,"taxilight_extra",15) && raw[15]>='1' && raw[15]<='6')return true;std::string_view name(raw);
    auto ends=[&](std::string_view tail){return name.size()>=tail.size()&&name.substr(name.size()-tail.size())==tail;};
    if(ends("_ok"))name.remove_suffix(3);else if(ends("_dam"))name.remove_suffix(4);
    if(name.substr(0,6)=="siren_"||name.substr(0,7)=="siren2_"||name.substr(0,8)=="engineon")return true;
    constexpr std::string_view names[]={"headlight_l","headlight_r","taillight_l","taillight_r","taillight2_l","taillight2_m","taillight2_r","reversinglight_l","reversing_l","rev_l","reversinglight_r","reversing_r","rev_r","indicator_lf","turn_lf","indicator2_lf","turn2_lf","indicator_rf","turn_rf","indicator2_rf","turn2_rf","indicator_lr","turn_lr","indicator2_lr","turn2_lr","indicator_rr","turn_rr","indicator2_rr","turn2_rr","brakelight_l","brake_l","brakelight_m","brake_m","brakelight_r","brake_r","carplate","foglight_l","foglight_r","foglights","headlights","headlights1","headlights2","taillights","taillights1","taillights2","reversinglights","reversings","revs","indicators_f","turn_f","indicators2_f","turn2_f","indicators_r","turn_r","indicators2_r","turn2_r","brakelights","brakes","brakelightsm","brakesm"};
    for(auto candidate:names)if(name==candidate)return true;return false;
}
}
