#pragma once
#include <string>
#include "audio_recording.hpp"

namespace stt {
/** Upload the recording as a WAV file (multipart/form-data) and return the transcript. */
bool transcribe(const AudioRecording& rec, std::string& text);
}
