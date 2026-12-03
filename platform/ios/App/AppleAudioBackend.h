#pragma once
// UNVERIFIED: never compiled (no macOS / Xcode in the development sandbox).
#include "audio/AudioBackend.h"
#include <memory>
namespace nx::audio { std::unique_ptr<IAudioBackend> makeAppleAudioBackend(); }
