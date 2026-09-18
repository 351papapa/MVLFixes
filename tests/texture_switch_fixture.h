#pragma once
namespace vehlight {
    inline void ApplyTexSubtreeRec(RwFrame* f, RwTexture* tex) {
        if (!f || !tex) return;
        RwFrameForAllObjects(f, [](RwObject* obj, void* data)->RwObject* {
            if (RwObjectGetType(obj) == rpATOMIC) {
                RpAtomic* atomic = reinterpret_cast<RpAtomic*>(obj);
                RpGeometry* geo = vehmaterial::PrivateGeometry(atomic);
                if (geo) for (int i = 0; i < RpGeometryGetNumMaterials(geo); ++i)
                    RpMaterialSetTexture(RpGeometryGetMaterial(geo, i), (RwTexture*)data);
            }
            return obj;
            }, tex);
        RwFrameForAllChildren(f, [](RwFrame* child, void* data)->RwFrame* {
            ApplyTexSubtreeRec(child, reinterpret_cast<RwTexture*>(data));
            return child;
            }, tex);
    }
}
