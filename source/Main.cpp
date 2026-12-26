#include "GameLogPath.h"
#ifdef MVL_FIXES_SELFTEST
#define VEH_TUNING99_AUDIT
#endif
#include "plugin.h"
#include "CModelInfo.h"
#include "game_vc/CClumpModelInfo.h"
#include "game_vc/CVehicleModelInfo.h"
#include "vehicle_flags_view.h"
#include "mvl_node_rules.h"
#include "vehicle_atomic_names.h"
#include "mvl_tuning_groups.h"
#include "vanilla_light_hierarchy.h"
#include "archive_file_cap.h"
#include "widescreen_compat.h"
#include "stinger_restart.h"
#include "colmodel_pool_exit.h"
#include "envmap_restart.h"
#include "mvl_fixes_api.h"
#include "envmap_frame.h"
#include "mvl_decal_fix.h"
#include "mvl_collision_fix.h"
#include "mvl_model_refresh.h"
#include "crosshair_aim_fix.h"
#include "cargen_model_guard.h"
#include "mvl_handling_reloc.h"
#ifdef MVL_FIXES_SELFTEST
#include "CTxdStore.h"
#include "tests/vehicle_material_instances.h"
#include "tests/mvl_vehicle_txd.h"
#include "tests/texture_switch_fixture.h"
#include "tests/vehicle_tuning99_audit.h"
#endif
#ifdef MVL_PLATE_AUDIT
#include "tests/plate_hierarchy_audit.h"
#endif
using namespace plugin;
extern "C" void MVLFixes_InstallRiot();
namespace {
std::vector<void(__cdecl*)(CVehicle*)> clients;
void __cdecl Notify(CVehicle* vehicle){for(auto callback:clients)callback(vehicle);}
bool __cdecl Subscribe(void(__cdecl* callback)(CVehicle*)){
    if(!callback)return false;
    if(std::find(clients.begin(),clients.end(),callback)==clients.end())clients.push_back(callback);
    return true;
}
bool __cdecl Ready(){return vehatomicnames::moveHookInstalled && vehatomicnames::RefreshOffset() &&
    (!GetModuleHandleW(L"vehmod_retail.dll") || (mvltuning::loadOriginal&&mvltuning::swapOriginal&&mvllimits::fileOriginal&&mvllimits::paintOriginal));}
void __cdecl Prepare(CVehicle* vehicle){if(vehicle&&vehicle->m_pRwClump){mvltuning::RestoreLightAnchors(vehicle->m_pRwClump);vehatomicnames::Restore(vehicle->m_pRwClump);}}
bool __cdecl CanEdit(RpAtomic* atomic){return vehatomicnames::AllowMaterialChange(atomic);}
void __cdecl Visibility(CVehicle* vehicle){mvltuning::Visibility(vehicle);}
const char* __cdecl OriginalName(RpAtomic* atomic){return vehatomicnames::OriginalName(atomic);}
const MVLFixesApiV1 api={sizeof(MVLFixesApiV1),1,Ready,Prepare,CanEdit,Visibility,Subscribe,OriginalName};
FILE* logFile=nullptr;
class MvlFixesPlugin {
public:
    MvlFixesPlugin(){
        MVLFixes_InstallRiot();
        mvlenv::Install();
        mvlwidescreen::Start();
        mvlmodelrefresh::Install();
        mvltuning::changed=Notify;
#ifdef MVL_FIXES_SELFTEST
        mvllimits::auditFile=tuning99audit::Inject;
        vehmaterial::canEdit=vehatomicnames::AllowMaterialChange;
#endif
        // Capture names on the first archive read, before MVL collapses frames.
        archivecap::onMvlMapped=[](unsigned char* module){
            mvlcolpool::Install(module);
            vehatomicnames::InstallMvlReader(module);
            mvltuning::InstallHooks(module);
        };
        archivecap::WatchDllLoad();
        mvlcolpool::Install();
        archivecap::Install("ASI startup");
        Events::attachRwPluginsEvent+=[]{
            mvlenvmap::Install();
            mvlwidescreen::Report();
            archivecap::Install("attachRwPlugins");
            vehatomicnames::Install(vehlight::IsRecoverableMeshName);
            mvltuning::Install();
            vanillaLightHierarchy::Install();
            mvlhandlingreloc::InstallReloc("attachRwPlugins");
        };
        // MVL may load after attachRwPlugins; patch before archive registration.
        Events::initRwEvent+=[]{mvlcolpool::Install(); archivecap::Install("initRw"); mvlwidescreen::Report(); cargenguard::Install(logFile); mvlhandlingreloc::Install("initRw", logFile);};
        Events::initGameEvent+=[]{mvlhandlingreloc::Install("initGame", logFile);};
        Events::gameProcessEvent+=[]{
            mvlcollision::Install();
            mvldecalfix::Install();
            mvlstinger::Install();
            mvlcolpool::Install();
            mvlwidescreen::Report();
            archivecap::Install("gameProcess fallback");
            vehatomicnames::InstallMvlReader();
            if(!logFile)PluginLogFopenS(&logFile,GameLogPath("MVLFixes.log"),"w");
            mvltuning::logFile=logFile;
            crosshairaim::Install(logFile);
            cargenguard::Install(logFile);
            cargenguard::LogStatus(logFile);
            mvlhandlingreloc::Install("gameProcess", logFile);
            mvlhandlingreloc::LogStatus(logFile);
            vehatomicnames::LogStatus(logFile);
#ifdef MVL_PLATE_AUDIT
            plateaudit::Run();
#endif
#ifdef MVL_FIXES_SELFTEST
            tuning99audit::Run();
            modularaudit::Run();
#endif
        };
    }
} instance;
}
extern "C" const MVLFixesApiV1* __cdecl MVLFixes_GetApi(uint32_t version){return version==1?&api:nullptr;}
