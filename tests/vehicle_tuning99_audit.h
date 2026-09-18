#pragma once
#include "vehicle_modular_audit.h"
namespace tuning99audit {
static void* paintEntry=nullptr;
static __declspec(naked) void CallEntry(void*,int,int,void*){__asm {
    mov ecx,[esp+4]
    mov edx,[esp+8]
    push [esp+16]
    push [esp+16]
    call dword ptr [paintEntry]
    add esp,8
    ret
}}
static void __cdecl PaintSubject(void* p){auto v=static_cast<CVehicle*>(p);auto d=mvltuning::Data(v->m_pRwClump);CallEntry(*reinterpret_cast<void**>(static_cast<unsigned char*>(d->model->record)+0x14),5,7,v);}
static bool injected=false;
static void Inject(void* record,const char* name,void* bytes,unsigned size){
    if(injected||mvllimits::FileNumber(name)!=1||size!=930234)return;
    FILE* marker=nullptr;fopen_s(&marker,"VehLights.tuning99-audit","r");if(!marker)return;fclose(marker);injected=true;
    FILE* report=nullptr;fopen_s(&report,"VehLights.tuning99-injection.log","w");
    for(int n=6;n<=99;++n){auto copy=reinterpret_cast<void*(__cdecl*)(unsigned)>(mvllimits::module+0xC1546)(size+1);if(!copy)break;memcpy(copy,bytes,size);static_cast<char*>(copy)[size]=0;
        char file[24];sprintf_s(file,"tuning%d.dff",n);bool ok=n<10?mvllimits::fileOriginal(record,file,copy,size):mvllimits::File(record,nullptr,file,copy,size);
        if(!ok)mvllimits::FreeBuffer(copy);if(report)fprintf(report,"%s accepted=%d\n",file,ok);
    }
    if(report)fclose(report);
}
static void PaintTest(){
    using namespace modularaudit;
    std::vector<unsigned char> bytes(0x2D80,0);void* record=bytes.data();
    std::vector<mvllimits::MaterialRef> materials[4];RwRGBA markers[]={{60,255,0,255},{255,0,175,255},{0,255,255,255},{255,0,255,255}};
    bool neutral=true;int caps[]={124,120,30,30};
    for(int channel=0;channel<4;++channel)for(int i=0;i<400;++i){auto mat=RpMaterialCreate();mat->color=markers[channel];materials[channel].emplace_back(mat,[](RpMaterial* m){RpMaterialDestroy(m);});
        reinterpret_cast<RpMaterialCallBack>(mvllimits::module+0x7EC20)(mat,record);neutral=neutral&&mat->color.red==255&&mat->color.green==255&&mat->color.blue==255;
    }
    Check(neutral,"all 1600 paint marker materials neutralized, including overflow");
    bool capacity=true;for(int c=0;c<4;++c)capacity=capacity&&*reinterpret_cast<int*>(bytes.data()+0x2804+c*4)==caps[c]&&mvllimits::paints[record].channel[c].size()==400-caps[c];
    Check(capacity,"124/120/30/30 native capacities remain bounded; dynamic overflow owns every additional material");
    auto size=mvllimits::paints[record].channel[0].size();mvllimits::Material(materials[0].back().get(),record);Check(size==mvllimits::paints[record].channel[0].size(),"repeated registration does not duplicate paint pointers");
    mvllimits::PaintExtra(record,5,7);auto palette=reinterpret_cast<RwRGBA*>(0x939228);bool colors=true;
    for(int c=0;c<4;++c){auto expected=c<2?palette[c?7:5]:RwRGBA{255,255,255,255};expected.alpha=255;for(int i=caps[c];i<400;++i)colors=colors&&!memcmp(&materials[c][i]->color,&expected,4);}
    Check(colors,"overflow follows primary/secondary palette and native white fallback for channels 3/4");
    *reinterpret_cast<int*>(bytes.data()+0x2D10)=1;RwRGBA custom[]={{1,2,3,5},{4,5,6,7},{7,8,9,8},{10,11,12,9}};memcpy(bytes.data()+0x2C10,custom,sizeof(custom));mvllimits::PaintExtra(record,255,0);colors=true;
    for(int c=0;c<4;++c){custom[c].alpha=255;for(int i=caps[c];i<400;++i)colors=colors&&!memcmp(&materials[c][i]->color,&custom[c],4);}
    Check(colors,"MVL custom four-channel colors and opaque alpha preserved");
    mvllimits::paints.erase(record);
    for(int c=0;c<4;++c)for(auto& m:materials[c])colors=colors&&m->refCount==1;
    Check(colors,"overflow ownership releases all extra material references");
}
static void Run(){
    using namespace modularaudit;static bool done=false;if(done||!injected)return;
    auto info=CModelInfo::GetModelInfo(5179);if(!info)return;auto source=reinterpret_cast<CClumpModelInfo*>(info)->m_pClump;auto data=mvltuning::Data(source);if(!data||!data->model)return;done=true;
    fopen_s(&out,"VehLights.tuning99-audit.log","w");if(!out)return;passed=true;
    auto model=data->model;auto wing=Find(*model,"wing_boot");fprintf(out,"files=%d managed=%u legacy=%u\n",model->files,(unsigned)model->parts.size(),(unsigned)model->legacy.size());
    Check(model->files==99&&wing&&wing->variants.size()==100,"production file acceptance and MVL reader loaded 99 DFFs plus original");
    Check(mvllimits::pending.count(model->record)==0,"all additional archive buffers consumed");
    Check(mvllimits::FileNumber("tuning99.DFF")==99&&mvllimits::FileNumber("TUNING10.dff")==10&&mvllimits::FileNumber("tuning100.dff")==-1&&mvllimits::FileNumber("tuning0.dff")==-1&&mvllimits::FileNumber("tuning9.dff.tmp")==-1,"filename parser exact bounds and case handling");
    if(wing){auto a=RpClumpClone(source),b=RpClumpClone(source);bool ok=true;for(int n=1;n<=99;++n)ok=ok&&mvltuning::ApplyClump(a,*wing,n)&&Count(a,"wing_")>=2&&Count(a,"boot_hi")==2&&Count(a,"brake_m")==2;Check(ok,"all 99 managed variants switch without losing boot core or brake lights");
        Check(mvltuning::Data(b)->selected.empty(),"another instance keeps original selection");Check(mvltuning::ApplyClump(a,*wing,0),"return from option 99 to original");RpClumpDestroy(a);RpClumpDestroy(b);
    }
    auto vehicle=new CAutomobile(5179,2);mvltuning::MenuCountBody(vehicle);
    if(wing){int index=-1;for(int i=0;i<(int)mvltuning::menuGroups.size();++i)if(mvltuning::menuGroups[i]==wing->group)index=i;
        Check(index>=0&&mvltuning::MenuVariantsBody(5179,index)==100&&mvltuning::MenuDispatch(vehicle,index,99)&&mvltuning::MenuSelected(vehicle,index)==99,"Alt+7/8 menu exposes and selects managed option 99");}
    bool legacy=true;int extended=0;
    for(auto& group:model->legacy){fprintf(out,"legacy %s options=%u\n",group.name.c_str(),(unsigned)group.options.size());fflush(out);if(group.options.size()>10)++extended;
        auto before=std::vector<unsigned char>(static_cast<unsigned char*>(model->record)+0x800,static_cast<unsigned char*>(model->record)+0x2334);
        for(int n:{0,9,10,(int)group.options.size()-1,0})if(n<(int)group.options.size()){
            legacy=mvltuning::Dispatch(vehicle,group.group,n)&&legacy;
            auto actualAtoms=mvltuning::Atomics(vehicle->m_pRwClump);
            for(int kind=0;kind<4;++kind)if(group.options[n].atomic[kind]){
                auto expected=RpAtomicGetGeometry(group.options[n].atomic[kind].get());bool found=false;
                for(auto a:actualAtoms)if(RpAtomicGetGeometry(a)==expected)found=true;
                if(!found)fprintf(out,"MISSING legacy=%s selection=%d kind=%d geometry=%p\n",group.name.c_str(),n,kind,expected);
                legacy=legacy&&found;
            }
        }
        legacy=legacy&&!memcmp(before.data(),static_cast<unsigned char*>(model->record)+0x800,before.size());
    }
    Check(legacy&&extended>0,"legacy options beyond 9 install selected geometry and restore native record bytes after each swap");
    auto record=static_cast<unsigned char*>(model->record);size_t extras=0;auto paint=mvllimits::paints.find(record);if(paint!=mvllimits::paints.end())for(auto& c:paint->second.channel)extras+=c.size();fprintf(out,"actual model overflow=%u\n",(unsigned)extras);
    paintEntry=mvllimits::module+0x91980;Check(Probe(PaintSubject,vehicle)==0,"native paint ABI preserves registers and stack");
    bool actual=true;if(paint!=mvllimits::paints.end())for(int c=0;c<2;++c)for(auto& m:paint->second.channel[c]){auto color=reinterpret_cast<RwRGBA*>(0x939228)[c?7:5];color.alpha=255;actual=actual&&!memcmp(&color,&m.first->color,4);}
    Check(actual&&extras>0,"real 99-DFF Buffalo overflow paint follows selected vehicle palette");
    Check(Probe(DestroySubject,vehicle)==0,"temporary vehicle destroys cleanly without register corruption");
    PaintTest();auto atoms=mvltuning::Atomics(source);if(!atoms.empty())Check(Probe(SyntheticSubject,atoms.front())==0,"modular hierarchy regression fixture preserves registers");
    fprintf(out,"RESULT=%s\n",passed?"PASS":"FAIL");fclose(out);out=nullptr;remove("VehLights.tuning99-audit");
}
}
