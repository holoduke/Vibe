// The code hot reload's rule for a saved header (engine/code_hot.h): which change a running game can take.
#include <catch2/catch_test_macros.hpp>
#include "engine/code_hot.h"

using vibe::hot::header_rest;

static const char* kOld = R"(#pragma once
// a system
#include "engine/vk_engine.h"
namespace vibe {
using KitesSys = VulkanEngine::Sys<struct KitesSysTag>;
template<> struct VulkanEngine::Sys<KitesSysTag> : SysBase {
    using SysBase::SysBase;
    void kites_tick(float dt);        // once a frame
    bool kites_draw(VkCommandBuffer cmd, const glm::mat4& vp) const;
    float wind = 0.0f;
    int   count(int a = 3) const { return a + n; }
    int   n = 0;
};
}
)";

static std::string with(const char* from, const char* to) { std::string s = kOld; const size_t i = s.find(from); REQUIRE(i != std::string::npos); return s.replace(i, std::string(from).size(), to); }

TEST_CASE("code hot reload: a header whose functions changed can be taken in", "[code_hot]") {
    const std::string old = header_rest(kOld);
    CHECK(header_rest(with("    float wind", "    void kites_land(int which, glm::vec3 at = { 0, 1, 0 });\n    float wind")) == old);        // one more
    CHECK(header_rest(with("    void kites_tick(float dt);        // once a frame\n", "")) == old);                                // one less
    CHECK(header_rest(with("void kites_tick(float dt);", "void kites_tick(float dt,\n                    bool calm = false);")) == old);
    CHECK(header_rest(with("// a system", "/* a system\n of the engine; float x; */")) == old);
    CHECK(header_rest(with("float wind = 0.0f;", "float  wind  =  0.0f; // m/s")) == header_rest(with("float wind = 0.0f;", "float wind = 0.0f;")));
}

TEST_CASE("code hot reload: a header that lays things out differently needs a build", "[code_hot]") {
    const std::string old = header_rest(kOld);
    CHECK(header_rest(with("    int   n = 0;", "    int   n = 0;\n    float gust = 0.0f;")) != old);
    CHECK(header_rest(with("float wind = 0.0f;", "double wind = 0.0f;")) != old);
    CHECK(header_rest(with("    float wind", "    virtual void f();\n    float wind")) != old);
    CHECK(header_rest(with("return a + n;", "return a - n;")) != old);                    // (code in a header: other files have it too)
    CHECK(header_rest(with("    float wind", "    std::function<void(int)> land;\n    float wind")) != old);
    CHECK(header_rest(with("    float wind", "    void (*land)(int);\n    float wind")) != old);
    CHECK(header_rest(with("    float wind", "    alignas(16) float wind")) != old);
}

TEST_CASE("code hot reload: what the structs of a .cpp hold", "[code_hot]") {
    using vibe::hot::struct_layouts;
    const std::string a = "namespace { struct Boat { float x = 0; int n() const { return 1; } void f(); };\nstatic struct { int a; } S; }\nvoid run() { struct Local { int q; }; go(); }\n";
    auto put = [&](const char* from, const char* to) { std::string s = a; const size_t i = s.find(from); REQUIRE(i != std::string::npos); return struct_layouts(s.replace(i, std::string(from).size(), to)); };
    const std::string old = struct_layouts(a);
    CHECK(old.find("float x") != std::string::npos);
    CHECK(put("return 1;", "if (x > 0) { return 2; } return 1;") == old);
    CHECK(put("go();", "go(); for (int i = 0; i < 3; ++i) { go(); }") == old);
    CHECK(put("void f();", "void f(); bool g(int a);") == old);
    CHECK(put("float x = 0;", "float x = 0; float y = 0;") != old);
    CHECK(put("int a;", "int a, b;") != old);
    CHECK(put("int q;", "double q;") != old);
}
