#include "GpuRenderer.hpp"
#include "SceneShader.hpp"
#include <gx2/draw.h>
#include <gx2/shaders.h>
#include <gx2/clear.h>
#include <gx2/registers.h>
#include <gx2r/draw.h>
#include <cstring>
#include <cstddef>

namespace motiontest {

/**
 * @brief Load the already-compiled GX2 shader and allocate a vertex buffer.
 * A vertex is a colored triangle corner, and the shader is the small program that tells the GPU how to draw it.
 * The shader is included in the source as binary data, so a Windows shader compiler is not needed.
 */
bool GpuRenderer::initialize(){
    if(!WHBGfxLoadGFDShaderGroup(&shader_,0,kSceneGfd) || !shader_.vertexShader || !shader_.pixelShader){
        shutdown();return false;
    }
    if(!WHBGfxInitShaderAttribute(&shader_,"aPosition",0,offsetof(GPUVertex,clip),GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32) ||
       !WHBGfxInitShaderAttribute(&shader_,"aColor",0,offsetof(GPUVertex,color),GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32) ||
       !WHBGfxInitFetchShader(&shader_)){
        shutdown();return false;
    }
    vertices_.flags=static_cast<GX2RResourceFlags>(GX2R_RESOURCE_BIND_VERTEX_BUFFER |
                                                     GX2R_RESOURCE_USAGE_CPU_WRITE |
                                                     GX2R_RESOURCE_USAGE_GPU_READ);
    vertices_.elemSize=sizeof(GPUVertex);
    // Reserve room for the largest scene we expect. Keeping one reusable buffer avoids allocating GPU memory every frame.
    vertices_.elemCount=MaxVertices;
    if(!GX2RCreateBuffer(&vertices_)){
        shutdown();return false;
    }

    ready_=true;
    return true;
}

/**
 * @brief Tell GX2 to render every triangle currently in the buffer.
 */
void GpuRenderer::draw(){
    if(!ready_||count_==0)return;
    const GX2ChannelMask unusedTarget = static_cast<GX2ChannelMask>(0);
    GX2SetTargetChannelMasks(GX2_CHANNEL_MASK_RGBA,unusedTarget,unusedTarget,unusedTarget,unusedTarget,unusedTarget,unusedTarget,unusedTarget);
    GX2SetDepthOnlyControl(GX2_DISABLE,GX2_DISABLE,GX2_COMPARE_FUNC_ALWAYS);
    GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW,GX2_DISABLE,GX2_DISABLE);
    GX2SetShaderMode(shader_.vertexShader->mode);
    GX2SetFetchShader(&shader_.fetchShader);
    GX2SetVertexShader(shader_.vertexShader);
    GX2SetPixelShader(shader_.pixelShader);
    GX2RSetAttributeBuffer(&vertices_,0,sizeof(GPUVertex),0);
    GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES,count_,0,1);
}

/**
 * @brief Copy the current triangles into GPU memory and display them on both screens.
 * The same vertex data is reused for the TV and the GamePad so it is uploaded only once per frame.
 */
void GpuRenderer::present(const std::vector<GPUVertex>& verts){
    if(!ready_)return;
    if(verts.size()>MaxVertices){
        return;
    }
    count_=unsigned(verts.size());
    void* dest=GX2RLockBufferEx(&vertices_,GX2R_RESOURCE_USAGE_CPU_WRITE);
    if(!dest)return;
    std::memcpy(dest,verts.data(),verts.size()*sizeof(GPUVertex));
    GX2RUnlockBufferEx(&vertices_,GX2R_RESOURCE_USAGE_CPU_WRITE);

    WHBGfxBeginRender();
    WHBGfxBeginRenderTV();
    WHBGfxClearColor(0,0,0,1);
    draw();
    WHBGfxFinishRenderTV();
    WHBGfxBeginRenderDRC();
    WHBGfxClearColor(0,0,0,1);
    draw();
    WHBGfxFinishRenderDRC();
    WHBGfxFinishRender();
}

/**
 * @brief Release the vertex buffer and shader resources.
 */
void GpuRenderer::shutdown(){
    ready_=false;
    if(vertices_.buffer){GX2RDestroyBufferEx(&vertices_,GX2R_RESOURCE_BIND_NONE);vertices_=GX2RBuffer{};}
    if(shader_.vertexShader || shader_.pixelShader || shader_.fetchShaderProgram)
        WHBGfxFreeShaderGroup(&shader_);
    shader_=WHBGfxShaderGroup{};
}
}
