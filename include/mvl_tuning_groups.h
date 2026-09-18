#pragma once
#include <memory>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <new>
#include "mvl_tuning_limits.h"

namespace mvltuning {
static unsigned char* module=nullptr;
static int extension=-1;
static constexpr unsigned pluginId=0x564C5447;
static FILE* logFile=nullptr;
static void (*changed)(CVehicle*)=nullptr;
static const char* parts[]={"boot_dummy","bonnet_dummy","door_lf_dummy","door_rf_dummy",
    "door_lr_dummy","door_rr_dummy","bump_front_dummy","bump_rear_dummy",
    "wing_lf_dummy","wing_rf_dummy","windscreen_dummy","wing_lr_dummy","wing_rr_dummy"};
static int PartId(const char* n) {
    if(n)for(int i=0;i<(int)std::size(parts);++i)if(!strcmp(n,parts[i]))return i;
    return -1;
}
static RwFrame* ParentPart(RwFrame* f) {
    for(int depth=0;f && depth<64;++depth,f=RwFrameGetParent(f))
        if(PartId(GetFrameNodeName(f))>=0)return f;
    return nullptr;
}
static bool Ends(const std::string& n,const char* s) {auto len=strlen(s);return n.size()>=len && n.compare(n.size()-len,len,s)==0;}
static bool DamagedName(const std::string& n){return Ends(n,"_dam");}
static bool OkName(const std::string& n){return Ends(n,"_ok");}
static std::string BaseName(std::string n){if(OkName(n))n.resize(n.size()-3);else if(DamagedName(n))n.resize(n.size()-4);return n;}
static std::string PartName(int id){std::string n=parts[id];n.resize(n.size()-6);return n;}
static bool LightName(const char* n) {
    if(!n)return false;
    if(vehatomicnames::acceptName && vehatomicnames::acceptName(n))return true;
    auto s=BaseName(n);
    for(auto name:{"headlights","headlights1","headlights2","taillights","taillights1","taillights2",
        "brakelights","brakes","brakelightsm","brakesm","reversinglights","reversings","revs",
        "indicators_f","indicators_r","indicators2_f","indicators2_r","turn_f","turn_r","turn2_f","turn2_r",
        "foglights","puplights"})if(s==name)return true;
    return !s.compare(0,6,"siren_") || !s.compare(0,7,"siren2_") || !s.compare(0,8,"engineon");
}
static bool BodyName(const std::string& n,int id) {
    auto s=BaseName(n);
    for(auto suffix:{"_hi","_lo","_vlo"})if(Ends(s,suffix)){s.resize(s.size()-strlen(suffix));break;}
    return s==PartName(id) || s==parts[id];
}
struct Node {std::string name;RwMatrix matrix;};
struct Layout {uint64_t vertexHash=0;int vertexCount=0;int key=-1;std::string parentName;RwMatrix parentMatrix;std::vector<Node> chain;};
struct Mesh {RwMatrix geometryMatrix;std::shared_ptr<RpAtomic> atomic;std::string name,parentName;std::vector<Node> chain;};
using Set=std::vector<Mesh>;
struct Part {int id=-1,key=-1,parent=-1,group=-1;std::string path,label;std::vector<Set> variants;};
struct Model {
    void* record=nullptr;RpClump* base=nullptr;
    int nextKey=(int)std::size(mvltuning::parts),files=0,nativeCount=0;
    std::map<int,Part> parts;
    std::map<std::string,int> paths;
    std::vector<Layout> layouts;
    std::vector<int> originalMarkers;
    std::vector<mvllimits::LegacyGroup> legacy;
};
struct ClumpData {std::shared_ptr<Model> model;bool ownsBase=false;std::map<int,int> selected,legacySelected;std::set<int> rebuiltParts;};
static int PluginOffset(){return reinterpret_cast<int(__cdecl*)(const void*,unsigned)>(0x669760)((void*)0x6DD0A8,pluginId);}
static ClumpData* Data(RpClump* clump){extension=PluginOffset();return clump && extension>=0?reinterpret_cast<ClumpData*>(reinterpret_cast<char*>(clump)+extension):nullptr;}
static void* Construct(void* object,int at,int){new(static_cast<char*>(object)+at) ClumpData();return object;}
static void* Destroy(void* object,int at,int){auto& d=*reinterpret_cast<ClumpData*>(static_cast<char*>(object)+at);if(d.ownsBase&&d.model&&d.model->base==object)d.model->base=nullptr;d.~ClumpData();return object;}
static void* Copy(void* dest,const void* src,int at,int){auto& a=*reinterpret_cast<ClumpData*>(static_cast<char*>(dest)+at);auto& b=*reinterpret_cast<const ClumpData*>(static_cast<const char*>(src)+at);a.model=b.model;a.selected=b.selected;a.legacySelected=b.legacySelected;a.rebuiltParts=b.rebuiltParts;a.ownsBase=false;return dest;}
static std::vector<RpAtomic*> Atomics(RpClump* clump){std::vector<RpAtomic*> result;if(clump)RpClumpForAllAtomics(clump,[](RpAtomic* a,void* p)->RpAtomic*{static_cast<std::vector<RpAtomic*>*>(p)->push_back(a);return a;},&result);return result;}
static void Frames(RwFrame* f,std::vector<RwFrame*>& out,int depth=0){if(!f||depth>=64)return;out.push_back(f);for(auto c=f->child;c;c=c->next)Frames(c,out,depth+1);}
static RwMatrix Identity(){RwMatrix m;RwMatrixSetIdentity(&m);return m;}
static RwMatrix Relative(RwFrame* frame,RwFrame* part){auto result=Identity();for(int depth=0;frame&&frame!=part&&depth<64;++depth,frame=RwFrameGetParent(frame)){RwMatrix product;RwMatrixMultiply(&product,&result,RwFrameGetMatrix(frame));result=product;}return result;}
static RwMatrix ToLocal(const RwMatrix& matrix,const RwMatrix& parent){RwMatrix inv,result;RwMatrixInvert(&inv,&parent);RwMatrixMultiply(&result,&matrix,&inv);return result;}
static Part& Core(Model& model,int id){auto it=model.parts.find(id);if(it!=model.parts.end())return it->second;Part p;p.id=p.key=id;p.path=PartName(id);p.label=p.path;p.variants.resize(1);model.paths[p.path]=id;return model.parts.emplace(id,std::move(p)).first->second;}
static int Child(Model& model,int owner,int id,const std::string& name){
    auto& parent=model.parts.at(owner);auto path=parent.path+"/"+name;auto found=model.paths.find(path);if(found!=model.paths.end())return found->second;
    Part p;p.id=id;p.key=model.nextKey++;p.parent=owner==id?-1:owner;p.path=path;p.label=name+"_"+PartName(id);
    auto prefix=parent.path;auto slash=prefix.find('/');if(slash!=std::string::npos){prefix=prefix.substr(slash+1);std::replace(prefix.begin(),prefix.end(),'/','_');p.label+="_"+prefix;}
    p.variants.resize(model.files+1);int key=p.key;model.paths[path]=key;model.parts.emplace(key,std::move(p));return key;
}
static int TagFrame(Model& model,RwFrame* frame,const std::set<RwFrame*>& meshFrames){
    auto dummy=ParentPart(frame);if(!dummy)return -1;int id=PartId(GetFrameNodeName(dummy));Core(model,id);
    std::vector<RwFrame*> lineage;for(auto f=frame;f&&f!=dummy;f=RwFrameGetParent(f))lineage.push_back(f);std::reverse(lineage.begin(),lineage.end());
    int key=id;RwFrame* moduleFrame=nullptr;RwFrame* parentFrame=dummy;bool light=false,bodySubtree=false;
    for(auto f:lineage){const char* raw=GetFrameNodeName(f);std::string name=raw?raw:"";
        if(LightName(raw)){light=true;continue;}
        if(BodyName(name,id)){if(key==id)bodySubtree=true;continue;}
        if(light || bodySubtree || name.empty())continue;
        if(meshFrames.count(f) || OkName(name) || DamagedName(name)){
            auto normalized=BaseName(name);int next=Child(model,key,id,normalized);
            parentFrame=key==id?dummy:moduleFrame;moduleFrame=f;key=next;
        }
    }
    Layout layout;layout.key=key;layout.parentMatrix=Relative(parentFrame,dummy);
    if(parentFrame!=dummy)layout.parentName=GetFrameNodeName(parentFrame);
    std::vector<RwFrame*> chain;for(auto f=frame;f&&f!=parentFrame;f=RwFrameGetParent(f))chain.push_back(f);std::reverse(chain.begin(),chain.end());
    for(auto f:chain)layout.chain.push_back({GetFrameNodeName(f),Relative(f,dummy)});
    if(layout.chain.empty())layout.chain.push_back({GetFrameNodeName(frame),Identity()});
    int index=(int)model.layouts.size();model.layouts.push_back(std::move(layout));return index;
}
static uint64_t VertexHash(RpAtomic* atom,int& count){
    count=0;auto geo=atom?RpAtomicGetGeometry(atom):nullptr;
    auto morph=geo?*reinterpret_cast<RpMorphTarget**>(reinterpret_cast<char*>(geo)+0x5C):nullptr;
    if(!morph||!morph->verts||geo->numVertices<=0)return 0;
    count=geo->numVertices;uint64_t hash=14695981039346656037ull;
    auto bytes=reinterpret_cast<const unsigned char*>(morph->verts);
    for(size_t i=0;i<sizeof(RwV3d)*(size_t)count;++i){hash^=bytes[i];hash*=1099511628211ull;}
    return hash;
}
static std::vector<int> TagClump(RpClump* clump,Model& model){
    auto atomics=Atomics(clump);std::set<RwFrame*> meshFrames;for(auto a:atomics)meshFrames.insert(RpAtomicGetFrame(a));
    for(auto a:atomics){int index=TagFrame(model,RpAtomicGetFrame(a),meshFrames);if(index<0)continue;auto meta=vehatomicnames::Data(a,vehatomicnames::offset);meta->tuningKey=model.layouts[index].key;meta->tuningLayout=index;
        model.layouts[index].vertexHash=VertexHash(a,model.layouts[index].vertexCount);
        for(auto f=RpAtomicGetFrame(a);f&&f!=ParentPart(f);f=RwFrameGetParent(f))if(LightName(GetFrameNodeName(f))){meta->materialOwner=1;break;}
    }
    std::vector<RwFrame*> frames;Frames(RpClumpGetFrame(clump),frames);std::vector<int> markers;
    for(auto f:frames)if(LightName(GetFrameNodeName(f)) && !meshFrames.count(f)){int index=TagFrame(model,f,meshFrames);if(index>=0)markers.push_back(index);}
    return markers;
}
// MVL can discard a frame without baking its local transform into vertices.
// Retain the DFF transform when the geometry remains in its original coordinates.
static bool OriginalVertexSpace(RpAtomic* atom,const Layout& layout){
    int count=0;auto hash=VertexHash(atom,count);
    return count>0&&count==layout.vertexCount&&hash==layout.vertexHash;
}
static std::map<int,Set> Snapshot(RpClump* clump,Model& model,const std::vector<int>& markers,void* record=nullptr){
    std::map<int,Set> sets;auto atomics=Atomics(clump);
    auto add=[&](RpAtomic* atom,int layoutIndex){
        if(layoutIndex<0||layoutIndex>=(int)model.layouts.size())return;
        auto& layout=model.layouts[layoutIndex];auto it=model.parts.find(layout.key);if(it==model.parts.end())return;
        auto dummy=CClumpModelInfo::GetFrameFromName(clump,parts[it->second.id]);if(!dummy)return;
        Mesh mesh;mesh.parentName=layout.parentName;mesh.name=atom?vehatomicnames::OriginalName(atom):layout.chain.back().name;
        if(atom){auto clone=RpAtomicClone(atom);if(!clone)return;mesh.atomic=std::shared_ptr<RpAtomic>(clone,[](RpAtomic* a){RpAtomicDestroy(a);});
            if(record){CVehicleModelInfo::SetEnvironmentMapCB(clone,nullptr);RpGeometryForAllMaterials(RpAtomicGetGeometry(clone),reinterpret_cast<RpMaterialCallBack>(module+0x7EC20),record);int alpha=0;RpGeometryForAllMaterials(RpAtomicGetGeometry(clone),reinterpret_cast<RpMaterialCallBack>(0x57A600),&alpha);clone->renderCallBack=reinterpret_cast<RpAtomicCallBackRender>(alpha==1?0x582160:0x5822B0);}
        }
        auto previous=layout.parentMatrix;
        // Keep the logical node transform from the original DFF. MVL may have
        // baked this transform into vertices and moved the atomic to its dummy.
        for(auto source:layout.chain){mesh.chain.push_back({source.name,ToLocal(source.matrix,previous)});previous=source.matrix;}
        mesh.geometryMatrix=atom&&!OriginalVertexSpace(atom,layout)?ToLocal(Relative(RpAtomicGetFrame(atom),dummy),previous):Identity();
        sets[layout.key].push_back(std::move(mesh));
    };
    for(auto a:atomics){auto meta=vehatomicnames::Data(a,vehatomicnames::offset);add(a,meta->tuningLayout);}
    for(int marker:markers)add(nullptr,marker);
    return sets;
}

// Restore emitter anchors separately from the already transformed geometry.
// This also restores empty light dummies removed by the model preprocessor.
static void RestoreLightAnchors(RpClump* clump){
    auto d=Data(clump);if(!d||!d->model||!vehatomicnames::RefreshOffset())return;
    auto& model=*d->model;
    auto anchor=[&](const Layout& layout)->RwFrame*{
        auto it=model.parts.find(layout.key);if(it==model.parts.end())return nullptr;
        auto dummy=CClumpModelInfo::GetFrameFromName(clump,parts[it->second.id]);if(!dummy)return nullptr;
        RwFrame* parent=dummy;
        if(!layout.parentName.empty()){
            std::vector<RwFrame*> tree;Frames(dummy,tree);parent=nullptr;
            for(auto f:tree)if(layout.parentName==GetFrameNodeName(f)){parent=f;break;}
            if(!parent)return nullptr;
        }
        auto previous=layout.parentMatrix;
        for(auto& node:layout.chain){
            RwFrame* found=nullptr;
            for(auto f=parent->child;f;f=f->next)if(node.name==GetFrameNodeName(f)){found=f;break;}
            if(!found){
                found=RwFrameCreate();if(!found)return nullptr;
                strncpy_s(GetFrameNodeName(found),24,node.name.c_str(),_TRUNCATE);
                auto local=ToLocal(node.matrix,previous);memcpy(RwFrameGetMatrix(found),&local,sizeof(local));RwFrameAddChild(parent,found);
            }
            parent=found;previous=node.matrix;
        }
        return parent;
    };
    for(auto a:Atomics(clump)){
        auto meta=vehatomicnames::Data(a,vehatomicnames::offset);
        if(!vehatomicnames::Valid(*meta)||meta->tuningLayout<0||meta->tuningLayout>=(int)model.layouts.size())continue;
        bool retained=false;for(auto f=RpAtomicGetFrame(a);f;f=RwFrameGetParent(f))if(!strcmp(GetFrameNodeName(f),meta->text)){retained=true;break;}
        if(retained)continue;
        auto dummy=ParentPart(RpAtomicGetFrame(a));if(!dummy)continue;
        auto geometryWorld=Relative(RpAtomicGetFrame(a),dummy);
        auto light=anchor(model.layouts[meta->tuningLayout]);if(!light)continue;
        auto geometryFrame=RwFrameCreate();if(!geometryFrame)continue;
        strcpy_s(GetFrameNodeName(geometryFrame),24,"mvl_geometry");
        auto local=OriginalVertexSpace(a,model.layouts[meta->tuningLayout])?Identity():ToLocal(geometryWorld,Relative(light,dummy));memcpy(RwFrameGetMatrix(geometryFrame),&local,sizeof(local));
        RwFrameAddChild(light,geometryFrame);RpAtomicSetFrame(a,geometryFrame);
    }
    for(int index:model.originalMarkers){
        if(index<0||index>=(int)model.layouts.size())continue;
        auto& layout=model.layouts[index];auto it=model.parts.find(layout.key);
        if(it!=model.parts.end()&&!d->rebuiltParts.count(it->second.id))anchor(layout);
    }
    RwFrameUpdateObjects(RpClumpGetFrame(clump));
}
static std::shared_ptr<Model> loading;
static void RawClump(RpClump* clump){
    if(!module)return;
    if(loading){
        auto markers=TagClump(clump,*loading);auto sets=Snapshot(clump,*loading,markers,loading->record);++loading->files;
        for(auto& item:loading->parts){auto& part=item.second;if(part.key==part.id){auto found=sets.find(part.key);if(found!=sets.end())part.variants.push_back(std::move(found->second));}else{part.variants.resize(loading->files+1);auto found=sets.find(part.key);if(found!=sets.end())part.variants.back()=std::move(found->second);}}
        for(auto a:Atomics(clump))if(vehatomicnames::Data(a,vehatomicnames::offset)->tuningKey>=0){RpClumpRemoveAtomic(clump,a);RpAtomicDestroy(a);}
    }else{
        auto record=*reinterpret_cast<void**>(module+0x154760);auto data=Data(clump);if(!record||!data)return;
        data->model=std::make_shared<Model>();data->model->record=record;data->model->base=clump;data->ownsBase=true;
        data->model->originalMarkers=TagClump(clump,*data->model);
    }
}
using LoadFn=bool(__thiscall*)(void*);static LoadFn loadOriginal=nullptr;static void* swapOriginal=nullptr;
static bool __fastcall Load(void* record,void*){
    auto vmi=*reinterpret_cast<unsigned char**>(static_cast<unsigned char*>(record)+0x14);auto base=vmi?*reinterpret_cast<RpClump**>(vmi+0x28):nullptr;
    auto data=Data(base);auto previous=loading;loading=data?data->model:nullptr;
    if(loading){auto originals=Snapshot(base,*loading,loading->originalMarkers);loading->files=0;for(auto& item:loading->parts){item.second.variants.resize(1);item.second.variants[0]=std::move(originals[item.first]);}}
    bool result=loadOriginal(record);
    if(loading){
        auto bytes=static_cast<unsigned char*>(record);int& count=*reinterpret_cast<int*>(bytes+0x800);
        auto pending=mvllimits::pending.find(record);
        if(result&&pending!=mvllimits::pending.end()){
            // Process each additional DFF through the same MVL reader, TXD
            // context and classifier, within the existing nine-buffer layout.
            std::array<unsigned char,0x1B34> originalGroups;memcpy(originalGroups.data(),bytes+0x800,originalGroups.size());
            mvllimits::CaptureGroups(record,loading->legacy);
            auto extra=std::move(pending->second);mvllimits::pending.erase(pending);
            for(auto& entry:extra){
                *reinterpret_cast<void**>(bytes+0x364)=entry.second.Release();*reinterpret_cast<unsigned*>(bytes+0x3A4)=entry.second.size;
                bool loaded=loadOriginal(record);
                if(loaded)mvllimits::CaptureGroups(record,loading->legacy);
                mvllimits::FreeGroups(record);
                if(logFile){fprintf(logFile,"Tuning99 file=tuning%d.dff loaded=%d\n",entry.first,loaded);fflush(logFile);}
                result=result&&loaded;
            }
            memcpy(bytes+0x800,originalGroups.data(),originalGroups.size());
            for(auto& legacy:loading->legacy)if(legacy.group<20){auto group=bytes+0x804+legacy.group*0x15C;
                if(legacy.group>=count){memcpy(group,legacy.options.front().header.data(),0x15C);count=legacy.group+1;}
                *reinterpret_cast<int*>(group+0x30)=(int)legacy.options.size();
            }
        }
        loading->nativeCount=loading->legacy.empty()?count:(int)loading->legacy.size();int groupIndex=loading->nativeCount;
        for(auto& item:loading->parts){auto& part=item.second;
            if(part.variants.size()<2){part.group=-1;continue;}
            part.group=groupIndex++;
            // The native record physically holds 20 groups. Additional modules
            // remain clump-owned and are exposed by the menu adapters.
            if(part.group<20){auto group=static_cast<unsigned char*>(record)+0x804+part.group*0x15C;memset(group,0,0x15C);strncpy_s(reinterpret_cast<char*>(group),24,part.label.c_str(),_TRUNCATE);strcpy_s(reinterpret_cast<char*>(group+24),24,parts[part.id]);*reinterpret_cast<int*>(group+0x30)=(int)part.variants.size();*reinterpret_cast<int*>(group+0x34)=1;*reinterpret_cast<int*>(group+0x38)=1;count=part.group+1;}
            if(logFile)fprintf(logFile,"Tuning module %s group=%d parent=%d options=%u\n",part.label.c_str(),part.group,part.parent,(unsigned)part.variants.size());
        }
    }
    loading=previous;return result;
}
static int Choice(const Part& part,const std::map<int,int>& selected){auto it=selected.find(part.key);return it==selected.end()?0:it->second;}
static bool Active(const Model& model,const Part& part,const std::map<int,int>& selected,int depth=0){if(depth>64)return false;if(part.parent<0)return true;auto it=model.parts.find(part.parent);if(it==model.parts.end())return false;int choice=Choice(it->second,selected);return choice>=0&&choice<(int)it->second.variants.size()&&!it->second.variants[choice].empty()&&Active(model,it->second,selected,depth+1);}
static void Visibility(CVehicle* vehicle){
    auto d=vehicle?Data(vehicle->m_pRwClump):nullptr;if(!d||!d->model||d->selected.empty())return;
    auto atoms=Atomics(vehicle->m_pRwClump);
    for(auto a:atoms){auto meta=vehatomicnames::Data(a,vehatomicnames::offset);auto it=d->model->parts.find(meta->tuningKey);if(it==d->model->parts.end()||!d->rebuiltParts.count(it->second.id))continue;auto dummy=ParentPart(RpAtomicGetFrame(a));if(!dummy)continue;
        auto state=GetComponentDamageState(*vehicle,dummy);bool visible=state!=VehicleComponentState::Detached;
        for(auto f=RpAtomicGetFrame(a);visible&&f&&f!=dummy;f=RwFrameGetParent(f)){std::string name=GetFrameNodeName(f);if(OkName(name)&&state!=VehicleComponentState::Ok)visible=false;if(DamagedName(name)&&state!=VehicleComponentState::Damaged)visible=false;}
        auto flags=RpAtomicGetFlags(a);RpAtomicSetFlags(a,visible?flags|rpATOMICRENDER:flags&~rpATOMICRENDER);
    }
}
static void Prune(RwFrame* frame,const std::set<RwFrame*>& oldFrames){for(auto child=frame->child;child;){auto next=child->next;if(PartId(GetFrameNodeName(child))<0){Prune(child,oldFrames);if(!child->child&&oldFrames.count(child))RwFrameDestroy(child);}child=next;}}
static bool ApplyClump(RpClump* clump,Part& changedPart,int selection){
    auto d=Data(clump);if(!d||!d->model||selection<0||selection>=(int)changedPart.variants.size())return false;auto& model=*d->model;
    if(!Active(model,changedPart,d->selected))return false;
    auto target=CClumpModelInfo::GetFrameFromName(clump,parts[changedPart.id]);if(!target)return false;
    auto choices=d->selected;choices[changedPart.key]=selection;
    struct Pending {RpAtomic* atomic;RwFrame* frame;};std::vector<Pending> pending;std::vector<RwFrame*> allocated;
    std::map<std::string,RwFrame*> frames;std::map<std::pair<int,std::string>,RwFrame*> terminals;
    auto rollback=[&](){for(auto p:pending)if(p.atomic)RpAtomicDestroy(p.atomic);for(auto it=allocated.rbegin();it!=allocated.rend();++it)RwFrameDestroy(*it);};
    for(auto& item:model.parts){auto& part=item.second;if(part.id!=changedPart.id||!Active(model,part,choices))continue;int choice=Choice(part,choices);if(choice<0||choice>=(int)part.variants.size())continue;
        for(auto& mesh:part.variants[choice]){
            RwFrame* parent=nullptr;
            if(part.parent>=0){auto found=terminals.find({part.parent,mesh.parentName});if(found==terminals.end())continue;parent=found->second;}
            std::string path=std::to_string(part.key)+":"+mesh.parentName;
            for(auto& node:mesh.chain){path+="/"+node.name;auto found=frames.find(path);if(found!=frames.end()){parent=found->second;continue;}
                auto f=RwFrameCreate();if(!f){rollback();return false;}allocated.push_back(f);strncpy_s(GetFrameNodeName(f),24,node.name.c_str(),_TRUNCATE);memcpy(RwFrameGetMatrix(f),&node.matrix,sizeof(RwMatrix));if(parent)RwFrameAddChild(parent,f);frames[path]=f;parent=f;terminals[{part.key,node.name}]=f;
            }
            if(mesh.atomic){
                auto geometryFrame=RwFrameCreate();if(!geometryFrame){rollback();return false;}
                allocated.push_back(geometryFrame);strcpy_s(GetFrameNodeName(geometryFrame),24,"mvl_geometry");
                memcpy(RwFrameGetMatrix(geometryFrame),&mesh.geometryMatrix,sizeof(RwMatrix));RwFrameAddChild(parent,geometryFrame);
                auto a=RpAtomicClone(mesh.atomic.get());if(!a){rollback();return false;}
                RpAtomicSetFrame(a,geometryFrame);pending.push_back({a,geometryFrame});
            }
        }
    }
    std::set<RwFrame*> oldFrames;
    for(auto a:Atomics(clump)){auto meta=vehatomicnames::Data(a,vehatomicnames::offset);auto it=model.parts.find(meta->tuningKey);if(it==model.parts.end()||it->second.id!=changedPart.id)continue;
        for(auto f=RpAtomicGetFrame(a);f&&f!=target;f=RwFrameGetParent(f))oldFrames.insert(f);RpClumpRemoveAtomic(clump,a);RpAtomicDestroy(a);
    }
    std::vector<RwFrame*> oldTree;Frames(target,oldTree);
    for(auto f:oldTree)if(f!=target&&ParentPart(f)==target&&LightName(GetFrameNodeName(f)))oldFrames.insert(f);
    Prune(target,oldFrames);
    for(auto f:allocated)if(!RwFrameGetParent(f))RwFrameAddChild(target,f);
    for(auto p:pending)RpClumpAddAtomic(clump,p.atomic);
    RwFrameUpdateObjects(target);d->selected=std::move(choices);d->rebuiltParts.insert(changedPart.id);return true;
}
static __declspec(naked) bool CallOriginal(CVehicle*,int,int){__asm {
 mov ecx,[esp+4]
 mov edx,[esp+8]
 push [esp+12]
 call dword ptr [swapOriginal]
 add esp,4
 ret
}}
static mvllimits::LegacyGroup* LegacyGroup(CVehicle* vehicle,int group){auto d=vehicle?Data(vehicle->m_pRwClump):nullptr;if(d&&d->model)for(auto& legacy:d->model->legacy)if(legacy.group==group)return &legacy;return nullptr;}
static bool LegacySwap(CVehicle* vehicle,mvllimits::LegacyGroup& legacy,int selection){
    auto d=Data(vehicle->m_pRwClump);if(!d||!d->model||selection<0||selection>=(int)legacy.options.size())return false;
    auto record=static_cast<unsigned char*>(d->model->record);int slot=legacy.group<20?legacy.group:0;
    auto group=record+0x804+slot*0x15C;mvllimits::GroupBytes original;memcpy(original.data(),group,original.size());
    auto staged=mvllimits::Stage(legacy.options[selection]);memcpy(group,staged.data(),staged.size());
    auto extra=reinterpret_cast<unsigned char*(__fastcall*)(CVehicle*)>(module+0x90240)(vehicle);int previous=extra?*reinterpret_cast<int*>(extra+4+slot*4):0;
    bool result=CallOriginal(vehicle,slot,1);memcpy(group,original.data(),original.size());
    if(extra)*reinterpret_cast<int*>(extra+4+slot*4)=result&&legacy.group<20?selection:previous;
    if(result){d->legacySelected[legacy.group]=selection;if(changed)changed(vehicle);}return result;
}
static bool __cdecl Dispatch(CVehicle* vehicle,int group,int selection){
    if(auto legacy=LegacyGroup(vehicle,group))return LegacySwap(vehicle,*legacy,selection);
    auto d=vehicle?Data(vehicle->m_pRwClump):nullptr;
    if(d&&d->model)for(auto& item:d->model->parts){auto& part=item.second;if(part.group!=group||group<0)continue;
        if(!ApplyClump(vehicle->m_pRwClump,part,selection))return false;Visibility(vehicle);
        if(group<20){auto extra=reinterpret_cast<void*(__fastcall*)(CVehicle*)>(module+0x90240)(vehicle);if(extra)*reinterpret_cast<int*>(static_cast<char*>(extra)+4+group*4)=selection;}
        if(changed)changed(vehicle);if(logFile){fprintf(logFile,"Tuning modular swap model=%d module=%s variant=%d\n",vehicle->m_nModelIndex,part.label.c_str(),selection);fflush(logFile);}return true;
    }
    bool result=CallOriginal(vehicle,group,selection);if(result&&changed)changed(vehicle);return result;
}
static __declspec(naked) void Swap(){__asm {
 push [esp+4]
 push edx
 push ecx
 call Dispatch
 add esp,12
 ret
}}
// Filter the existing Alt+7/Alt+8 menu per vehicle; never rewrite the
// model-wide group count when a parent module is hidden on one instance.
static CVehicle* menuVehicle=nullptr;
static std::vector<int> menuGroups;
static Part* OwnedGroup(CVehicle* vehicle,int group){auto d=vehicle?Data(vehicle->m_pRwClump):nullptr;if(d&&d->model)for(auto& item:d->model->parts)if(item.second.group==group&&group>=0)return &item.second;return nullptr;}
static std::vector<int> VisibleGroups(CVehicle* vehicle){
    std::vector<int> result;auto d=vehicle?Data(vehicle->m_pRwClump):nullptr;if(!d||!d->model)return result;
    for(int group=0;group<d->model->nativeCount;++group)result.push_back(group);
    for(auto& item:d->model->parts)if(item.second.group>=0&&Active(*d->model,item.second,d->selected))result.push_back(item.second.group);
    return result;
}
static int MenuPhysical(int index){return index>=0&&index<(int)menuGroups.size()?menuGroups[index]:-1;}
static int __fastcall MenuCountBody(CVehicle* vehicle){
    int& cursor=*reinterpret_cast<int*>(module+0x1C316C);int previous=vehicle==menuVehicle?MenuPhysical(cursor):-1;
    menuVehicle=vehicle;menuGroups=VisibleGroups(vehicle);
    auto d=vehicle?Data(vehicle->m_pRwClump):nullptr;
    if(!d||!d->model){int count=reinterpret_cast<int(__fastcall*)(int)>(module+0x7F940)(vehicle->m_nModelIndex);for(int i=0;i<count;++i)menuGroups.push_back(i);}
    auto found=std::find(menuGroups.begin(),menuGroups.end(),previous);cursor=found!=menuGroups.end()?(int)(found-menuGroups.begin()):0;
    return (int)menuGroups.size();
}
static const char* __fastcall MenuNameBody(int model,int index){int group=MenuPhysical(index);if(auto legacy=LegacyGroup(menuVehicle,group))return legacy->name.c_str();auto p=OwnedGroup(menuVehicle,group);return p?p->label.c_str():reinterpret_cast<const char*(__fastcall*)(int,int)>(module+0x7F900)(model,group);}
static int __fastcall MenuVariantsBody(int model,int index){int group=MenuPhysical(index);if(auto legacy=LegacyGroup(menuVehicle,group))return (int)legacy->options.size();auto p=OwnedGroup(menuVehicle,group);return p?(int)p->variants.size():reinterpret_cast<int(__fastcall*)(int,int)>(module+0x7F960)(model,group);}
static int __fastcall MenuSelected(CVehicle* vehicle,int index){int group=MenuPhysical(index);auto d=Data(vehicle->m_pRwClump);if(LegacyGroup(vehicle,group)){auto choice=d->legacySelected.find(group);return choice==d->legacySelected.end()?0:choice->second;}auto p=OwnedGroup(vehicle,group);return p&&d?Choice(*p,d->selected):reinterpret_cast<int(__fastcall*)(CVehicle*,int)>(module+0x7F9A0)(vehicle,group);}
static bool __cdecl MenuDispatch(CVehicle* v,int index,int selection){return Dispatch(v,MenuPhysical(index),selection);}
static __declspec(naked) void MenuCount(){
    __asm {
        push edx
        mov ecx,ebx
        call MenuCountBody
        pop edx
        ret
    }
}
static __declspec(naked) void MenuName(){
    __asm {
        push edx
        call MenuNameBody
        pop edx
        ret
    }
}
static __declspec(naked) void MenuVariants(){
    __asm {
        push edx
        call MenuVariantsBody
        pop edx
        ret
    }
}
static __declspec(naked) void MenuSwap(){
    __asm {
        push [esp+4]
        push edx
        push ecx
        call MenuDispatch
        add esp,12
        ret
    }
}
static bool InstallMenu(){
    static bool installed=false;if(installed)return true;
    struct Site {unsigned at,target;void* replacement;};
    Site sites[]={{0x7B827,0x7F940,(void*)MenuCount},{0x7B881,0x7F900,(void*)MenuName},
        {0x7B8F1,0x7F960,(void*)MenuVariants},{0x7B905,0x7F9A0,(void*)MenuSelected},
        {0x7B949,0x7FD70,(void*)MenuSwap},{0x7B95A,0x7F900,(void*)MenuName}};
    for(auto site:sites){auto p=module+site.at;int32_t rel;memcpy(&rel,p+1,4);if(*p!=0xE8||p+5+rel!=module+site.target)return false;}
    // All six sites lie in the same code region. Acquire the region before
    // mutating any call, so protection failure cannot leave half a menu hook.
    DWORD old;if(!VirtualProtect(module+0x7B827,0x138,PAGE_EXECUTE_READWRITE,&old))return false;
    for(auto site:sites){auto p=module+site.at;int32_t rel=(int32_t)((uintptr_t)site.replacement-(uintptr_t)(p+5));memcpy(p+1,&rel,4);}
    FlushInstructionCache(GetCurrentProcess(),module+0x7B827,0x138);DWORD unused;VirtualProtect(module+0x7B827,0x138,old,&unused);installed=true;return true;
}

static void* Hook(unsigned rva,void* replacement) {
    auto site=module+rva;
    const unsigned char expected[]={0x55,0x8B,0xEC,0x83,0xE4,0xF8};
    if(memcmp(site,expected,6))return nullptr;
    auto mem=static_cast<unsigned char*>(VirtualAlloc(nullptr,16,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    if(!mem)return nullptr;
    memcpy(mem,site,6);mem[6]=0xE9;int32_t rel=(int32_t)((uintptr_t)(site+6)-(uintptr_t)(mem+11));memcpy(mem+7,&rel,4);
    DWORD old;if(!VirtualProtect(mem,16,PAGE_EXECUTE_READ,&old)){VirtualFree(mem,0,MEM_RELEASE);return nullptr;}
    FlushInstructionCache(GetCurrentProcess(),mem,16);
    if(!VirtualProtect(site,6,PAGE_EXECUTE_READWRITE,&old)){VirtualFree(mem,0,MEM_RELEASE);return nullptr;}
    unsigned char patch[6]={0xE9,0,0,0,0,0x90};rel=(int32_t)((uintptr_t)replacement-(uintptr_t)(site+5));memcpy(patch+1,&rel,4);
    memcpy(site,patch,6);FlushInstructionCache(GetCurrentProcess(),site,6);DWORD unused;VirtualProtect(site,6,old,&unused);return mem;
}
// Only detour installation: no RW registration or model work under loader lock.
static void InstallHooks(unsigned char* base) {
    module=base;
    if(!module)return;
    if(!loadOriginal)loadOriginal=reinterpret_cast<LoadFn>(Hook(0x800B0,(void*)Load));
    if(!swapOriginal)swapOriginal=Hook(0x7FD70,(void*)Swap);
    if(loadOriginal && swapOriginal && InstallMenu()){vehatomicnames::rawObserver=RawClump;mvllimits::Install(module);}
}
static void Install() {
    extension=PluginOffset();
    if(extension<0)extension=RpClumpRegisterPlugin(sizeof(ClumpData),pluginId,Construct,Destroy,Copy);
    if(extension<0)return;
    InstallHooks(reinterpret_cast<unsigned char*>(GetModuleHandleA("vehmod_retail.dll")));
}

}
