add_executable(tool WIN32 main.cpp)
target_link_libraries(tool PRIVATE Capturer Renderer)
target_compile_definitions(tool PRIVATE UNICODE _UNICODE)
