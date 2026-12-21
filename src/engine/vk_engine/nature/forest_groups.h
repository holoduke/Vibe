#pragma once
#include "engine/forest_groves.h"
#include "engine/vk_engine/state/ray_buffer.h"
#include "leaf_micromaps.h"

namespace vibe::groves {
inline raybuf::Buffer records, shapes;

// Feed all independent BLAS builds to the same submission. Only the
// transforms survive it. The leaf bank owns the shared opacity arrays.
template<class Bank,class Plants,class Models>
void build(VkDevice device,VmaAllocator allocator,VkQueue queue,uint32_t family,uint32_t compute,
           forest_omm::LeafMicromaps& maps,Bank& bank,
           const Plants& plants,const Models& models) {
    forest.prepare(plants,forest_omm::surface_first);
    if (forest.cells.empty()) return;
    auto fallback=[&] {
        shapes.release(allocator);
        records.release(allocator);
        forest={};
        log::info("[forest] group storage unavailable, keeping individual proxies");
    };
    const size_t total=forest.members.size(), n=forest.cells.size();
    constexpr auto storage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    if (!records.create(device,allocator,total*sizeof(Record),
            storage|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,
            "forest group transforms",true,16,family,compute)) { fallback(); return; }
    std::vector<forest_omm::LeafLink> links(total);
    std::vector<VkAccelerationStructureGeometryKHR> geometry(total);
    std::vector<VkAccelerationStructureBuildRangeInfoKHR> ranges(total);
    constexpr uint32_t faces=forest_omm::CrownBake::triangles;
    for (size_t i=0;i<total;++i) {
        const auto& m=forest.members[i];
        Record record(m,uint32_t(forest_omm::surface_first[m.model]),models[m.model].species==1);
        auto cell=forest.placement[m.placement].cell;
        if (cell!=absent) {
            const auto& anchor=forest.members[forest.cells[cell].first];
            for (int j=0;j<3;++j) record.matrix[j][3]-=anchor.pos[j];
        }
        std::memcpy(records.mapped+i*sizeof(Record),&record,sizeof(record));
        auto& geo=geometry[i];
        geo.sType=VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
        geo.geometryType=VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        geo.flags=VK_GEOMETRY_OPAQUE_BIT_KHR;
        auto& tri=geo.geometry.triangles;
        tri.sType=VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
        tri.vertexFormat=VK_FORMAT_R32G32B32_SFLOAT;
        if (!maps.crown(links[i],tri,m.model)) { fallback(); return; }
        tri.transformData.deviceAddress=records.address+i*sizeof(Record);
        ranges[i].primitiveCount=faces;
    }
    records.flush(allocator,total*sizeof(Record));
    std::vector<VkAccelerationStructureBuildGeometryInfoKHR> infos(n);
    std::vector<const VkAccelerationStructureBuildRangeInfoKHR*> rangePtrs(n);
    std::vector<VkDeviceSize> sizes(n);
    std::array<uint32_t,maxMembers> counts;
    counts.fill(faces);
    VkDeviceSize totalScratch=0, totalBytes=0;
    for (size_t i=0;i<n;++i) {
        const auto& cell=forest.cells[i];
        auto& b=infos[i];
        b.sType=VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
        b.type=VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        b.mode=VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        b.flags=VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR|blas_data_access_flag();
        b.geometryCount=cell.count;
        b.pGeometries=geometry.data()+cell.first;
        rangePtrs[i]=ranges.data()+cell.first;
        VkAccelerationStructureBuildSizesInfoKHR size{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        g_rt.get_as_build_sizes(device,VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,&b,counts.data(),&size);
        sizes[i]=size.accelerationStructureSize;
        totalBytes+=((sizes[i]+255)/256)*256;
        b.scratchData.deviceAddress=totalScratch;
        totalScratch+=((size.buildScratchSize+4095)/4096)*4096;
    }
    raybuf::Buffer scratch;
    if (!scratch.create(device,allocator,totalScratch,storage,"forest group scratch",false,4096)) {
        scratch.release(allocator); fallback(); return;
    }
    // All groups retire at the same time. One buffer avoids a separate
    // memory allocation per grove. AS offsets must be multiples of 256.
    if (!shapes.create(device,allocator,totalBytes,VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,
                       "distant forest shapes",false,1,family,compute)) {
        scratch.release(allocator); fallback(); return;
    }
    const size_t base=bank.size();
    bank.resize(base+n);
    VkAccelerationStructureCreateInfoKHR ci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
    ci.type=VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    ci.buffer=shapes.buffer;
    for (size_t i=0;i<n;++i) {
        ci.size=sizes[i];
        if (g_rt.create_as(device,&ci,nullptr,&bank[base+i].as)!=VK_SUCCESS) {
            for (size_t j=0;j<i;++j) g_rt.destroy_as(device,bank[base+j].as,nullptr);
            bank.resize(base);
            scratch.release(allocator); fallback(); return;
        }
        ci.offset+=((ci.size+255)/256)*256;
        infos[i].dstAccelerationStructure=bank[base+i].as;
        infos[i].scratchData.deviceAddress+=scratch.address;
    }
    vkinit::one_time_submit(device,queue,family,[&](VkCommandBuffer cmd) {
        g_rt.cmd_build_as(cmd,uint32_t(n),infos.data(),rangePtrs.data());
    });
    scratch.release(allocator);
    for (size_t i=0;i<n;++i) {
        auto& b=bank[base+i];
        forest.cells[i].address=b.addr=as_device_address(device,b.as);
    }
    forest_omm::grove_address=records.address;
    log::infof("[forest] %zu distant BLAS groups for %zu tree candidates, %.2f MiB shared",n,total,
               double(totalBytes+total*sizeof(Record))/1048576.0);
}
} // namespace vibe::groves
