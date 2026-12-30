#pragma once

#include "common/ChatterinoSetting.hpp"

namespace chatterino {

class GeneralPageView;
struct UsercardSettings;

/// The same settings for the normal usercards and the BadgeHQ ones.
/// They're greyed out while `onlyWith` is off.
void addUsercardSettings(GeneralPageView &view, UsercardSettings &s,
                         BoolSetting *onlyWith = nullptr);

}  // namespace chatterino
