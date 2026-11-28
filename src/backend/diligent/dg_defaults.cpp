// dg_defaults.cpp: Diligent's description structs as its headers default them.
//
// Diligent's structs carry their defaults as C++ member initialisers (a sampler
// filters linearly, a blend target writes every channel, an engine gets its
// descriptor pool sizes); its C interface has the same layout but no defaults,
// and a zeroed struct means something else. Each function here hands the C
// renderer a struct as C++ would make it, so those defaults live in one place:
// Diligent's own headers. This is the only C++ in Bare, and only bare_rt builds it.
#include "EngineFactoryVk.h"
#include "RenderDevice.h"
#include "DeviceContext.h"

using namespace Diligent;

#define DEFAULTS(Type, name) extern "C" void bare__dg_##name(Type *out) { *out = Type{}; }

DEFAULTS(EngineVkCreateInfo, engine)
DEFAULTS(SwapChainDesc, swap_chain)
DEFAULTS(TextureDesc, texture)
DEFAULTS(TextureViewDesc, texture_view)
DEFAULTS(BufferDesc, buffer)
DEFAULTS(SamplerDesc, sampler)
DEFAULTS(ShaderCreateInfo, shader)
DEFAULTS(GraphicsPipelineStateCreateInfo, graphics_pipeline)
DEFAULTS(ComputePipelineStateCreateInfo, compute_pipeline)
DEFAULTS(DispatchComputeAttribs, dispatch_compute)
DEFAULTS(LayoutElement, layout_element)
DEFAULTS(CopyTextureAttribs, copy_texture)
DEFAULTS(DrawAttribs, draw)
DEFAULTS(Box, box)
DEFAULTS(TextureSubResData, subresource)
DEFAULTS(BufferData, buffer_data)
DEFAULTS(BLASTriangleDesc, blas_triangles)
DEFAULTS(BottomLevelASDesc, blas)
DEFAULTS(TopLevelASDesc, tlas)
DEFAULTS(BLASBuildTriangleData, blas_build_triangles)
DEFAULTS(BuildBLASAttribs, build_blas)
DEFAULTS(TLASBuildInstanceData, tlas_instance)
DEFAULTS(BuildTLASAttribs, build_tlas)
