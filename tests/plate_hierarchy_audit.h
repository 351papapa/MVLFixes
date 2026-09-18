#pragma once
namespace plateaudit {
static RwFrame* Node(RwFrame* p,const char* name,float x,float y,float z){auto f=RwFrameCreate();strcpy_s(GetFrameNodeName(f),24,name);RwFrameGetMatrix(f)->pos={x,y,z};RwMatrixUpdate(RwFrameGetMatrix(f));if(p)RwFrameAddChild(p,f);return f;}
static bool Near(const RwV3d& a,const RwV3d& b){return fabs(a.x-b.x)<0.001f&&fabs(a.y-b.y)<0.001f&&fabs(a.z-b.z)<0.001f;}
static bool OffsetFixture(RpAtomic* source,FILE* log){
 auto c=RpClumpCreate();auto root=Node(nullptr,"fixture",3,4,5);RpClumpSetFrame(c,root);
 auto dummy=Node(root,"bump_rear_dummy",0,-2,0.4f);
 auto body=Node(dummy,"bump_rear_hi_ok",0.2f,0.1f,0.3f);
 RwFrameGetMatrix(body)->right={0,1,0};RwFrameGetMatrix(body)->up={-1,0,0};RwMatrixUpdate(RwFrameGetMatrix(body));
 auto plate=Node(body,"carplate_ok",0.3f,0.5f,0.2f);
 auto brake=Node(body,"brake_m_ok",0.2f,0.7f,0.4f);
 Node(body,"carplate",0.1f,0.6f,0.8f); // empty marker, same support as a mesh
 Node(body,"headlights",0.3f,0.4f,0.9f);
 for(auto frame:{body,plate,brake}){auto a=RpAtomicClone(source);*vehatomicnames::Data(a,vehatomicnames::offset)={};RpAtomicSetFrame(a,frame);RpClumpAddAtomic(c,a);}
 vehatomicnames::CaptureClump(c);auto model=std::make_shared<mvltuning::Model>();model->base=c;auto d=mvltuning::Data(c);d->model=model;
 model->originalMarkers=mvltuning::TagClump(c,*model);
 auto plateExpected=mvltuning::Relative(plate,dummy).pos;auto brakeExpected=mvltuning::Relative(brake,dummy).pos;
 for(auto a:mvltuning::Atomics(c))RpAtomicSetFrame(a,dummy); // emulate already baked geometry
 RwFrameRemoveChild(body);RwFrameDestroyHierarchy(body);
 auto sets=mvltuning::Snapshot(c,*model,model->originalMarkers);for(auto& part:model->parts)part.second.variants[0]=std::move(sets[part.first]);
 mvltuning::RestoreLightAnchors(c);vehatomicnames::Restore(c);
 auto pf=CClumpModelInfo::GetFrameFromName(c,"carplate_ok"),bf=CClumpModelInfo::GetFrameFromName(c,"brake_m_ok");
 fprintf(log,"fixture anchors=%p/%p expected plate=%.3f,%.3f,%.3f brake=%.3f,%.3f,%.3f\n",pf,bf,plateExpected.x,plateExpected.y,plateExpected.z,brakeExpected.x,brakeExpected.y,brakeExpected.z);
 if(pf){auto p=mvltuning::Relative(pf,dummy).pos;fprintf(log,"actual plate=%.3f,%.3f,%.3f\n",p.x,p.y,p.z);}
 for(auto a:mvltuning::Atomics(c)){auto p=mvltuning::Relative(RpAtomicGetFrame(a),dummy).pos;fprintf(log,"geometry %s=%.3f,%.3f,%.3f\n",vehatomicnames::OriginalName(a),p.x,p.y,p.z);}
 bool pass=pf&&bf&&Near(mvltuning::Relative(pf,dummy).pos,plateExpected)&&Near(mvltuning::Relative(bf,dummy).pos,brakeExpected);
 pass=pass&&CClumpModelInfo::GetFrameFromName(c,"carplate")&&CClumpModelInfo::GetFrameFromName(c,"headlights");
 for(auto a:mvltuning::Atomics(c)){auto meta=vehatomicnames::Data(a,vehatomicnames::offset);if(vehatomicnames::Valid(*meta))pass=pass&&Near(mvltuning::Relative(RpAtomicGetFrame(a),dummy).pos,model->layouts[meta->tuningLayout].chain.back().matrix.pos);}
 fprintf(log,"%s nonzero light offsets restored; unbaked mesh authored transform restored; empty carplate/headlights restored\n",pass?"PASS":"FAIL");
 bool swap=mvltuning::ApplyClump(c,model->parts.at(7),0);pf=CClumpModelInfo::GetFrameFromName(c,"carplate_ok");bf=CClumpModelInfo::GetFrameFromName(c,"brake_m_ok");
 swap=swap&&pf&&bf&&Near(mvltuning::Relative(pf,dummy).pos,plateExpected)&&Near(mvltuning::Relative(bf,dummy).pos,brakeExpected);
 for(auto a:mvltuning::Atomics(c)){auto meta=vehatomicnames::Data(a,vehatomicnames::offset);swap=swap&&Near(mvltuning::Relative(RpAtomicGetFrame(a),dummy).pos,model->layouts[meta->tuningLayout].chain.back().matrix.pos);}
 auto parent=pf?RwFrameGetParent(pf):nullptr;
 if(parent){auto before=mvltuning::Relative(pf,dummy).pos;RwFrameGetMatrix(parent)->pos.x+=0.75f;RwMatrixUpdate(RwFrameGetMatrix(parent));auto after=mvltuning::Relative(pf,dummy).pos;before.x+=0.75f;swap=swap&&Near(before,after);}else swap=false;
 fprintf(log,"%s tuning rebuild preserves offsets and geometry; parent motion moves emitter\n",swap?"PASS":"FAIL");
 RpClumpDestroy(c);return pass&&swap;
}
static void Run(){
 static bool done=false;if(done)return;
 auto info=CModelInfo::GetModelInfo(4795);if(!info)return;
 auto source=reinterpret_cast<CClumpModelInfo*>(info)->m_pClump;if(!source)return;
 done=true;FILE* f=nullptr;fopen_s(&f,"MVLFixes_plate_audit.log","w");if(!f)return;
 auto data=mvltuning::Data(source);
 if(!data||!data->model){fprintf(f,"FAIL: no captured tuning model\n");fclose(f);return;}
 auto& model=*data->model;
 for(auto a:mvltuning::Atomics(source)){auto meta=vehatomicnames::Data(a,vehatomicnames::offset);if(meta->tuningLayout>=0&&vehatomicnames::Valid(*meta))fprintf(f,"actual source %s verticesUnchanged=%d\n",meta->text,mvltuning::OriginalVertexSpace(a,model.layouts[meta->tuningLayout]));}
 bool pass=OffsetFixture(mvltuning::Atomics(source).front(),f);
 for(auto& item:model.parts){fprintf(f,"part=%s variants=%u\n",item.second.label.c_str(),(unsigned)item.second.variants.size());}
 auto found=model.parts.find(7);
 if(found==model.parts.end()){fprintf(f,"FAIL: missing bump_rear\n");fclose(f);return;}
 auto& part=found->second;
 for(size_t i=0;i<part.variants.size();++i){fprintf(f,"variant=%u\n",(unsigned)i);for(auto& m:part.variants[i]){fprintf(f," mesh=%s chain=",m.name.c_str());for(auto& n:m.chain)fprintf(f,"/%s",n.name.c_str());fprintf(f,"\n");}}
 auto copy=RpClumpClone(source);if(!copy){fclose(f);return;}
 for(int choice:{0,1,2,0}){
  bool ok=mvltuning::ApplyClump(copy,part,choice);int bodies=0,plates=0;std::multiset<std::string> actual,expected;
  if(choice<(int)part.variants.size())for(auto& m:part.variants[choice])if(m.atomic)expected.insert(m.name);
  for(auto a:mvltuning::Atomics(copy)){
   auto meta=vehatomicnames::Data(a,vehatomicnames::offset);if(meta->tuningKey!=7)continue;
   std::string n=vehatomicnames::OriginalName(a);actual.insert(n);
   if(n.find("bump_rear_hi")==0)++bodies;
   if(n.find("carplate")==0){++plates;auto logical=RwFrameGetParent(RpAtomicGetFrame(a));auto p=logical?RwFrameGetParent(logical):nullptr;fprintf(f," choice=%d plate=%s parent=%s\n",choice,n.c_str(),p?GetFrameNodeName(p):"NULL");}
  }
  bool row=ok&&actual==expected&&bodies>=2;
  fprintf(f,"%s choice=%d applied=%d bodies=%d plates=%d actual=%u expected=%u\n",row?"PASS":"FAIL",choice,ok,bodies,plates,(unsigned)actual.size(),(unsigned)expected.size());pass=pass&&row;
 }
 RpClumpDestroy(copy);fprintf(f,"RESULT=%s\n",pass?"PASS":"FAIL");fclose(f);
}
}
