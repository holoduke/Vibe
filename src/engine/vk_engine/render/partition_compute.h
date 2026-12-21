#pragma once
#include "engine/partition_dispatch.h"
#include "engine/vk_engine/state/ray_buffer.h"
#include "engine/vk_pipelines.h"

namespace vibe::ptlas {

struct PartitionCompute {
    VkDevice device{};
    VkPipelineLayout layout{};
    VkPipeline pipeline{};
    raybuf::Buffer work;
    PartitionDispatch dispatch{};
    std::vector<PartitionFrame> frames;
    uint32_t previous=0;

    void release(VmaAllocator alloc) {
        if (pipeline) vkDestroyPipeline(device,pipeline,nullptr);
        if (layout) vkDestroyPipelineLayout(device,layout,nullptr);
        work.release(alloc);
        *this={};
    }

    bool create(VmaAllocator alloc) {
        VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(PartitionDispatch::Push)};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.pushConstantRangeCount=1;
        li.pPushConstantRanges=&range;
        if (vkCreatePipelineLayout(device,&li,nullptr,&layout)!=VK_SUCCESS) return false;
        VkShaderModule mod{};
        try {
            mod=vkpipe::load_shader_module(device,"shaders/forest_partitions.comp.spv");
        } catch (const std::runtime_error& e) {
            log::infof("[ptlas] %s",e.what());
            return false;
        }
        if (!mod) return false;
        VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        ci.layout=layout;
        ci.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
        ci.stage.module=mod;
        ci.stage.pName="main";
        auto result=vkCreateComputePipelines(device,vkpipe::pipeline_cache(),1,&ci,nullptr,&pipeline);
        vkDestroyShaderModule(device,mod,nullptr);
        return result==VK_SUCCESS && work.create(device,alloc,dispatch.bytes(),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT|
            VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,
            "partition history and GPU edits");
    }

    void init(VkDevice d,VmaAllocator alloc,uint32_t overlap,uint32_t capacity,uint32_t bins) {
        if (!bins || std::getenv("VIBE_FOREST_CPU_EDITS")) return; // Force CPU partition edits for comparisons.
        device=d;
        dispatch={capacity,bins};
        if (!create(alloc)) {
            release(alloc);
            log::info("[ptlas] GPU edits unavailable, using CPU edits");
            return;
        }
        frames.resize(overlap);
        log::infof("[ptlas] GPU density, spatial assignment and edits, %llu bytes",
                   static_cast<unsigned long long>(dispatch.bytes()));
    }

    VkDeviceAddress publish(VkCommandBuffer cmd,uint32_t slot,VkDeviceAddress upload) {
        auto p=dispatch.params(upload,work.address,frames[slot],previous);
        PartitionDispatch::record(cmd,pipeline,layout,work.buffer,work.offset,p);
        previous=p.size;
        return p.dst;
    }
};
} // namespace vibe::ptlas
