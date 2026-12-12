#pragma once
#include <string>
class Speaker;

namespace tts {
/** Convert text to 24 kHz PCM16 speech and stream it to the speaker as it downloads. */
bool speak(const std::string& text, Speaker& speaker);
}
