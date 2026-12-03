#pragma once
// iOS ImageIO fallback decoder (progressive JPEG, HEIC, TIFF, GIF, ...). Registered with nx::setPlatformImageDecoder
// so it only runs when the engine's built-in PNG/JPEG decoders reject a file. Include only from .mm files.
// Called from the AssetManager loader thread as well: ImageIO/CoreGraphics calls here use only local objects.
#include "assets/Image.h"
namespace nx::platform {
bool decodeWithImageIO(const uint8_t* data,size_t size,nx::Image& out,std::string* err);
}
