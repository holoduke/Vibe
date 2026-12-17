#pragma once
#include "engine/vk_engine/internal.h"
#include "cat_mesh.h"
#include <cstring>
#include <chrono>
#include <cstdlib>

namespace vibe::street_cats {
// Static bind meshes, with one pair of joint palettes per cat / in-flight frame.
// The vertex shader skins both poses so even whiskers have motion vectors.
struct Renderer {
    struct History {
        Skeleton bones{};
        Mat root{1};
        uint64_t frame=0;
        int lod=-1;
    };
    struct Stream {
        Vec p;
        uint32_t normal,colour[3],weights;
    };
    static_assert(sizeof(Stream)==32 && sizeof(Skeleton)==31*64);
    struct Level {
        VkDeviceSize offset=0;
        uint32_t start=0,count=0;
    } levels[3];

    History history[2];
    VkBuffer buffer{};
    VmaAllocation memory{};
    unsigned char* cpu=nullptr;
    static constexpr VkDeviceSize stride=2*sizeof(Skeleton);
    VkDeviceSize index_offset=0;
    VkDeviceAddress palette=0;
    bool tried=false;

    void destroy(VmaAllocator allocator) {
        if (buffer) vmaDestroyBuffer(allocator,buffer,memory);
        *this=Renderer{};
    }

    bool init(VmaAllocator allocator,VkDevice device) {
        tried=true;
        Model model;
        if (!model.load()) {
            log::info("[cats] missing or invalid street_cat.bin");
            return false;
        }
        index_offset=stride*2*kFrameOverlap;
        for (int i=0;i<3;++i) {
            const auto& src=model.levels[i];
            levels[i]={index_offset,src.start,uint32_t(src.indices.size())};
            index_offset+=src.samples.size()*sizeof(Stream);
        }
        const auto& last=model.levels.back();
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size=index_offset+4*(last.start+last.indices.size());
        info.usage=VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT|VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        VmaAllocationCreateInfo alloc{};
        alloc.flags=VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT|VMA_ALLOCATION_CREATE_MAPPED_BIT;
        alloc.usage=VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        VmaAllocationInfo map{};
        if (vmaCreateBuffer(allocator,&info,&alloc,&buffer,&memory,&map)!=VK_SUCCESS) {
            log::info("[cats] cannot allocate skin stream");
            return false;
        }
        cpu=static_cast<unsigned char*>(map.pMappedData);
        palette=buffer_device_address(device,buffer);
        for (int i=0;i<3;++i) {
            const auto& level=model.levels[i];
            Stream* out=reinterpret_cast<Stream*>(cpu+levels[i].offset);
            for (const Sample& v:level.samples) {
                // A fixed high byte keeps each word finite in the float vertex attributes.
                const uint32_t w=0x20000000u|v.a|(uint32_t(v.b)<<8)|(uint32_t(v.blend)<<16);
                *out++={v.p,glm::packSnorm4x8(glm::vec4(v.n,.25f)),{v.coat[0],v.coat[1],v.coat[2]},w};
            }
            std::memcpy(cpu+index_offset+level.start*4,level.indices.data(),level.indices.size()*4);
        }
        vmaFlushAllocation(allocator,memory,0,VK_WHOLE_SIZE);
        log::infof("[cats] groom loaded, LOD triangles %zu / %zu / %zu",model.levels[0].indices.size()/3,
                   model.levels[1].indices.size()/3,model.levels[2].indices.size()/3);
        return true;
    }

    void draw(VkCommandBuffer cmd,VkDevice device,VkPipelineLayout layout,VmaAllocator allocator,uint64_t frame,
              const Mat& vp,const Mat& prev_vp,Vec eye,const Colony& colony) {
        for (int id=0;id<2;++id) {
            const Cat& cat=colony.cats[id];
            if (!cat.active) continue;
            const float distance=glm::distance(cat.at,eye);
            const auto clip=vp*glm::vec4(cat.at,1);
            if (distance>36.f || clip.w<-.5f || std::max(std::abs(clip.x),std::abs(clip.y))>clip.w+1.f) continue;
            if (!buffer && (tried || !init(allocator,device))) return;
            auto& prev=history[id];
            const int lod=distance<(prev.lod==0?2.45f:2.1f) ? 0 : distance<(prev.lod==2?7.f:8.f)?1:2;
            const auto& level=levels[lod];
            using Timer=std::chrono::steady_clock;
            static const bool profile=std::getenv("VIBE_TEST_CAT")!=nullptr;
            const auto start=profile?Timer::now():Timer::time_point{};
            const auto bones=pose(cat);
            const Mat root=root_of(cat);
            const bool valid=prev.frame+1==frame && prev.lod>=0;
            const VkDeviceSize offset=(2*(frame%kFrameOverlap)+id)*stride;
            std::memcpy(cpu+offset,&bones,sizeof(Skeleton));
            std::memcpy(cpu+offset+sizeof(Skeleton),valid?&prev.bones:&bones,sizeof(Skeleton));
            vmaFlushAllocation(allocator,memory,offset,stride);
            PushConstants pc{};
            pc.model=root;
            pc.mvp=vp*root;
            pc.prev_mvp=prev_vp*(valid ? prev.root : root);
            const VkDeviceAddress address=palette+offset;
            std::memcpy(&pc.color.x,&address,sizeof(address));
            pc.color.z=float(cat.coat);
            pc.tex_params=glm::vec4(-66.f,-1.f,1.f,-1.f);
            vkCmdBindVertexBuffers(cmd,0,1,&buffer,&level.offset);
            vkCmdBindIndexBuffer(cmd,buffer,index_offset,VK_INDEX_TYPE_UINT32);
            vkCmdPushConstants(cmd,layout,kPushConstantStages,0,sizeof(pc),&pc);
            vkCmdDrawIndexed(cmd,level.count,1,level.start,0,0);
            prev.bones=bones;
            prev.root=root;
            prev.frame=frame;
            prev.lod=lod;
            if (profile && id==0) {
                static int frames[3]{};
                static double us[3]{};
                us[lod]+=std::chrono::duration<double,std::micro>(Timer::now()-start).count();
                if (++frames[lod]==90) {
                    log::infof("[cats] LOD %d CPU pose and draw %.1f us",lod,us[lod]/90);
                    us[lod]=0;
                    frames[lod]=0;
                }
            }
        }
    }
};
} // namespace vibe::street_cats
