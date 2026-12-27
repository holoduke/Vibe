// THE PLAYER'S CASH (2026-12-07): the race's prizes and what is bought (the spotters' caravan: spotting.cpp) - one wallet.
#include "game/minigame.h"

namespace vibe {
long long& player_cash() { static long long cash = game::minigame::kPocketMoney; return cash; }
} // namespace vibe
