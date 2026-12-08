# MinGW-w64 交叉编译工具链（posix 线程模型）
# 由 CMakePresets.json 的 VCPKG_CHAINLOAD_TOOLCHAIN_FILE 引入。

set(CMAKE_SYSTEM_NAME Windows CACHE STRING "" FORCE)
set(CMAKE_SYSTEM_PROCESSOR x86_64 CACHE STRING "" FORCE)

set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc CACHE STRING "" FORCE)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-g++ CACHE STRING "" FORCE)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres CACHE STRING "" FORCE)

# 静态链接 C/C++ 运行库与 winpthread，保证产物只依赖系统 DLL
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static -static-libgcc -static-libstdc++")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-static")
