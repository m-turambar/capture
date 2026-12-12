#pragma once
#include <memory>

#include "capturer/ICapture.h"

namespace capturer {

// Creates the Media Foundation based ICapture implementation.
std::unique_ptr<ICapture> CreateMFCapture();

}  // namespace capturer
