// The sky's light on a surface (engine/sky_light.h): the nine coefficients every lit shader reads
// (shaders/sky_light.glsl) and the atmosphere model on the CPU they are made from.
#include "engine/sky_light.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace vibe;
using Catch::Approx;

namespace {
float lum(const glm::vec3& c) { return glm::dot(c, glm::vec3(0.2126f, 0.7152f, 0.0722f)); }
glm::vec3 sun_at(float elev_deg, float az_deg = 0.0f) {
    const float e = glm::radians(elev_deg), a = glm::radians(az_deg);
    return glm::vec3(std::cos(e) * std::cos(a), std::sin(e), std::cos(e) * std::sin(a));
}
}  // namespace

TEST_CASE("an even sky lights level ground with its own brightness, a wall with half, an underside not at all", "[sky_light]") {
    // (white-surface units: a white card under an even upper hemisphere of radiance 1 shows 1)
    sky_light::SH9 s;
    const int kEl = 64, kAz = 64;
    for (int e = 0; e < kEl; ++e)
        for (int a = 0; a < kAz; ++a) {
            const float y = (float(e) + 0.5f) / float(kEl), c = std::sqrt(1.0f - y * y), az = 2.0f * sky_light::kPi * (float(a) + 0.5f) / float(kAz);
            sky_light::add(s, glm::vec3(c * std::cos(az), y, c * std::sin(az)), glm::vec3(1.0f), 2.0f * sky_light::kPi / float(kEl * kAz));
        }
    CHECK(sky_light::eval(s, glm::vec3(0, 1, 0)).g == Approx(1.0f).margin(0.01f));
    CHECK(sky_light::eval(s, glm::vec3(1, 0, 0)).g == Approx(0.5f).margin(0.01f));
    CHECK(sky_light::eval(s, glm::vec3(0, 0, -1)).g == Approx(0.5f).margin(0.01f));
    CHECK(sky_light::eval(s, glm::vec3(0, -1, 0)).g == Approx(0.0f).margin(0.01f));
}

TEST_CASE("the closed deck gives level ground the light it was asked for, the same from every side", "[sky_light]") {
    const sky_light::SH9 d = sky_light::deck_sky(glm::vec3(0.3f, 0.3f, 0.3f));
    CHECK(sky_light::eval(d, glm::vec3(0, 1, 0)).r == Approx(0.3f).margin(0.01f));
    const float east = sky_light::eval(d, glm::vec3(1, 0, 0)).r, north = sky_light::eval(d, glm::vec3(0, 0, 1)).r;
    const float diag = sky_light::eval(d, glm::normalize(glm::vec3(1, 0, -1))).r;
    CHECK(east == Approx(north).margin(1e-4f));
    CHECK(east == Approx(diag).margin(1e-4f));
    CHECK(east < 0.3f * 0.5f);      // (brighter overhead than at the horizon: a wall gets less than half)
    CHECK(east > 0.3f * 0.3f);
}

TEST_CASE("the clear sky: blue, a plausible share of the sun's light, brighter on the sun's side", "[sky_light]") {
    const glm::vec3 sun = sun_at(42.0f, 30.0f);
    const sky_light::SH9 s = sky_light::project_clear(sun);
    const glm::vec3 up = sky_light::eval(s, glm::vec3(0, 1, 0));
    // (very clear air, as the model has it: the sky gives level ground 5 .. 12 % of what the sun gives a surface facing it)
    CHECK(lum(up) > 0.05f);
    CHECK(lum(up) < 0.12f);
    CHECK(up.b > up.g);
    CHECK(up.g > up.r);
    // (the sun on level ground against the sky's light: between 6 and 12 to 1 at this height; the default sky_light_gain 2.4 makes it about 4.5)
    const float ratio = std::sin(glm::radians(42.0f)) / lum(up);
    CHECK(ratio > 6.0f);
    CHECK(ratio < 12.0f);
    const glm::vec3 h = glm::normalize(glm::vec3(sun.x, 0.0f, sun.z));
    CHECK(lum(sky_light::eval(s, h)) > 1.15f * lum(sky_light::eval(s, -h)));
    // (a wall sees half the sky: about half of level ground's light, never more than all of it)
    CHECK(lum(sky_light::eval(s, h)) < lum(up));
    CHECK(lum(sky_light::eval(s, -h)) > 0.25f * lum(up));
    CHECK(lum(sky_light::eval(s, glm::vec3(0, -1, 0))) < 0.08f * lum(up));
}

TEST_CASE("the sky's light follows the sun down: dimmer and less blue at a low sun, the same whatever the sun's bearing", "[sky_light]") {
    const glm::vec3 noon = sky_light::eval(sky_light::project_clear(sun_at(60.0f)), glm::vec3(0, 1, 0));
    const glm::vec3 low = sky_light::eval(sky_light::project_clear(sun_at(4.0f)), glm::vec3(0, 1, 0));
    CHECK(lum(low) < 0.6f * lum(noon));
    CHECK(lum(low) > 0.0f);
    CHECK(low.b / low.r < noon.b / noon.r);
    const glm::vec3 a = sky_light::eval(sky_light::project_clear(sun_at(30.0f, 0.0f)), glm::vec3(0, 1, 0));
    const glm::vec3 b = sky_light::eval(sky_light::project_clear(sun_at(30.0f, 137.0f)), glm::vec3(0, 1, 0));
    CHECK(a.g == Approx(b.g).epsilon(0.01));
    // (turned with the sun: the wall facing the sun gets the same in both)
    const float wa = lum(sky_light::eval(sky_light::project_clear(sun_at(30.0f, 0.0f)), glm::vec3(1, 0, 0)));
    const float wb = lum(sky_light::eval(sky_light::project_clear(sun_at(30.0f, 90.0f)), glm::vec3(0, 0, 1)));
    CHECK(wa == Approx(wb).epsilon(0.02));
}

TEST_CASE("the day's sky, the deck and the night's fill are mixed by the weather and the hour", "[sky_light]") {
    const sky_light::SH9 clear = sky_light::project_clear(sun_at(42.0f));
    sky_light::In in;
    in.sun_light = glm::vec3(2.0f);
    const glm::vec3 up(0, 1, 0);
    const glm::vec3 day = sky_light::eval(sky_light::combine(clear, in), up);
    CHECK(day.g == Approx(2.0f * sky_light::eval(clear, up).g).epsilon(1e-4));
    in.sky_gain = 1.5f;
    CHECK(sky_light::eval(sky_light::combine(clear, in), up).g == Approx(1.5f * day.g).epsilon(1e-4));
    in.sky_gain = 1.0f; in.overcast = 1.0f; in.deck_light = glm::vec3(0.25f);
    const sky_light::SH9 ov = sky_light::combine(clear, in);
    CHECK(sky_light::eval(ov, up).b == Approx(0.25f).margin(0.01f));
    CHECK(sky_light::eval(ov, glm::vec3(1, 0, 0)).g == Approx(sky_light::eval(ov, glm::vec3(-1, 0, 0)).g).margin(1e-4f));      // (no sun side)
    in.night = 1.0f; in.night_light = glm::vec3(0.01f, 0.02f, 0.03f);
    const sky_light::SH9 night = sky_light::combine(clear, in);
    CHECK(sky_light::eval(night, up).b == Approx(0.03f).margin(1e-4f));
    CHECK(sky_light::eval(night, glm::vec3(0, -1, 0)).b == Approx(0.0f).margin(1e-4f));
}

TEST_CASE("the shade of a low sun is lifted, not far above noon's, and a high sun's is left alone", "[sky_light]") {
    const auto up = [](float deg) {
        const glm::vec3 sun = sun_at(deg);
        return sky_light::eval(sky_light::project_clear(sun), glm::vec3(0, 1, 0)).g * sky_light::low_sun_fill(sun.y);
    };
    CHECK(sky_light::low_sun_fill(0.60f) == 1.0f);
    CHECK(sky_light::low_sun_fill(0.12f) == Approx(2.2f));
    CHECK(sky_light::low_sun_fill(-0.05f) == Approx(1.6f));
    for (float y = -0.2f; y < 0.8f; y += 0.01f) CHECK(std::abs(sky_light::low_sun_fill(y + 0.01f) - sky_light::low_sun_fill(y)) < 0.07f);      // (no jump as the sun moves)
    const float noon = up(55.0f);
    for (float d = 34.0f; d > 4.0f; d -= 2.0f) { INFO(d); CHECK(up(d) < noon * 1.45f); CHECK(up(d) > noon * 0.55f); }
}

TEST_CASE("the land's bounce: the land's colour lit by the sun's height and the sky", "[sky_light]") {
    const glm::vec3 b = sky_light::ground_bounce(sun_at(30.0f), glm::vec3(2.0f), glm::vec3(0.2f), glm::vec3(0.2f));
    CHECK(b.g == Approx(0.2f * (2.0f * 0.5f + 0.2f)).margin(1e-4f));
    const glm::vec3 n = sky_light::ground_bounce(sun_at(-10.0f), glm::vec3(2.0f), glm::vec3(0.2f), glm::vec3(0.2f));
    CHECK(n.g == Approx(0.04f).margin(1e-4f));
}

TEST_CASE("without a sun or a moon nothing casts a shadow", "[sky_light]") {
    CHECK(sky_light::shade_share(1.0f) == 1.0f);          // noon
    CHECK(sky_light::shade_share(0.045f) == 1.0f);        // a full moon
    CHECK(sky_light::shade_share(0.0045f) == 1.0f);       // a tenth of one
    CHECK(sky_light::shade_share(0.0003f) == 0.0f);       // the floor: a night without a moon
    float last = 0.0f;
    for (float d = 0.0003f; d < 0.003f; d += 0.00002f) {      // (as the dusk goes: no step)
        const float s = sky_light::shade_share(d);
        CHECK(s >= last);
        CHECK(s - last < 0.02f);
        last = s;
    }
}

TEST_CASE("the sky's colour can be thinned without changing its brightness", "[sky_light]") {
    const sky_light::SH9 clear = sky_light::project_clear(sun_at(42.0f));
    const sky_light::SH9 d = sky_light::desaturated(clear, 0.6f);
    for (const glm::vec3 n : { glm::vec3(0, 1, 0), glm::vec3(1, 0, 0), glm::normalize(glm::vec3(-1, 1, 1)) }) {
        const glm::vec3 a = sky_light::eval(clear, n), b = sky_light::eval(d, n);
        CHECK(lum(b) == Approx(lum(a)).epsilon(1e-3));
        CHECK(b.b / b.r < a.b / a.r);
        CHECK(b.b > b.r);      // (still a blue sky)
    }
}

TEST_CASE("snow under the trees is not green, and as bright as the wood's light was", "[sky_light]") {
    const glm::vec3 sun(3.0f, 2.9f, 2.7f), sky(0.5f, 0.6f, 0.8f), lum(0.2126f, 0.7152f, 0.0722f);
    const glm::vec3 bare = sky_light::canopy_fill(sun_at(40.0f), sun, sky), snow = sky_light::canopy_fill(sun_at(40.0f), sun, sky, 1.0f);
    CHECK(bare == sky_light::canopy_fill(sun_at(40.0f), sun, sky, 0.0f));      // (summer: what it was)
    CHECK(bare.g > 1.6f * bare.b);
    CHECK(snow.g < 1.12f * snow.r);
    CHECK(snow.g < 1.10f * snow.b);
    CHECK(glm::dot(snow, lum) == Approx(glm::dot(bare, lum)).epsilon(0.08));
    CHECK(sky_light::land_albedo(0.0f) == glm::vec3(0.20f, 0.23f, 0.14f));
    CHECK(sky_light::land_albedo(1.0f).g > 1.9f * sky_light::land_albedo(0.0f).g);
}
