add_library(Renderer STATIC
  src/Renderer.cpp
  include/renderer/Renderer.h)

target_include_directories(Renderer PUBLIC include)
target_link_libraries(Renderer PUBLIC Capturer d3d11 dxgi d3dcompiler)
