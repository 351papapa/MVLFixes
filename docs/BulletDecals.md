# MVL bullet decal projection

The retail builder at module RVA 0x42C40 receives a projector constructed
along the shot ray. Oblique hits project that square onto a larger surface
area, stretching the UV footprint. Correct the projector before invoking
the original triangle clipper: find the triangle containing the local hit,
derive its unit normal, face it toward the shot source, and construct an
orthonormal tangent frame. Translation and the authored 0.12-metre half-size
remain unchanged. The basis no longer depends on shot/camera incidence angle.

The patch retains MVL's triangle clipping, original bullethole.png, local
mesh storage, object attachment and lifetime. It adds no new decal renderer
or textures and does not patch the MVL DLL on disk. Unsupported signatures,
invalid triangle indices, degenerate faces or unmatched hit points retain
the original behavior. It targets original RenderWare geometry; independent
USD replacement surfaces with different shapes are not newly projected.

The decompiled __fastcall label is inaccurate: the retail binary passes
ECX/EDX plus six caller-cleaned stack arguments and ends in plain RET. The
small naked adapter preserves that ABI and tail-calls the MinHook trampoline.
It must not be replaced with an ordinary MSVC __fastcall function.

Validation: standalone math tests cover frontal/grazing hits, vertical walls,
back-facing normals, out-of-triangle points and invalid indices. Release
Win32 build and live hook installation pass. Real shooting, camera rotation
and moving-vehicle decal appearance still require visual review.
