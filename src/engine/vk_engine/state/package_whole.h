// Is a streamed place package all there for the eye (places/package_stream.cpp)? Its nearest level is drawn, and every detail
// whose reach the eye is in. Before that a room can be a floor without walls: whoever leaves the outside undrawn because a
// room is closed (party_sealed, state/party.h) asks this first.
#pragma once
#include <string>

namespace vibe {
bool package_whole(const std::string& id);
}
