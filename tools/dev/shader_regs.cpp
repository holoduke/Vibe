// WHAT THE DRIVER MAKES OF A SHADER, WITHOUT THE GAME (docs/systems/build-and-release.md, "Shader size"): its registers, its
// instructions in bytes, what it keeps in memory for want of registers. The registers decide how many pixels the card has in
// flight at once, so a smaller shader that holds more numbers at a time is a slower one - and the driver steps up in leaps.
// Built by tools/dev/shader_regs.ps1 (build/shader_regs/shader_regs.exe).
//   shader_regs <shader folder> <x.comp | x.vert+y.frag> [<another folder>:<the same> ...]      (compiled in parallel, the driver's cache off)
// Needs VK_KHR_pipeline_executable_properties. Layouts come out of the shaders themselves; the state is a plain opaque draw.
#include <vulkan/vulkan.h>
#include "spirv_reflect.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {
VkDevice g_dev = VK_NULL_HANDLE;
std::mutex g_print;

std::vector<uint32_t> slurp(const std::string& p) {
    std::vector<uint32_t> d;
    if (FILE* f = std::fopen(p.c_str(), "rb")) {
        std::fseek(f, 0, SEEK_END); d.resize(size_t(std::ftell(f)) / 4); std::fseek(f, 0, SEEK_SET);
        if (std::fread(d.data(), 4, d.size(), f) != d.size()) d.clear();
        std::fclose(f);
    }
    return d;
}

struct Stage { VkShaderModule mod; SpvReflectShaderModule refl; std::string entry; };

bool load(const std::string& path, Stage& s) {
    const auto code = slurp(path);
    if (code.empty()) { std::printf("cannot read %s\n", path.c_str()); return false; }
    const VkShaderModuleCreateInfo ci{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, code.size() * 4, code.data() };
    if (vkCreateShaderModule(g_dev, &ci, nullptr, &s.mod) != VK_SUCCESS) return false;
    if (spvReflectCreateShaderModule(code.size() * 4, code.data(), &s.refl) != SPV_REFLECT_RESULT_SUCCESS) { std::printf("cannot read the layout of %s\n", path.c_str()); return false; }
    s.entry = s.refl.entry_point_name;
    return true;
}

VkPipelineLayout layout(std::vector<Stage>& st) {
    std::map<uint32_t, std::map<uint32_t, VkDescriptorSetLayoutBinding>> sets;
    uint32_t pc = 0;
    for (auto& s : st) {
        for (uint32_t i = 0; i < s.refl.descriptor_binding_count; ++i) {
            const auto& b = s.refl.descriptor_bindings[i];
            uint32_t n = 1;
            for (uint32_t d = 0; d < b.array.dims_count; ++d) n *= b.array.dims[d] ? b.array.dims[d] : 1024;      // (0: as long as it is bound)
            auto& e = sets[b.set][b.binding];
            e.binding = b.binding; e.descriptorType = VkDescriptorType(b.descriptor_type); e.stageFlags = VK_SHADER_STAGE_ALL;
            if (n > e.descriptorCount) e.descriptorCount = n;
        }
        for (uint32_t i = 0; i < s.refl.push_constant_block_count; ++i) {
            const uint32_t end = s.refl.push_constant_blocks[i].offset + s.refl.push_constant_blocks[i].padded_size;
            if (end > pc) pc = end;
        }
    }
    std::vector<VkDescriptorSetLayout> ls;
    for (uint32_t i = 0; !sets.empty() && i <= sets.rbegin()->first; ++i) {
        std::vector<VkDescriptorSetLayoutBinding> v;
        for (auto& [k, b] : sets[i]) v.push_back(b);
        const VkDescriptorSetLayoutCreateInfo ci{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, uint32_t(v.size()), v.data() };
        VkDescriptorSetLayout l = VK_NULL_HANDLE;
        vkCreateDescriptorSetLayout(g_dev, &ci, nullptr, &l);
        ls.push_back(l);
    }
    const VkPushConstantRange r{ VK_SHADER_STAGE_ALL, 0, (pc + 3) & ~3u };
    const VkPipelineLayoutCreateInfo ci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, uint32_t(ls.size()), ls.data(), pc ? 1u : 0u, &r };
    VkPipelineLayout l = VK_NULL_HANDLE;
    vkCreatePipelineLayout(g_dev, &ci, nullptr, &l);
    return l;
}

void report(const std::string& what, VkPipeline p) {
    static const auto props = reinterpret_cast<PFN_vkGetPipelineExecutablePropertiesKHR>(vkGetDeviceProcAddr(g_dev, "vkGetPipelineExecutablePropertiesKHR"));
    static const auto stats = reinterpret_cast<PFN_vkGetPipelineExecutableStatisticsKHR>(vkGetDeviceProcAddr(g_dev, "vkGetPipelineExecutableStatisticsKHR"));
    const VkPipelineInfoKHR pi{ VK_STRUCTURE_TYPE_PIPELINE_INFO_KHR, nullptr, p };
    uint32_t n = 0;
    props(g_dev, &pi, &n, nullptr);
    std::vector<VkPipelineExecutablePropertiesKHR> ex(n, { VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_PROPERTIES_KHR });
    props(g_dev, &pi, &n, ex.data());
    const std::lock_guard<std::mutex> lk(g_print);
    for (uint32_t e = 0; e < n; ++e) {
        const VkPipelineExecutableInfoKHR ei{ VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_INFO_KHR, nullptr, p, e };
        uint32_t k = 0;
        stats(g_dev, &ei, &k, nullptr);
        std::vector<VkPipelineExecutableStatisticKHR> s(k, { VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_STATISTIC_KHR });
        stats(g_dev, &ei, &k, s.data());
        std::printf("%-60s %-10s", what.c_str(), ex[e].name);
        for (const auto& q : s) {
            if (std::strstr(q.name, "Count") && !std::strstr(q.name, "Register")) continue;      // (inputs and outputs: known)
            if (q.format == VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_FLOAT64_KHR) std::printf("  %s %.1f", q.name, q.value.f64);
            else std::printf("  %s %u", q.name, uint32_t(q.value.u64));      // (the local memory's high half is the driver's own)
        }
        std::printf("\n");
    }
    std::fflush(stdout);
}

void one(const std::string& dir, const std::string& what) {
    const size_t plus = what.find('+');
    std::vector<Stage> st(plus == std::string::npos ? 1 : 2);
    if (!load(dir + "/" + what.substr(0, plus) + ".spv", st[0])) return;
    if (st.size() > 1 && !load(dir + "/" + what.substr(plus + 1) + ".spv", st[1])) return;
    const VkPipelineLayout pl = layout(st);
    VkPipeline p = VK_NULL_HANDLE;
    VkResult res;
    if (st.size() == 1) {
        VkComputePipelineCreateInfo ci{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, nullptr, VK_PIPELINE_CREATE_CAPTURE_STATISTICS_BIT_KHR };
        ci.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, st[0].mod, st[0].entry.c_str(), nullptr };
        ci.layout = pl;
        res = vkCreateComputePipelines(g_dev, VK_NULL_HANDLE, 1, &ci, nullptr, &p);
    } else {
        const VkPipelineShaderStageCreateInfo ss[2] = {
            { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, st[0].mod, st[0].entry.c_str(), nullptr },
            { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, st[1].mod, st[1].entry.c_str(), nullptr } };
        std::vector<VkVertexInputAttributeDescription> at;
        for (uint32_t i = 0; i < st[0].refl.input_variable_count; ++i) {
            const auto* v = st[0].refl.input_variables[i];
            if (v->built_in != -1 || v->format == 0) continue;
            at.push_back({ v->location, 0, VkFormat(v->format), uint32_t(at.size()) * 16 });
        }
        const VkVertexInputBindingDescription vb{ 0, 1024, VK_VERTEX_INPUT_RATE_VERTEX };
        const VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0, at.empty() ? 0u : 1u, &vb, uint32_t(at.size()), at.data() };
        const VkPipelineInputAssemblyStateCreateInfo ia{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_FALSE };
        const VkPipelineViewportStateCreateInfo vp{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, nullptr, 1, nullptr };
        VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO }; rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO }; ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
        ds.depthTestEnable = VK_TRUE; ds.depthWriteEnable = VK_TRUE; ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
        std::vector<VkFormat> cf;
        for (uint32_t i = 0; i < st[1].refl.output_variable_count; ++i) {
            const auto* v = st[1].refl.output_variables[i];
            if (v->built_in != -1) continue;
            if (cf.size() <= v->location) cf.resize(v->location + 1, VK_FORMAT_R16G16B16A16_SFLOAT);
            if (v->numeric.scalar.signedness == 0 && (v->type_description->type_flags & SPV_REFLECT_TYPE_FLAG_INT)) cf[v->location] = VK_FORMAT_R32G32B32A32_UINT;
        }
        VkPipelineColorBlendAttachmentState ba{}; ba.colorWriteMask = 15;
        const std::vector<VkPipelineColorBlendAttachmentState> bas(cf.size(), ba);
        const VkPipelineColorBlendStateCreateInfo cb{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0, VK_FALSE, VK_LOGIC_OP_COPY, uint32_t(bas.size()), bas.data(), {} };
        const VkDynamicState dy[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        const VkPipelineDynamicStateCreateInfo dyn{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, 2, dy };
        const VkPipelineRenderingCreateInfo rc{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, nullptr, 0, uint32_t(cf.size()), cf.data(), VK_FORMAT_D32_SFLOAT, VK_FORMAT_UNDEFINED };
        VkGraphicsPipelineCreateInfo ci{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rc, VK_PIPELINE_CREATE_CAPTURE_STATISTICS_BIT_KHR };
        ci.stageCount = 2; ci.pStages = ss; ci.pVertexInputState = &vi; ci.pInputAssemblyState = &ia; ci.pViewportState = &vp; ci.pRasterizationState = &rs;
        ci.pMultisampleState = &ms; ci.pDepthStencilState = &ds; ci.pColorBlendState = &cb; ci.pDynamicState = &dyn; ci.layout = pl;
        res = vkCreateGraphicsPipelines(g_dev, VK_NULL_HANDLE, 1, &ci, nullptr, &p);
    }
    if (res != VK_SUCCESS) { std::printf("%s: not made (%d)\n", what.c_str(), int(res)); return; }
    report(dir.size() > 24 ? "..." + dir.substr(dir.size() - 21) + " " + what.substr(plus == std::string::npos ? 0 : plus + 1) : dir + " " + what.substr(plus == std::string::npos ? 0 : plus + 1), p);
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("shader_regs <shader folder> <x.comp | x.vert+y.frag> [<folder>:<the same> ...]\n"); return 1; }
    const VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO, nullptr, "shader_regs", 1, nullptr, 0, VK_API_VERSION_1_3 };
    const VkInstanceCreateInfo ici{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, nullptr, 0, &app };
    VkInstance inst = VK_NULL_HANDLE;
    if (vkCreateInstance(&ici, nullptr, &inst) != VK_SUCCESS) { std::printf("no Vulkan\n"); return 1; }
    uint32_t n = 0;
    vkEnumeratePhysicalDevices(inst, &n, nullptr);
    std::vector<VkPhysicalDevice> pds(n);
    vkEnumeratePhysicalDevices(inst, &n, pds.data());
    VkPhysicalDevice pd = VK_NULL_HANDLE;
    for (VkPhysicalDevice d : pds) {
        VkPhysicalDeviceProperties q; vkGetPhysicalDeviceProperties(d, &q);
        if (!pd || q.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) { pd = d; if (q.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) break; }
    }
    if (!pd) { std::printf("no card\n"); return 1; }
    vkEnumerateDeviceExtensionProperties(pd, nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> have(n);
    vkEnumerateDeviceExtensionProperties(pd, nullptr, &n, have.data());
    std::vector<const char*> ext;
    const auto want = [&](const char* name) { for (const auto& e : have) if (!std::strcmp(e.extensionName, name)) { ext.push_back(name); return true; } return false; };
    if (!want(VK_KHR_PIPELINE_EXECUTABLE_PROPERTIES_EXTENSION_NAME)) { std::printf("this driver says nothing about its shaders\n"); return 1; }
    // Whatever the card can do that the game's shaders use is switched on.
    VkPhysicalDeviceVulkan11Features v11{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES };
    VkPhysicalDeviceVulkan12Features v12{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &v11 };
    VkPhysicalDeviceVulkan13Features v13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, &v12 };
    VkPhysicalDevicePipelineExecutablePropertiesFeaturesKHR pe{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_EXECUTABLE_PROPERTIES_FEATURES_KHR, &v13 };
    VkPhysicalDeviceFeatures2 f{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &pe };
    VkPhysicalDeviceAccelerationStructureFeaturesKHR as{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR };
    VkPhysicalDeviceRayQueryFeaturesKHR rq{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR };
    VkPhysicalDeviceRayTracingPositionFetchFeaturesKHR pf{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_POSITION_FETCH_FEATURES_KHR };
    const auto chain = [&](auto& s) { s.pNext = f.pNext; f.pNext = &s; };
    if (want(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME) && want(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) && want(VK_KHR_RAY_QUERY_EXTENSION_NAME)) {
        chain(as); chain(rq);
        if (want(VK_KHR_RAY_TRACING_POSITION_FETCH_EXTENSION_NAME)) chain(pf);
    }
    vkGetPhysicalDeviceFeatures2(pd, &f);
    const float prio = 0.0f;
    const VkDeviceQueueCreateInfo qi{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, 0, 1, &prio };
    const VkDeviceCreateInfo di{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f, 0, 1, &qi, 0, nullptr, uint32_t(ext.size()), ext.data(), nullptr };
    if (vkCreateDevice(pd, &di, nullptr, &g_dev) != VK_SUCCESS) { std::printf("no device\n"); return 1; }
    std::vector<std::thread> th;
    std::string dir = argv[1];
    for (int i = 2; i < argc; ++i) {
        std::string w = argv[i];
        const size_t c = w.rfind(':');
        if (c != std::string::npos && c > 1) { dir = w.substr(0, c); w = w.substr(c + 1); }      // (c 1: a drive's letter)
        th.emplace_back(one, dir, w);
    }
    for (auto& t : th) t.join();
    std::fflush(stdout);
    std::_Exit(0);      // (nothing to clean up: the process goes)
}
