add_library(Capturer STATIC
  src/DeviceEnumerator.cpp
  src/MFCapture.cpp
  src/MFCapture.h
  include/capturer/Frame.h
  include/capturer/ICapture.h
  include/capturer/DeviceEnumerator.h
  include/capturer/CreateCapture.h)

target_include_directories(Capturer PUBLIC include PRIVATE src)
target_compile_definitions(Capturer PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(Capturer PUBLIC mfplat mf mfreadwrite mfuuid ole32)
