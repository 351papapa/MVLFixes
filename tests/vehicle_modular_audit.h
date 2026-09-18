#pragma once
namespace modularaudit {
static __declspec(naked) unsigned Probe(void(__cdecl*)(void*),void*) {
    __asm {
        push ebp
        push ebx
        push esi
        push edi
        mov eax,[esp+20]
        push [esp+24]
        mov esi,0x12345678
        mov edi,0x23456789
        mov ebx,0x3456789A
        call eax
        add esp,4
        xor eax,eax
        cmp esi,0x12345678
        je keep_esi
        or eax,1
    keep_esi:
        cmp edi,0x23456789
        je keep_edi
        or eax,2
    keep_edi:
        cmp ebx,0x3456789A
        je keep_ebx
        or eax,4
    keep_ebx:
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
}
static __declspec(noinline) void __cdecl DestroySubject(void* vehicle){
    // VC vtable slot 0 is CEntity::Add, not MSVC's scalar deleting destructor.
    // 0x59E600 calls the normal CVehicle destructor and returns with plain RET.
    reinterpret_cast<void(__thiscall*)(void*)>(0x59E600)(vehicle);
    CVehicle::operator delete(vehicle);
}
static FILE* out=nullptr;static bool passed=true;
static void Check(bool ok,const char* message){unsigned char raw=*reinterpret_cast<unsigned char*>(&ok),prior=*reinterpret_cast<unsigned char*>(&passed);fprintf(out,"%s [%u/%u] %s\n",ok?"PASS":"FAIL",prior,raw,message);fflush(out);passed=passed&&ok;}
static int Count(RpClump* c,const char* prefix){int n=0;for(auto a:mvltuning::Atomics(c))if(!strncmp(vehatomicnames::OriginalName(a),prefix,strlen(prefix)))++n;return n;}
static mvltuning::Part* Find(mvltuning::Model& model,const char* label){for(auto& item:model.parts)if(item.second.label==label)return &item.second;return nullptr;}
static RwFrame* Frame(RwFrame* parent,const char* name,float x=0,float y=0,float z=0){auto f=RwFrameCreate();strncpy_s(GetFrameNodeName(f),24,name,_TRUNCATE);RwFrameGetMatrix(f)->pos={x,y,z};RwMatrixUpdate(RwFrameGetMatrix(f));if(parent)RwFrameAddChild(parent,f);return f;}
static RpAtomic* Mesh(RpClump* c,RwFrame* f,RpAtomic* source){auto a=RpAtomicClone(source);RpAtomicSetFrame(a,f);*vehatomicnames::Data(a,vehatomicnames::offset)={};vehatomicnames::Capture(*vehatomicnames::Data(a,vehatomicnames::offset),a);RpClumpAddAtomic(c,a);return a;}
static RpClump* Fixture(RpAtomic* source,int version){
    auto c=RpClumpCreate();auto root=Frame(nullptr,"fixture");RpClumpSetFrame(c,root);auto boot=Frame(root,"boot_dummy",0,-2,0.5f);
    for(const char* state:{"ok","dam"}){
        std::string suffix=std::string("_")+state;
        auto body=Frame(boot,("boot_hi"+suffix).c_str());Mesh(c,body,source);
        if(version==0)Mesh(c,Frame(body,("efg_hi"+suffix).c_str(),0,0.1f,0),source);
        Mesh(c,Frame(boot,("brake_m"+suffix).c_str()),source);
        Mesh(c,Frame(boot,("abc"+suffix).c_str()),source);
        if(version<2){auto ccc=Frame(boot,("ccc"+suffix).c_str(),version?2:1,0,0);Mesh(c,ccc,source);Mesh(c,Frame(ccc,("ddd"+suffix).c_str(),0,0.3f,0),source);}
    }
    if(version==0)Frame(boot,"brakelights",0,-0.2f,0.1f);
    return c;
}
static void Synthetic(RpAtomic* source){
    auto original=Fixture(source,0);auto model=std::make_shared<mvltuning::Model>();model->base=original;
    auto data=mvltuning::Data(original);data->model=model;
    auto markers=mvltuning::TagClump(original,*model);auto sets=mvltuning::Snapshot(original,*model,markers);
    for(auto& item:model->parts)item.second.variants[0]=std::move(sets[item.first]);
    for(int version:{1,2}){auto c=Fixture(source,version);auto m=mvltuning::TagClump(c,*model);auto variant=mvltuning::Snapshot(c,*model,m);++model->files;for(auto& item:model->parts){item.second.variants.resize(model->files+1);item.second.variants.back()=std::move(variant[item.first]);}RpClumpDestroy(c);}
    auto boot=Find(*model,"boot"),abc=Find(*model,"abc_boot"),ccc=Find(*model,"ccc_boot"),ddd=Find(*model,"ddd_boot_ccc");
    Check(boot&&abc&&ccc&&ddd&&!Find(*model,"efg_hi_boot")&&!Find(*model,"efg_boot"),"body descendants stay in boot; abc/ccc/ddd are separate modules");
    if(boot&&abc&&ccc&&ddd){
        int group=0;for(auto& item:model->parts)item.second.group=group++;
        auto a=RpClumpClone(original),b=RpClumpClone(original);auto ad=mvltuning::Data(a);
        Check(mvltuning::ApplyClump(a,*boot,1),"select alternate boot core");
        Check(Count(a,"efg")==0&&Count(a,"boot_hi")==2&&Count(a,"abc")==2&&Count(a,"ccc")==2&&Count(a,"ddd")==2&&Count(a,"brake_m")==2,"boot swap removes its efg descendants and retains independent modules");
        Check(!CClumpModelInfo::GetFrameFromName(a,"brakelights"),"boot swap removes original empty light marker");
        Check(mvltuning::ApplyClump(a,*ccc,1),"select different ccc variant");
        auto df=CClumpModelInfo::GetFrameFromName(a,"ddd_ok"),cf=CClumpModelInfo::GetFrameFromName(a,"ccc_ok");
        Check(df&&cf&&RwFrameGetParent(df)==cf&&fabs(RwFrameGetLTM(df)->pos.x-2.0f)<0.001f,"ddd stays parented to chosen ccc and follows its transform");
        Check(mvltuning::ApplyClump(a,*ccc,2),"missing ccc option hides parent module");
        Check(Count(a,"ccc")==0&&Count(a,"ddd")==0&&Count(a,"abc")==2&&!mvltuning::Active(*model,*ddd,ad->selected),"hiding ccc removes ddd and makes its menu unavailable");
        Check(!mvltuning::ApplyClump(a,*ddd,1),"hidden child cannot be selected directly");
        Check(mvltuning::ApplyClump(a,*ccc,0)&&Count(a,"ddd")==2&&mvltuning::Active(*model,*ddd,ad->selected),"restoring ccc restores dependent module availability");
        Check(mvltuning::ApplyClump(a,*ddd,2)&&Count(a,"ddd")==0&&Count(a,"ccc")==2,"ddd can hide independently of ccc");
        Check(mvltuning::ApplyClump(a,*boot,0)&&Count(a,"efg")==2&&Count(a,"ddd")==0,"restoring boot restores efg without resetting child's selection");
        Check(CClumpModelInfo::GetFrameFromName(a,"brakelights")!=nullptr,"restoring boot restores empty light marker");
        Check(Count(b,"efg")==2&&Count(b,"ddd")==2,"another instance remains unchanged");
        auto proxy=new CAutomobile(5179,2);auto actualClump=proxy->m_pRwClump;proxy->m_pRwClump=a;
        mvltuning::MenuCountBody(proxy);auto present=mvltuning::menuGroups;
        Check(std::find(present.begin(),present.end(),ddd->group)!=present.end(),"dynamic Alt+7 list includes child when ccc is selected");
        mvltuning::ApplyClump(a,*ccc,2);mvltuning::MenuCountBody(proxy);
        Check(std::find(mvltuning::menuGroups.begin(),mvltuning::menuGroups.end(),ddd->group)==mvltuning::menuGroups.end(),"dynamic Alt+7 list omits hidden parent's child");
        proxy->m_pRwClump=b;mvltuning::MenuCountBody(proxy);
        Check(std::find(mvltuning::menuGroups.begin(),mvltuning::menuGroups.end(),ddd->group)!=mvltuning::menuGroups.end(),"another vehicle keeps its own dependent menu entries");
        proxy->m_pRwClump=actualClump;fprintf(out,"Proxy deletion register mask=%u\n",Probe(DestroySubject,proxy));
        RpClumpDestroy(a);RpClumpDestroy(b);
    }
    Check(!mvltuning::LightName("brakelights_boot_ok"),"legacy binding suffix is not a light name");
    Check(mvltuning::LightName("brakelights_ok"),"light state suffix remains supported");
    RpClumpDestroy(original);
    fprintf(out,"After fixture clump destruction raw=%u\n",*(volatile unsigned char*)&passed);fflush(out);
}
static __declspec(noinline) void __cdecl SyntheticSubject(void* source){Synthetic(static_cast<RpAtomic*>(source));}
static void Run(){
    static bool done=false;if(done)return;FILE* marker=nullptr;fopen_s(&marker,"VehLights.modular-audit","r");if(!marker){done=true;return;}fclose(marker);
    auto info=CModelInfo::GetModelInfo(5179);if(!info)return;auto source=reinterpret_cast<CClumpModelInfo*>(info)->m_pClump;if(!source)return;
    auto data=mvltuning::Data(source);if(!data||!data->model)return;done=true;
    fopen_s(&out,"VehLights.modular-audit.log","w");if(!out)return;
    auto model=data->model;auto wing=Find(*model,"wing_boot");
    fprintf(out,"Buffalo modules=%u nativeGroups=%d\n",(unsigned)model->parts.size(),model->nativeCount);
    for(auto& item:model->parts)fprintf(out,"module=%s group=%d parent=%d variants=%u\n",item.second.label.c_str(),item.second.group,item.second.parent,(unsigned)item.second.variants.size());fflush(out);
    Check(wing&&wing->variants.size()==6,"Buffalo wing_boot has original and five tuning variants");
    if(wing){auto a=RpClumpClone(source),b=RpClumpClone(source);int originalCount=(int)mvltuning::Atomics(a).size();
        for(int choice:{1,2,3,4,5,0}){
            Check(mvltuning::ApplyClump(a,*wing,choice),"Buffalo wing option applies");
            Check(Count(a,"wing_")>=2&&Count(a,"boot_hi")==2&&Count(a,"brake_m")==2&&Count(a,"reversing_")>=4,"wing switch preserves boot core, brakes and reversing lights");
            auto f=CClumpModelInfo::GetFrameFromName(a,"wing_ok"),p=CClumpModelInfo::GetFrameFromName(a,"boot_dummy");
            Check(f&&p&&fabs(RwFrameGetLTM(f)->pos.y-RwFrameGetLTM(p)->pos.y)<0.001f,"wing transform follows boot dummy");
            Check((int)mvltuning::Atomics(b).size()==originalCount,"other Buffalo instance unchanged");
        }
        auto on=vehlight::AcquireVehicleLightTexture(5179,"lightson"),off=vehlight::AcquireVehicleLightTexture(5179,"lights");
        RpAtomic* brake=nullptr;RpAtomic* otherBrake=nullptr;RpAtomic* wingAtom=nullptr;
        for(auto atom:mvltuning::Atomics(a)){auto n=std::string(vehatomicnames::OriginalName(atom));if(n=="brake_m_ok")brake=atom;if(n=="wing_ok")wingAtom=atom;}
        for(auto atom:mvltuning::Atomics(b))if(std::string(vehatomicnames::OriginalName(atom))=="brake_m_ok")otherBrake=atom;
        bool materialOk=false;
        if(on&&off&&brake&&otherBrake&&wingAtom){auto otherGeometry=RpAtomicGetGeometry(otherBrake);auto oldTexture=RpMaterialGetTexture(RpGeometryGetMaterial(otherGeometry,0));
            vehmaterial::Owned owned;vehmaterial::Scope scope(owned);
            materialOk=!vehmaterial::PrivateGeometry(wingAtom)&&vehatomicnames::AllowMaterialChange(brake);
            vehlight::ApplyTexSubtreeRec(RpAtomicGetFrame(brake),on);
            materialOk=materialOk&&RpMaterialGetTexture(RpGeometryGetMaterial(RpAtomicGetGeometry(brake),0))==on;
            vehlight::ApplyTexSubtreeRec(RpAtomicGetFrame(brake),off);
            materialOk=materialOk&&RpMaterialGetTexture(RpGeometryGetMaterial(RpAtomicGetGeometry(brake),0))==off&&RpAtomicGetGeometry(otherBrake)==otherGeometry&&RpMaterialGetTexture(RpGeometryGetMaterial(otherGeometry,0))==oldTexture;
        }
        Check(materialOk,"restored brake lights/lightson switch works; wing and other instance materials are protected");
        RpClumpDestroy(a);RpClumpDestroy(b);if(on)RwTextureDestroy(on);if(off)RwTextureDestroy(off);
        auto vehicle=new CAutomobile(5179,2);auto vd=mvltuning::Data(vehicle->m_pRwClump);
        mvltuning::MenuCountBody(vehicle);int wi=-1;for(int i=0;i<(int)mvltuning::menuGroups.size();++i)if(mvltuning::menuGroups[i]==wing->group)wi=i;
        Check(wi>=0&&std::string(mvltuning::MenuNameBody(5179,wi))=="wing_boot","Alt+7 mapping returns wing_boot");
        Check(wi>=0&&mvltuning::MenuDispatch(vehicle,wi,5)&&mvltuning::MenuSelected(vehicle,wi)==5,"Alt+8 mapping selects correct module and reports choice");
        for(auto state:{DAMSTATE_OK,DAMSTATE_DAMAGED,DAMSTATE_NOTPRESENT}){vehicle->m_carDamage.SetDoorStatus(BOOT,state);mvltuning::Visibility(vehicle);int ok=0,dam=0;for(auto a:mvltuning::Atomics(vehicle->m_pRwClump)){if(!(RpAtomicGetFlags(a)&rpATOMICRENDER))continue;auto name=std::string(vehatomicnames::OriginalName(a));if(name=="wing_ok")++ok;if(name=="wing_dam")++dam;}Check(ok==(state==DAMSTATE_OK?1:0)&&dam==(state==DAMSTATE_DAMAGED?1:0),"Buffalo wing damage visibility correct");}
        fprintf(out,"Vehicle deletion register mask=%u\n",Probe(DestroySubject,vehicle));
    }
    auto atoms=mvltuning::Atomics(source);if(!atoms.empty())fprintf(out,"Synthetic register mask=%u\n",Probe(SyntheticSubject,atoms.front()));else Check(false,"fixture source atomic exists");
    fprintf(out,"After fixture model destruction raw=%u ptr=%p\n",*(volatile unsigned char*)&passed,&passed);fflush(out);
    fprintf(out,"RESULT=%s\n",passed?"PASS":"FAIL");fclose(out);out=nullptr;remove("VehLights.modular-audit");
}
}
